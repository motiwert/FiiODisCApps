#ifndef DISC_KEY_DETECT_H
#define DISC_KEY_DETECT_H

/* Offline chroma/profile estimator. No extra runtime library or GPL code.
 * PCM is observed before pitch/tempo processing. Approximately 6 kHz sampling,
 * 4096 point FFT, local spectral peaks and pitch-class profile correlation.
 * It is an estimate of the dominant key, not chord or modulation tracking. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#define KEY_N 4096
#define KEY_UNKNOWN (-1)
typedef struct {
    float re[KEY_N], im[KEY_N], window[KEY_N], chroma[12];
    float sum, rate;
    unsigned decimate, dec_count, used, windows, stable;
    int candidate, result;
} KeyDetector;

static inline int key_transpose(int key, int shift)
{
    return key < 0 || key >= 24 ? KEY_UNKNOWN :
        (key / 12) * 12 + ((key % 12 + shift % 12 + 12) % 12);
}
static inline void key_init(KeyDetector *d, unsigned rate)
{
    memset(d, 0, sizeof *d);
    d->result = d->candidate = KEY_UNKNOWN;
    if (!rate) return;
    d->decimate = rate / 6000;
    if (!d->decimate) d->decimate = 1;
    d->rate = (float)rate / d->decimate;
    for (unsigned i = 0; i < KEY_N; ++i)
        d->window[i] = .5f - .5f * cosf(2.f * (float)M_PI * i / (KEY_N - 1));
}
static inline int key_profile(const float chroma[12], float *margin)
{
    /* Conventional major/minor tonal profiles, rotated over the chroma. */
    static const float profiles[2][12] = {
        {6.35f,2.23f,3.48f,2.33f,4.38f,4.09f,2.52f,5.19f,2.39f,3.66f,2.29f,2.88f},
        {6.33f,2.68f,3.52f,5.38f,2.60f,3.53f,2.54f,4.75f,3.98f,2.69f,3.34f,3.17f}
    };
    float mean = 0, norm = 0, max = 0;
    unsigned significant = 0;
    *margin = 0;
    for (int i = 0; i < 12; ++i) { mean += chroma[i] / 12.f; if (chroma[i] > max) max = chroma[i]; }
    if (max <= 0) return KEY_UNKNOWN;
    for (int i = 0; i < 12; ++i) {
        float z = chroma[i] - mean; norm += z*z;
        if (chroma[i] > .15f * max) ++significant;
    }
    if (significant < 3 || norm < 1e-12f) return KEY_UNKNOWN;
    float best = -2.f, runner = -2.f;
    int answer = KEY_UNKNOWN;
    for (int mode = 0; mode < 2; ++mode) {
        float av = 0, vn = 0;
        for (int n = 0; n < 12; ++n) av += profiles[mode][n] / 12.f;
        for (int n = 0; n < 12; ++n) {float z = profiles[mode][n]-av; vn += z*z;}
        for (int root = 0; root < 12; ++root) {
            float corr = 0;
            for (int n = 0; n < 12; ++n)
                corr += (chroma[(root+n)%12]-mean)*(profiles[mode][n]-av);
            corr /= sqrtf(vn*norm);
            if (corr > best) {runner = best; best = corr; answer = mode*12+root;}
            else if (corr > runner) runner = corr;
        }
    }
    *margin = best-runner;
    return best >= .55f && *margin >= .035f ? answer : KEY_UNKNOWN;
}
static inline void key_window(KeyDetector *d)
{
    float energy = 0;
    for (unsigned i = 0; i < KEY_N; ++i) {
        energy += d->re[i]*d->re[i];
        d->re[i] *= d->window[i]; d->im[i] = 0;
    }
    if (energy < KEY_N * 1e-9f) return;
    for (unsigned i=1,j=0;i<KEY_N;++i) {
        unsigned bit=KEY_N>>1;
        for (;j&bit;bit>>=1) j^=bit;
        j^=bit;
        if(i<j){float v=d->re[i];d->re[i]=d->re[j];d->re[j]=v;}
    }
    for (unsigned len=2;len<=KEY_N;len<<=1) {
        float angle=-2.f*(float)M_PI/len, cr=cosf(angle), ci=sinf(angle);
        for (unsigned i=0;i<KEY_N;i+=len) {
            float wr=1.f,wi=0.f;
            for (unsigned j=0;j<len/2;++j) {
                unsigned a=i+j,b=a+len/2;
                float r=wr*d->re[b]-wi*d->im[b], m=wr*d->im[b]+wi*d->re[b];
                d->re[b]=d->re[a]-r;d->im[b]=d->im[a]-m;
                d->re[a]+=r;d->im[a]+=m;
                float w=wr*cr-wi*ci;wi=wr*ci+wi*cr;wr=w;
            }
        }
    }
    float peak=0;
    for(unsigned k=0;k<KEY_N/2;++k) {
        d->re[k]=hypotf(d->re[k],d->im[k]);
        if(d->re[k]>peak)peak=d->re[k];
    }
    float local[12]={0}, total=0;
    for(unsigned k=2;k<KEY_N/2-1;++k) {
        float a=d->re[k-1],b=d->re[k],c=d->re[k+1];
        float freq=k*d->rate/KEY_N;
        if(freq<65.f||freq>2200.f||b<peak*.035f||b<=a||b<c)continue;
        float delta=.5f*(a-c)/(a-2*b+c);
        freq=(k+delta)*d->rate/KEY_N;
        float note=69.f+12.f*log2f(freq/440.f);
        int midi=(int)lroundf(note);
        float tuning=fabsf(note-midi);
        if(tuning>.45f)continue;
        float weight=b*(1.f-tuning)*sqrtf(220.f/freq);
        local[(midi%12+12)%12]+=weight;total+=weight;
    }
    if(total<=0)return;
    for(int i=0;i<12;++i)d->chroma[i]+=local[i]/total;
    if(++d->windows<5)return;
    float margin;
    int next=key_profile(d->chroma,&margin);
    if(next==d->candidate)++d->stable;
    else {d->candidate=next;d->stable=1;}
    if(d->stable>=2)d->result=next;
}
static inline void key_feed(KeyDetector *d, const int32_t *pcm, unsigned frames)
{
    if(!d->decimate)return;
    /* Cap analysis at approximately the first minute; no full-track buffer. */
    for(unsigned i=0;i<frames&&d->windows<90;++i){
        d->sum += ((float)pcm[2*i] + (float)pcm[2*i+1]) * (1.f/4294967296.f);
        if(++d->dec_count==d->decimate){
            d->re[d->used++]=d->sum/d->decimate;
            d->sum=0;d->dec_count=0;
            if(d->used==KEY_N){key_window(d);d->used=0;}
        }
    }
}
#endif
