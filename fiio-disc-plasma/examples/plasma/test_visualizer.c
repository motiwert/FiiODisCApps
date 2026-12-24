#include "visual_capture.h"
#include "visualizer.h"
#include <assert.h>
#include <stdio.h>
static Visualizer v;
static VisSnapshot s;
static uint32_t image[VS_W*VS_W];
static int32_t pcm[2*VIS_FFT];
static void tone(unsigned rate,unsigned hz,bool antiphase,unsigned blocks){
    capture_begin(rate);
    unsigned phase=0;
    for(unsigned b=0;b<blocks;++b){
        for(unsigned i=0;i<VIS_FFT;++i,++phase){
            int32_t a=(int32_t)(1073741824.*sin(2*VIS_PI*hz*phase/rate));
            pcm[2*i]=a;pcm[2*i+1]=antiphase?-a:a;
        }
        capture_feed(pcm,VIS_FFT);
    }
    assert(music_visual_snapshot(&s)&&s.count==VIS_FFT);
}
static unsigned maxbin(void){
    unsigned b=1;
    for(unsigned k=2;k<=VIS_FFT/2;++k)if(v.power[k]>v.power[b])b=k;
    return b;
}
int main(void){
    vis_init(&v);vis_reset(&v);
    const unsigned rates[]={8000,44100,48000,96000,192000,384000};
    const unsigned hz[]={100,440,880,3000};
    for(unsigned r=0;r<sizeof rates/sizeof *rates;++r){
        for(unsigned j=0;j<sizeof hz/sizeof *hz;++j){
            unsigned n=(rates[r]+47999)/48000;
            tone(rates[r],hz[j],true,n+2);
            assert(vis_analyze(&v,&s,SPECTRUM_MODE));
            float measured=maxbin()*s.rate/(float)VIS_FFT;
            assert(fabsf(measured-hz[j])<=s.rate/(float)VIS_FFT+.5f);
            float db=10*log10f(v.power[maxbin()]);
            assert(db< -5 && db> -13); /* stereo cancellation must not occur */
            assert(!vis_analyze(&v,&s,SPECTRUM_MODE));
            draw_visual(&v,image,&s,SPECTRUM_MODE,true);
        }
    }
    /* Roll the chronological ring, check the last sample at original rate. */
    capture_begin(48000);
    for(int i=0;i<VIS_FFT;++i){pcm[i*2]=i*65536;pcm[i*2+1]=-i*65536;}
    capture_feed(pcm,VIS_FFT);capture_feed(pcm,120);
    assert(music_visual_snapshot(&s)&&s.count==VIS_FFT&&s.left[0]==120&&s.left[VIS_FFT-1]==119&&s.right[VIS_FFT-1]==-119);
    /* Spectrogram history advances only for real new samples and wraps. */
    tone(48000,880,false,2);
    vis_reset(&v);
    for(unsigned i=0;i<VW+5;++i){s.serial++;assert(vis_analyze(&v,&s,SPECTROGRAM_MODE));}
    assert(v.filled==VW&&v.head==5);
    unsigned strongest=0;
    for(unsigned i=1;i<HIST_BANDS;++i)if(v.heat[i][0]>v.heat[strongest][0])strongest=i;
    float center=VIS_MIN_HZ*powf(v.high_hz/VIS_MIN_HZ,(strongest+.5f)/HIST_BANDS);
    assert(fabsf(center-880)<80);
    draw_visual(&v,image,&s,SPECTROGRAM_MODE,true);
    assert(image[(VY+VH-1-strongest*VH/HIST_BANDS)*VS_W+VX+VW-1]!=v.heat_color[0]);
    draw_visual(&v,image,&s,OSCILLOSCOPE_MODE,true);
    unsigned traces=0;for(unsigned i=0;i<VS_W*VS_W;++i)if(image[i]==0xff5de5d0||image[i]==0xffffbf70)++traces;
    assert(traces>200);
    capture_begin(48000);memset(pcm,0,sizeof pcm);capture_feed(pcm,VIS_FFT);
    assert(music_visual_snapshot(&s)&&vis_analyze(&v,&s,SPECTRUM_MODE));
    for(unsigned i=0;i<SPEC_BANDS;++i)assert(v.bars[i]==VIS_FLOOR&&v.peaks[i]==VIS_FLOOR);
    assert(!v.filled);
    capture_begin(0);assert(music_visual_snapshot(&s)&&!s.count&&!s.rate);
    puts("Visualizations: stereo PCM ring, anti-phase FFT frequency/amplitude across six rates, spectrogram history, scope traces and silence passed");
}
