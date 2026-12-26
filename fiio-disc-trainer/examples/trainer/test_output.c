/* Exercise actual Trainer wired output logic against a simulated kernel PCM.
 * No sound device or firmware blobs required on the host. */
#define ioctl mock_ioctl
#define clock_gettime mock_clock_gettime
#define nanosleep mock_nanosleep
#define usleep mock_usleep
#include "audio_out.c"
#include <assert.h>
#include <stdarg.h>

static unsigned opens, closes, prepares, drops, received, calls;
static int fake_pcm[32];
static struct pcm *active;
static bool fail_open;
static uint64_t now_ns;
enum { NORMAL, RECOVER, STALL, BAD_COUNT, ERROR } behavior;

struct pcm *pcm_open(unsigned card, unsigned dev, unsigned flags,
                     const struct pcm_config *config)
{
    assert(card == DISC_HW_PCM_CARD && dev == DISC_HW_PCM_DEVICE);
    assert(flags == PCM_OUT && config->channels == 2 && config->rate == 48000);
    assert(config->period_size == 960 && config->period_count == 4);
    assert(!active);
    if (fail_open) return NULL;
    assert(opens < sizeof fake_pcm / sizeof fake_pcm[0]);
    return active = (struct pcm *)&fake_pcm[opens++];
}
int pcm_is_ready(const struct pcm *p) { assert(p == active); return 1; }
int pcm_prepare(struct pcm *p) { assert(p == active); ++prepares; return 0; }
int pcm_close(struct pcm *p) { assert(p && p == active); active = NULL; ++closes; return 0; }
int pcm_get_file_descriptor(const struct pcm *p) { assert(p && p == active); return 12; }
const char *pcm_get_error(const struct pcm *p) { (void)p; return "fake error"; }

int mock_clock_gettime(clockid_t clock, struct timespec *ts)
{
    assert(clock == CLOCK_MONOTONIC);
    ts->tv_sec = now_ns / 1000000000ULL;
    ts->tv_nsec = now_ns % 1000000000ULL;
    return 0;
}
int mock_nanosleep(const struct timespec *req, struct timespec *rem)
{
    (void)rem;
    now_ns += (uint64_t)req->tv_sec * 1000000000ULL + req->tv_nsec;
    return 0;
}
int mock_usleep(useconds_t us) { now_ns += (uint64_t)us * 1000; return 0; }

int mock_ioctl(int fd, unsigned long request, ...)
{
    assert(fd == 12 && active);
    if (request == SNDRV_PCM_IOCTL_DROP) { ++drops; return 0; }
    if (request == SNDRV_PCM_IOCTL_PREPARE) { ++prepares; return 0; }
    if (request == SNDRV_PCM_IOCTL_DRAIN) return 0;
    assert(request == SNDRV_PCM_IOCTL_WRITEI_FRAMES);
    va_list args;
    va_start(args, request);
    struct snd_xferi *xfer = va_arg(args, struct snd_xferi *);
    va_end(args);
    const int32_t *samples = xfer->buf;
    /* Reattempt the SAME data after a zero/error and advance only by
     * the kernel's actual frame count after a partial write. */
    assert(samples[0] == (int32_t)received && samples[1] == -(int32_t)received);
    if (behavior == STALL) { ++calls; xfer->result = 0; return 0; }
    if (behavior == BAD_COUNT) { xfer->result = xfer->frames + 1; return 0; }
    if (behavior == ERROR) { errno = EIO; return -1; }
    if (behavior == RECOVER) {
        switch (calls++) {
        case 0: xfer->result = 0; return 0;
        case 1: errno = EINTR; return -1;
        case 2: errno = EAGAIN; return -1;
        case 3: errno = EPIPE; return -1;
        case 4: xfer->result = -ESTRPIPE; return 0;
        default: break;
        }
    }
    unsigned n = xfer->frames;
    if (behavior == RECOVER && n > 13) n = 13;
    for (unsigned i = 0; i < n; ++i) {
        assert(samples[2*i] == (int32_t)(received+i));
        assert(samples[2*i+1] == -(int32_t)(received+i));
    }
    received += n;
    xfer->result = n;
    return 0;
}

int main(void)
{
    int32_t samples[480 * 2];
    audio_out *out = audio_out_open(48000, false);
    assert(out && active && opens == 1 && prepares == 1);
    for (unsigned seek = 0; seek < 8; ++seek) {
        /* First write after repeated seeks can be interrupted, zero-length
         * or partially accepted; none may discard samples. */
        if (seek) assert(audio_out_discard(out) == 0);
        assert(opens == seek + 1 && closes == seek && drops == seek);
        received = calls = 0;
        behavior = RECOVER;
        unsigned before = prepares;
        for (unsigned j = 0; j < 480; ++j) {
            samples[2*j] = j; samples[2*j+1] = -(int32_t)j;
        }
        assert(audio_out_write(out, samples, 480) == 0);
        assert(received == 480 && calls > 5 && prepares == before + 2);
    }
    /* A driver that accepts frames instantly still cannot run 1 second of
     * unmodified playback in much less than real time. */
    assert(audio_out_discard(out) == 0);
    behavior = NORMAL;
    received = 0;
    uint64_t start = now_ns;
    for (unsigned block = 0; block < 100; ++block) {
        for (unsigned j = 0; j < 480; ++j) {
            samples[2*j] = block*480+j;
            samples[2*j+1] = -samples[2*j];
        }
        assert(audio_out_write(out, samples, 480) == 0);
    }
    assert(received == 48000);
    assert(now_ns - start == 1000000000ULL - LOCAL_BUFFER_NS);
    assert(audio_out_drain(out) == 0);
    received = calls = 0;
    samples[0] = samples[1] = 0;
    behavior = STALL;
    assert(audio_out_write(out, samples, 480) < 0);
    assert(received == 0 && calls == LOCAL_WRITE_RETRIES + 1);
    behavior = BAD_COUNT;
    assert(audio_out_write(out, samples, 480) < 0);
    behavior = ERROR;
    assert(audio_out_write(out, samples, 480) < 0);
    /* An unsuccessful reopen must surface an output error, not access a
     * closed PCM or silently fall back to another route. */
    fail_open = true;
    assert(audio_out_discard(out) < 0 && !active);
    assert(audio_out_write(out, samples, 480) < 0);
    assert(audio_out_drain(out) < 0);
    audio_out_close(out);
    assert(opens == closes && drops == closes);
    puts("Trainer wired output: repeated seek, real frame counts, XRUNs, pacing and failed reopen passed");
}
