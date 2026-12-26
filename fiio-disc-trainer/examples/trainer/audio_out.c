#include "audio_out.h"
#include <stdatomic.h>

#include <asoundlib.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "disc_hw.h"

#define CHANNELS 2U
#define BT_OPEN_ATTEMPTS 10
#define BT_OPEN_DELAY_US 200000
#define BT_LATENCY_US 150000
#define BT_WRITE_RETRIES 60
#define BT_WRITE_DELAY_US 5000
#define LOCAL_WRITE_RETRIES 60
#define LOCAL_WRITE_DELAY_US 5000
#define LOCAL_BUFFER_NS 80000000ULL

// libasound 只作为设备上的运行时依赖存在，SDK 里没有头文件和链接库。
// 这里按 C ABI 声明用到的几个接口，应用不必新增构建依赖。
typedef struct {
    void *library;
    int (*pcm_open)(void **pcm, const char *name, int stream, int mode);
    int (*pcm_set_params)(void *pcm, int format, int access, unsigned int channels,
                          unsigned int rate, int soft_resample, unsigned int latency);
    long (*pcm_writei)(void *pcm, const void *buffer, unsigned long frames);
    int (*pcm_prepare)(void *pcm);
    int (*pcm_nonblock)(void *pcm, int enable);
    int (*pcm_start)(void *pcm);
    int (*pcm_drain)(void *pcm);
    int (*pcm_drop)(void *pcm);
    int (*pcm_close)(void *pcm);
} alsa_api;

enum {
    ALSA_STREAM_PLAYBACK = 0,
    ALSA_ACCESS_RW_INTERLEAVED = 3,
    ALSA_FORMAT_S32_LE = 10,
};

struct audio_out {
    bool bluetooth;
    unsigned int rate;
    unsigned int version;
    struct pcm *local;
    uint64_t local_deadline_ns;
    void *remote;
};

static alsa_api alsa;
static pthread_mutex_t route_lock = PTHREAD_MUTEX_INITIALIZER;
static char route_address[18];
static unsigned int route_version;
static unsigned int local_card = DISC_HW_PCM_CARD;
static unsigned int local_device = DISC_HW_PCM_DEVICE;

static bool load_alsa(void)
{
    if (alsa.library)
        return true;

    void *library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        fprintf(stderr, "Load libasound: %s\n", dlerror());
        return false;
    }

    alsa.pcm_open = dlsym(library, "snd_pcm_open");
    alsa.pcm_set_params = dlsym(library, "snd_pcm_set_params");
    alsa.pcm_writei = dlsym(library, "snd_pcm_writei");
    alsa.pcm_prepare = dlsym(library, "snd_pcm_prepare");
    alsa.pcm_nonblock = dlsym(library, "snd_pcm_nonblock");
    alsa.pcm_start = dlsym(library, "snd_pcm_start");
    alsa.pcm_drain = dlsym(library, "snd_pcm_drain");
    alsa.pcm_drop = dlsym(library, "snd_pcm_drop");
    alsa.pcm_close = dlsym(library, "snd_pcm_close");
    if (!alsa.pcm_open || !alsa.pcm_set_params || !alsa.pcm_writei ||
        !alsa.pcm_start || !alsa.pcm_drain || !alsa.pcm_drop || !alsa.pcm_close) {
        fprintf(stderr, "libasound is missing the PCM interface\n");
        dlclose(library);
        memset(&alsa, 0, sizeof(alsa));
        return false;
    }
    alsa.library = library;
    return true;
}

static void *open_bluetooth(const char *address, unsigned int rate)
{
    char name[80];
    snprintf(name, sizeof(name), "bluealsa:SRV=org.bluealsa,DEV=%s,PROFILE=a2dp", address);
    if (!load_alsa())
        return NULL;

    int result = -EINVAL;
    for (unsigned int attempt = 0; attempt < BT_OPEN_ATTEMPTS; ++attempt) {
        void *pcm = NULL;
        result = alsa.pcm_open(&pcm, name, ALSA_STREAM_PLAYBACK, 0);
        if (result == 0) {
            // 蓝牙编码器决定收 16 位还是 32 位，pcm.bluealsa 外层的 plug 会做换算。
            result = alsa.pcm_set_params(pcm, ALSA_FORMAT_S32_LE, ALSA_ACCESS_RW_INTERLEAVED,
                                         CHANNELS, rate, 1, BT_LATENCY_US);
            // Keep playback stoppable if a paired device stops consuming audio.
            if (result == 0 && alsa.pcm_nonblock) {
                int mode = alsa.pcm_nonblock(pcm, 1);
                if (mode < 0 && mode != -ENOSYS && mode != -EOPNOTSUPP)
                    result = mode;
            }
            if (result == 0) {
                fprintf(stderr, "Audio output: Bluetooth %s\n", address);
                return pcm;
            }
            fprintf(stderr, "Configure Bluetooth PCM at %u Hz: %s\n", rate, strerror(-result));
            alsa.pcm_close(pcm);
            return NULL;
        }
        usleep(BT_OPEN_DELAY_US);
    }
    fprintf(stderr, "Open Bluetooth PCM at %u Hz: %s\n", rate, strerror(-result));
    return NULL;
}

static struct pcm *open_local(unsigned int rate)
{
    struct pcm_config config = {
        .channels = CHANNELS,
        .rate = rate,
        .period_size = rate / 50,
        .period_count = 4,
        .format = PCM_FORMAT_S32_LE,
        .start_threshold = 1,
    };
    struct pcm *pcm = pcm_open(local_card, local_device, PCM_OUT, &config);
    if (pcm && pcm_is_ready(pcm) && pcm_prepare(pcm) == 0) {
        fprintf(stderr, "Audio output: hw:%u,%u\n", local_card, local_device);
        return pcm;
    }
    fprintf(stderr, "Open hw:%u,%u at %u Hz: %s\n", local_card, local_device, rate,
            pcm ? pcm_get_error(pcm) : "out of memory");
    if (pcm)
        pcm_close(pcm);
    return NULL;
}

/* Keep software playback no more than one configured PCM buffer ahead of
 * wall time, even if the driver unexpectedly accepts frames without blocking.
 * Normally the driver's blocking write does all the pacing. */
static void pace_local(audio_out *out, unsigned int count)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return;
    uint64_t ns = (uint64_t)now.tv_sec * 1000000000ULL + now.tv_nsec;
    if (out->local_deadline_ns < ns)
        out->local_deadline_ns = ns;
    out->local_deadline_ns += (uint64_t)count * 1000000000ULL / out->rate;
    if (out->local_deadline_ns > ns + LOCAL_BUFFER_NS) {
        uint64_t delay = out->local_deadline_ns - ns - LOCAL_BUFFER_NS;
        struct timespec wait = { .tv_sec = delay / 1000000000ULL,
                                 .tv_nsec = delay % 1000000000ULL };
        while (nanosleep(&wait, &wait) < 0 && errno == EINTR) {}
    }
}

static int write_local(audio_out *out, const int32_t *frames, unsigned int count)
{
    if (!out->local)
        return -1;
    int fd = pcm_get_file_descriptor(out->local);
    unsigned int retries = 0;
    while (count) {
        if (out->version != audio_out_route_version())
            return -1;
        /* The SDK's tinyalsa 1.1.1 can return 0 after its first write
         * (also after XRUN recovery), regardless of xfer.result. Its
         * subsequent writes return an actual frame count. Use the ALSA
         * kernel ABI directly so zero is never mistaken for a full block. */
        struct snd_xferi xfer = { .buf = (void *)frames, .frames = count };
        int result = ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer);
        long written = result < 0 ? -errno : xfer.result;
        if (written <= 0) {
            if (retries++ >= LOCAL_WRITE_RETRIES) {
                fprintf(stderr, "Wired PCM made no progress\n");
                return -1;
            }
            if (written == -EPIPE || written == -ESTRPIPE) {
                /* tinyalsa's cached prepared flag isn't updated by raw
                 * writes. Recover directly at the kernel PCM layer. */
                if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE, 0) < 0) {
                    perror("Recover wired PCM");
                    return -1;
                }
            } else if (written != 0 && written != -EAGAIN && written != -EINTR) {
                fprintf(stderr, "Wired PCM write: %s\n", strerror((int)-written));
                return -1;
            }
            usleep(LOCAL_WRITE_DELAY_US);
            continue;
        }
        if ((unsigned long)written > count)
            return -1;
        retries = 0;
        pace_local(out, (unsigned int)written);
        frames += written * CHANNELS;
        count -= (unsigned int)written;
    }
    return 0;
}

static int write_bluetooth(audio_out *out, const int32_t *frames, unsigned int count)
{
    unsigned int retries = 0;
    while (count) {
        if (out->version != audio_out_route_version())
            return -1;
        long written = alsa.pcm_writei(out->remote, frames, count);
        // ALSA returns frames consumed. Zero means retry the very same frames.
        if (written <= 0) {
            if (retries++ >= BT_WRITE_RETRIES)
                return -1;
            if (written == -EPIPE || written == -ESTRPIPE) {
                if (alsa.pcm_prepare && alsa.pcm_prepare(out->remote) < 0)
                    return -1;
            } else if (written != 0 && written != -EAGAIN && written != -EINTR) {
                fprintf(stderr, "Bluetooth PCM write: %s\n", strerror((int)-written));
                return -1;
            }
            usleep(BT_WRITE_DELAY_US);
            continue;
        }
        if ((unsigned long)written > count)
            return -1;
        retries = 0;
        frames += written * CHANNELS;
        count -= (unsigned int)written;
    }
    return 0;
}

static int drain_local(audio_out *out)
{
    if (!out->local)
        return -1;
    int result;
    do {
        result = ioctl(pcm_get_file_descriptor(out->local), SNDRV_PCM_IOCTL_DRAIN);
    } while (result < 0 && errno == EINTR);
    if (result < 0 && errno != EPIPE) {
        perror("PCM drain");
        return -1;
    }
    // At EOF an underrun means the last queued samples have already played.
    // The player closes this PCM immediately after draining.
    return 0;
}

static int drain_bluetooth(audio_out *out)
{
    // 敲击音只有一块数据，常常没到 snd_pcm_set_params 设的启动阈值。
    // 不先 start 的话 drain 会把整块丢掉，这里补一次，已在播放时返回 -EBADFD。
    alsa.pcm_start(out->remote);
    for (unsigned retry = 0; retry <= BT_WRITE_RETRIES; ++retry) {
        if (out->version != audio_out_route_version())
            return -1;
        int result = alsa.pcm_drain(out->remote);
        if (result == 0 || result == -EPIPE)
            return 0;
        if (result != -EINTR && result != -EAGAIN) {
            fprintf(stderr, "Bluetooth PCM drain: %s\n", strerror(-result));
            return -1;
        }
        usleep(BT_WRITE_DELAY_US);
    }
    return -1;
}

void audio_out_set_bluetooth(const char *address)
{
    if (!address)
        address = "";
    // 同一个地址重连也要换版本号，蓝牙输出失败后才允许再次尝试。
    pthread_mutex_lock(&route_lock);
    snprintf(route_address, sizeof(route_address), "%s", address);
    ++route_version;
    pthread_mutex_unlock(&route_lock);
}

bool audio_out_bluetooth_active(void)
{
    pthread_mutex_lock(&route_lock);
    bool active = route_address[0] != '\0';
    pthread_mutex_unlock(&route_lock);
    return active;
}

unsigned int audio_out_route_version(void)
{
    pthread_mutex_lock(&route_lock);
    unsigned int version = route_version;
    pthread_mutex_unlock(&route_lock);
    return version;
}

void audio_out_set_local(unsigned int card, unsigned int device)
{
    local_card = card;
    local_device = device;
}

audio_out *audio_out_open(unsigned int rate, bool bluetooth)
{
    audio_out *out = calloc(1, sizeof(*out));
    if (!out)
        return NULL;
    out->rate = rate;

    char address[sizeof(route_address)];
    pthread_mutex_lock(&route_lock);
    memcpy(address, route_address, sizeof(address));
    out->version = route_version;
    pthread_mutex_unlock(&route_lock);

    if (bluetooth && address[0]) {
        out->remote = open_bluetooth(address, rate);
        if (out->remote) {
            out->bluetooth = true;
            return out;
        }

    }
    // Do not switch to the jack if a selected wireless route disappears.
    if (bluetooth || address[0]) { free(out); return NULL; }
    out->local = open_local(rate);
    if (!out->local) {
        free(out);
        return NULL;
    }
    return out;
}

bool audio_out_is_bluetooth(const audio_out *out)
{
    return out && out->bluetooth;
}

static atomic_uint bt_gain = 4096;
void audio_out_bt_level(unsigned level){
    static const unsigned gain[]={0,512,1024,2048,4096,6144,8192,11585,16384,23170,32768};
    if(level<=10) atomic_store(&bt_gain,gain[level]);
}

int audio_out_write(audio_out *out, const int32_t *frames, unsigned int count)
{
    if (!out || out->version != audio_out_route_version())
        return -1;
    if(!out->bluetooth) return write_local(out,frames,count);
    int32_t scaled[512*CHANNELS];
    while(count){
        unsigned n=count>512?512:count;
        unsigned gain=atomic_load(&bt_gain);
        for(unsigned i=0;i<n*CHANNELS;i++)
            scaled[i]=(int64_t)frames[i]*gain/32768;
        if(write_bluetooth(out,scaled,n)) return -1;
        frames+=n*CHANNELS;
        count-=n;
    }
    return 0;
}

int audio_out_drain(audio_out *out)
{
    if (!out || out->version != audio_out_route_version())
        return -1;
    return out->bluetooth ? drain_bluetooth(out) : drain_local(out);
}

/* Discard queued samples on a seek, rather than audibly playing the old
 * position before the first samples from the new position. */
int audio_out_discard(audio_out *out){
    if(!out||out->version!=audio_out_route_version())return -1;
    if(!out->bluetooth){
        if (!out->local) return -1;
        /* Do not reuse a stopped PCM with stale driver/library state. */
        ioctl(pcm_get_file_descriptor(out->local), SNDRV_PCM_IOCTL_DROP, 0);
        pcm_close(out->local);
        out->local = NULL;
        out->local_deadline_ns = 0;
        if (out->version != audio_out_route_version()) return -1;
        out->local = open_local(out->rate);
        return out->local && out->version == audio_out_route_version() ? 0 : -1;
    }
    if(!alsa.pcm_prepare||alsa.pcm_drop(out->remote)<0)return -1;
    return alsa.pcm_prepare(out->remote);
}

void audio_out_close(audio_out *out)
{
    if (!out)
        return;
    if (out->bluetooth) {
        // 丢弃还没编码的帧，避免退出流程被 A2DP 缓冲拖住。
        alsa.pcm_drop(out->remote);
        alsa.pcm_close(out->remote);
    } else if (out->local) {
        ioctl(pcm_get_file_descriptor(out->local), SNDRV_PCM_IOCTL_DROP, 0);
        pcm_close(out->local);
    }
    free(out);
}
