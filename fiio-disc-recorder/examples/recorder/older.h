#ifndef RECORDER_OLDER_H
#define RECORDER_OLDER_H
#include <dirent.h>
#include <sys/statvfs.h>

// Offer only the exact untagged 8 kHz WAV layout produced by Recorder v1.
// Keep one input open and create a separate, exclusively owned output.
static struct {
    DIR *dir;
    int input;
    struct stat original;
    uint32_t count, done;
    char name[48], target[48];
    recording output;
} old={.input=-1,.output={.fd=-1,.dir=-1}};

static void close_old(void) {
    if (old.input>=0) close(old.input);
    old.input=-1;
    if (old.dir) closedir(old.dir);
    old.dir=NULL;
    record_abort(&old.output);
}
static uint32_t get32(const unsigned char *b) {
    return b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
}
static bool old_name(const char *name) {
    if (strncmp(name,"REC-",4)) return false;
    const char *p=name+4;
    if (!strncmp(p,"voice",5)) p+=5;
    else {
        for (int i=0;i<15;i++,p++)
            if (i==8 ? *p!='-' : !isdigit((unsigned char)*p)) return false;
    }
    if (*p=='-') {
        p++;
        for (int i=0;i<3;i++,p++) if (!isdigit((unsigned char)*p)) return false;
    }
    return !strcmp(p,".wav");
}
static bool inspect_old(const char *name) {
    if (!old_name(name)) return false;
    int dir=dirfd(old.dir);
    size_t stem=strlen(name)-4;
    if (stem+sizeof "-48k.wav">sizeof old.target) return false;
    memcpy(old.target,name,stem);
    strcpy(old.target+stem,"-48k.wav");
    struct stat st;
    if (!fstatat(dir,old.target,&st,AT_SYMLINK_NOFOLLOW) || errno!=ENOENT) return false;
    int fd=openat(dir,name,O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
    if (fd<0) return false;
    unsigned char h[44];
    if (fstat(fd,&st) || !S_ISREG(st.st_mode) || pread(fd,h,44,0)!=44 ||
        memcmp(h,"RIFF",4) || memcmp(h+8,"WAVEfmt ",8) || get32(h+16)!=16 ||
        get32(h+20)!=0x10001 || get32(h+24)!=MIC_RATE || get32(h+28)!=MIC_RATE*2 ||
        get32(h+32)!=0x100002 || memcmp(h+36,"data",4) || get32(h+40)%2 ||
        !get32(h+40) || get32(h+4)!=(uint64_t)get32(h+40)+36 ||
        st.st_size!=(off_t)44+get32(h+40)) {
        close(fd); return false;
    }
    strcpy(old.name,name);
    old.input=fd;old.count=get32(h+40);old.done=0;old.original=st;
    return true;
}
static void browse_old(void) {
    if (!old.dir) {
        int root=open(CARD_ROOT,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        int fd=root<0 ? -1 : openat(root,SAVE_DIR,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if (root>=0) close(root);
        if (fd>=0 && !(old.dir=fdopendir(fd))) close(fd);
        if (!old.dir) {show(OLDER,"No recordings found");return;}
    }
    if (old.input>=0) { close(old.input);old.input=-1; }
    show(SEARCH_OLD,"");
}
static void find_old(void) {
    for (int i=0;i<24;i++) {
        struct dirent *e=readdir(old.dir);
        if (!e) { close_old();show(OLDER,"No more old memos");return; }
        if (inspect_old(e->d_name)) {show(OLDER,"");return;}
    }
}
static void convert_old(void) {
    if (state!=OLDER || old.input<0) return;
    int e=record_copy_target(&old.output,dirfd(old.dir),old.target,old.count);
    if (e) {
        show(OLDER,e==EFBIG?"Memo too long":e==EEXIST?"Copy already exists":storage_message(e));
        return;
    }
    old.done=0;
    show(CONVERTING,"");
}
static void copy_chunk(void) {
    unsigned char data[4096];
    size_t n=old.count-old.done;
    if (n>sizeof data) n=sizeof data;
    ssize_t got=pread(old.input,data,n,(off_t)44+old.done);
    if (got<0 && errno==EINTR) return;
    int error=got==(ssize_t)n ? record_append(&old.output,data,n) : EIO;
    if (!error) old.done+=n;
    if (!error && old.done<old.count) return;
    struct stat st;
    if (!error && (fstat(old.input,&st) || st.st_size!=old.original.st_size ||
            st.st_mtim.tv_sec!=old.original.st_mtim.tv_sec ||
            st.st_mtim.tv_nsec!=old.original.st_mtim.tv_nsec)) error=ESTALE;
    if (!error) error=record_seal(&old.output);
    if (error) {
        record_abort(&old.output);
        show(OLDER,error==ESTALE?"File changed":storage_message(error));
        return;
    }
    record_release(&old.output);
    close(old.input);old.input=-1;
    show(COPIED,"");
}
#endif
