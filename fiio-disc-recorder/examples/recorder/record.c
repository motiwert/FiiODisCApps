// Voice interpolation and native stereo PCM from the DISC BlueALSA sources.
#include "record.h"
#include <errno.h>
#include <math.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

static void le32(unsigned char *p, uint32_t value) {
    for (int i = 0; i < 4; i++) p[i] = value >> (8*i);
}
static int store(int fd, const unsigned char *data, size_t n, off_t at) {
    while (n) {
        ssize_t w = pwrite(fd, data, n, at);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return w == 0 ? EIO : errno;
        at += w;
        data += w;
        n -= w;
    }
    return 0;
}
static int header(recording *r) {
    unsigned char h[44] = {0};
    memcpy(h, "RIFF", 4);
    le32(h+4, r->bytes+36);
    memcpy(h+8, "WAVEfmt ", 8);
    le32(h+16, 16);
    h[20] = 1; h[22] = 2;
    le32(h+24, record_rate(r));
    le32(h+28, record_byte_rate(r));
    h[32] = record_frame_bytes(r); h[34] = record_bits(r);
    memcpy(h+36, "data", 4);
    le32(h+40, r->bytes);
    return store(r->fd, h, sizeof h, 0);
}
static int space(recording *r) {
    struct statvfs disk;
    if (fstatvfs(r->dir, &disk)) return errno;
    if (disk.f_flag & ST_RDONLY) return EROFS;
    return (uint64_t)disk.f_bavail * disk.f_frsize < RESERVE + record_byte_rate(r)*5 ? ENOSPC : 0;
}
static int prepare(recording *r,const char *card,unsigned rate,capture_format format) {
    *r = (recording){.fd=-1, .dir=-1,.rate=rate,.format=format};
    r->sample_bytes=format==PCM_S32?4:format==PCM_S24_PADDED||format==PCM_S24_PACKED?3:2;
    r->input_bytes=format==PCM_S24_PADDED?4:r->sample_bytes;
    int root = open(card, O_DIRECTORY|O_CLOEXEC|O_RDONLY);
    if (root < 0) return errno;
    int error = 0;
    if (mkdirat(root, SAVE_DIR, 0755) && errno != EEXIST) error = errno;
    if (!error) {
        r->dir = openat(root, SAVE_DIR, O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW|O_RDONLY);
        if (r->dir < 0) error = errno;
        else if ((error = space(r))) { close(r->dir); r->dir = -1; }
    }
    close(root);
    return error;
}
int record_prepare(recording *r,const char *card){return prepare(r,card,RATE,PCM_VOICE);}
int record_prepare_native(recording *r,const char *card,unsigned rate,capture_format format){
    if(rate<8000||rate>192000||format<PCM_S16||format>PCM_S32){
        *r=(recording){.dir=-1,.fd=-1};return EINVAL;
    }
    return prepare(r,card,rate,format);
}
static int create_wav(recording *r) {
    char stamp[24] = "voice";
    time_t t = time(NULL);
    struct tm local;
    if (localtime_r(&t, &local))
        strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &local);
    for (int i = 0; i <= 999; i++) {
        const char *prefix=record_native(r)?"BT":"REC";
        if (!i) snprintf(r->name, sizeof r->name, "%s-%s.wav",prefix,stamp);
        else snprintf(r->name, sizeof r->name, "%s-%s-%03d.wav",prefix,stamp,i);
        r->fd = openat(r->dir, r->name, O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW, 0644);
        if (r->fd >= 0) return header(r);
        if (errno != EEXIST) return errno;
    }
    return EEXIST;
}

// Reserve a distinct destination for a verified 8 kHz memo. Never open an
// existing name for writing, even when a second conversion races us.
int record_copy_target(recording *r, int dir, const char *name, uint32_t original_bytes) {
    *r=(recording){.dir=-1,.fd=-1,.rate=RATE,.sample_bytes=2,.input_bytes=2};
    if (!original_bytes || original_bytes%2 || original_bytes/2 > MAX_AUDIO/GROUP)
        return EFBIG;
    if (!*name || strchr(name,'/') || strlen(name)>=sizeof r->name) return EINVAL;
    struct statvfs disk;
    if (fstatvfs(dir,&disk)) return errno;
    uint64_t output=(uint64_t)(original_bytes/2)*GROUP;
    if ((uint64_t)disk.f_bavail*disk.f_frsize < output+RESERVE+5*BYTES_SEC)
        return ENOSPC;
    r->dir=fcntl(dir,F_DUPFD_CLOEXEC,3);
    if (r->dir<0) return errno;
    strcpy(r->name,name);
    r->fd=openat(dir,name,O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    int e=r->fd<0 ? errno : header(r);
    if (e) record_abort(r);
    return e;
}

// Six-phase band-limited interpolation. Phase zero is the input sample,
// so reviewing on the 8 kHz headset can recover the original PCM exactly.
static int32_t taps[UPSAMPLE][2*HALF];
static void init_filter(void) {
    if (taps[0][HALF-1]) return;
    // Only the UI thread calls this writer.
    const double pi=acos(-1.0);
    taps[0][HALF-1]=65536;
    for (int phase=1;phase<UPSAMPLE;phase++) {
        double weight[2*HALF], total=0;
        for (int k=0;k<2*HALF;k++) {
            double x=(k-HALF+1)-(double)phase/UPSAMPLE;
            double t=pi*x/HALF;
            double window=0.42+0.5*cos(t)+0.08*cos(2*t);
            weight[k]=window*sin(pi*x)/(pi*x);
            total+=weight[k];
        }
        int sum=0;
        for (int k=0;k<2*HALF;k++) {
            taps[phase][k]=(int32_t)lround(weight[k]*65536/total);
            sum+=taps[phase][k];
        }
        taps[phase][HALF-1]+=65536-sum;
    }
}

static void interpolate(recording *r, unsigned char *out) {
    for (int phase=0;phase<UPSAMPLE;phase++) {
        int64_t sum=32768;
        for (int k=0;k<2*HALF;k++) sum+=(int64_t)r->history[k]*taps[phase][k];
        int v=(int)(sum>>16);
        if (v>32767) v=32767;
        if (v< -32768) v=-32768;
        out[0]=out[2]=(unsigned char)v;
        out[1]=out[3]=(unsigned char)((uint16_t)v>>8);
        out+=4;
    }
}
static void shift(recording *r, int16_t value) {
    memmove(r->history,r->history+1,(2*HALF-1)*sizeof(int16_t));
    r->history[2*HALF-1]=value;
}
static int emit(recording *r, const unsigned char *block, size_t n) {
    int e=store(r->fd,block,n,(off_t)44+r->bytes);
    if (e) r->failed=true;
    else r->bytes+=n;
    return e;
}
static int checkpoint(recording *r){
    int error;
    unsigned second=record_byte_rate(r);
    if(r->bytes-r->checked>=5*second){
        if((error=header(r))||(error=space(r)))return error;
        r->checked=r->bytes;
        if(r->bytes-r->synced>=30*second){
            if(fdatasync(r->fd))return errno;
            r->synced=r->bytes;
        }
    }
    return 0;
}
static int append_native(recording *r,const unsigned char *p,size_t n){
    unsigned in=r->input_bytes*2,out=record_frame_bytes(r);
    uint32_t limit=0xffff0000u-0xffff0000u%out;
    if((uint64_t)n+r->native_pending>(uint64_t)(limit-r->bytes)/out*in+in-1)return EFBIG;
    unsigned char work[8192];size_t used=0;
    while(n){
        unsigned take=in-r->native_pending;
        if(take>n)take=(unsigned)n;
        memcpy(r->native_carry+r->native_pending,p,take);
        p+=take;n-=take;r->native_pending+=take;
        if(r->native_pending!=in)continue;
        r->native_pending=0;
        if(r->fd<0){int e=create_wav(r);if(e)return e;}
        for(unsigned channel=0;channel<2;++channel){
            const unsigned char *sample=r->native_carry+channel*r->input_bytes;
            unsigned k=r->sample_bytes;
            int amplitude=abs((int)(int16_t)(sample[k-2]|((unsigned)sample[k-1]<<8)));
            if(amplitude>r->peak)r->peak=amplitude;
            if(amplitude>r->maximum)r->maximum=amplitude;
            memcpy(work+used,sample,k);used+=k;
        }
        ++r->received;
        if(used+out>sizeof work){int e=emit(r,work,used);if(e)return e;used=0;}
    }
    if(used){int e=emit(r,work,used);if(e)return e;}
    return checkpoint(r);
}
int record_append(recording *r, const unsigned char *p, size_t n) {
    if (!n) return 0;
    if (r->dir<0 || r->sealed || r->failed) return EBADF;
    if(record_native(r))return append_native(r,p,n);
    if (n > (MAX_AUDIO/GROUP-r->received)*2u - (unsigned)r->odd) return EFBIG;
    if (n==1 && !r->odd) { r->carry=*p; r->odd=true; return 0; }
    int error;
    if (r->fd<0 && (error=create_wav(r))) return error;
    init_filter();
    unsigned char block[GROUP*256];
    size_t used=0;
    while (n) {
        if (!r->odd) {
            r->carry=*p++; r->odd=true;
            if (!--n) break;
        }
        int16_t sample=(int16_t)(r->carry|((unsigned)*p++<<8));
        r->odd=false; --n;
        int amplitude=abs((int)sample);
        if (amplitude>r->peak) r->peak=amplitude;
        if (amplitude>r->maximum) r->maximum=amplitude;
        if (!r->received++) {
            for (int k=0;k<2*HALF;k++) r->history[k]=sample;
        }
        shift(r,sample);
        if (r->pending<HALF) {r->pending++;continue;}
        interpolate(r,block+used); used+=GROUP;
        if (used==sizeof block) {
            if ((error=emit(r,block,used))) return error;
            used=0;
        }
    }
    if (used && (error=emit(r,block,used))) return error;
    return checkpoint(r);
}

static int same_file(const recording *r, struct stat *st) {
    struct stat entry;
    if (r->fd<0 || r->dir<0) return EBADF;
    if (fstat(r->fd,st) || fstatat(r->dir,r->name,&entry,AT_SYMLINK_NOFOLLOW))
        return errno;
    if (!S_ISREG(entry.st_mode) || st->st_dev!=entry.st_dev || st->st_ino!=entry.st_ino)
        return ESTALE;
    return 0;
}
void record_release(recording *r) {
    if (r->fd>=0) close(r->fd);
    if (r->dir>=0) close(r->dir);
    r->fd=r->dir=-1;
}
void record_abort(recording *r) {
    struct stat st;
    if (!r->sealed && !same_file(r,&st)) unlinkat(r->dir,r->name,0);
    record_release(r);
}

// Flush the filter tail with constant extension. Keep the file and directory
// pinned while the review screen is visible to protect against name reuse.
int record_seal(recording *r) {
    if (r->sealed || r->fd<0) return 0;
    int error=0;
    if (r->pending && !r->failed) {
        unsigned char tail[GROUP*HALF];
        for (unsigned i=0;i<r->pending;i++) {
            shift(r,r->history[2*HALF-1]);
            interpolate(r,tail+i*GROUP);
        }
        error=emit(r,tail,r->pending*GROUP);
        r->pending=0;
    }
    if (!r->bytes) { record_abort(r); return error; }
    if (ftruncate(r->fd,(off_t)44+r->bytes) && !error) error=errno;
    int err=header(r);
    if (!error) error=err;
    if (fsync(r->fd) && !error) error=errno;
    if (!error) error=same_file(r,&r->saved);
    r->sealed=!error;
    return error;
}
int record_finish(recording *r) {
    int e=record_seal(r);
    record_release(r);
    return e;
}
int record_check(const recording *r) {
    if (!r->sealed) return EBADF;
    struct stat now;
    int e=same_file(r,&now);
    if (e) return e;
    if (now.st_size!=(off_t)44+r->bytes ||
        now.st_mtim.tv_sec!=r->saved.st_mtim.tv_sec ||
        now.st_mtim.tv_nsec!=r->saved.st_mtim.tv_nsec ||
        now.st_ctim.tv_sec!=r->saved.st_ctim.tv_sec ||
        now.st_ctim.tv_nsec!=r->saved.st_ctim.tv_nsec) return ESTALE;
    return 0;
}
int record_delete(recording *r) {
    int e=record_check(r);
    if (e) return e;
    if (unlinkat(r->dir,r->name,0)) return errno;
    record_release(r);
    return 0;
}
