// Mono S16_LE from the DISC's BlueALSA voice source.
#include "record.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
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
    h[20] = 1; h[22] = 1;
    le32(h+24, RATE);
    le32(h+28, BYTES_SEC);
    h[32] = 2; h[34] = 16;
    memcpy(h+36, "data", 4);
    le32(h+40, r->bytes);
    return store(r->fd, h, sizeof h, 0);
}
static int space(recording *r) {
    struct statvfs disk;
    if (fstatvfs(r->dir, &disk)) return errno;
    if (disk.f_flag & ST_RDONLY) return EROFS;
    return (uint64_t)disk.f_bavail * disk.f_frsize < RESERVE + BYTES_SEC*5 ? ENOSPC : 0;
}
int record_prepare(recording *r, const char *card) {
    *r = (recording){.fd=-1, .dir=-1};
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
static int create_wav(recording *r) {
    char stamp[24] = "voice";
    time_t t = time(NULL);
    struct tm local;
    if (localtime_r(&t, &local))
        strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &local);
    for (int i = 0; i <= 999; i++) {
        if (!i) snprintf(r->name, sizeof r->name, "REC-%s.wav", stamp);
        else snprintf(r->name, sizeof r->name, "REC-%s-%03d.wav", stamp, i);
        r->fd = openat(r->dir, r->name, O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW, 0644);
        if (r->fd >= 0) return header(r);
        if (errno != EEXIST) return errno;
    }
    return EEXIST;
}
static int samples(recording *r, const unsigned char *p, size_t n) {
    if (n > MAX_AUDIO - r->bytes) return EFBIG;
    int error = store(r->fd, p, n, (off_t)44 + r->bytes);
    if (error) return error;
    r->bytes += n;
    for (size_t i=0; i<n; i+=2) {
        int v = (int16_t)((unsigned)p[i] | ((unsigned)p[i+1]<<8));
        if (v < 0) v = -v;
        if (v > r->peak) r->peak = v;
        if (v > r->maximum) r->maximum = v;
    }
    return 0;
}
int record_append(recording *r, const unsigned char *p, size_t n) {
    if (!n) return 0;
    if (r->dir < 0) return EBADF;
    int error;
    if (n >= 2 || r->odd) {
        if (r->fd < 0 && (error = create_wav(r))) return error;
        if (r->odd) {
            unsigned char first[2] = {r->carry, *p++};
            if ((error = samples(r, first, 2))) return error;
            n--;
            r->odd = false;
        }
        if ((error = samples(r, p, n - (n & 1)))) return error;
    }
    if (n & 1) { r->odd = true; r->carry = p[n-1]; }
    if (r->bytes - r->checked >= 5*BYTES_SEC) {
        if ((error = header(r)) || (error = space(r))) return error;
        r->checked = r->bytes;
        if (r->bytes - r->synced >= 30*BYTES_SEC) {
            if (fdatasync(r->fd)) return errno;
            r->synced = r->bytes;
        }
    }
    return 0;
}
int record_finish(recording *r) {
    int error = 0;
    if (r->fd >= 0) {
        if (!r->bytes) {
            struct stat a, b;
            if (!fstat(r->fd, &a) && !fstatat(r->dir, r->name, &b, AT_SYMLINK_NOFOLLOW)
                && a.st_dev == b.st_dev && a.st_ino == b.st_ino)
                unlinkat(r->dir, r->name, 0);
        } else {
            if (ftruncate(r->fd, (off_t)44 + r->bytes)) error = errno;
            int err = header(r);
            if (!error) error = err;
            if (fsync(r->fd) && !error) error = errno;
        }
        if (close(r->fd) && !error) error = errno;
        r->fd = -1;
    }
    if (r->dir >= 0) close(r->dir);
    r->dir = -1;
    return error;
}
