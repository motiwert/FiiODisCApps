#ifndef DISC_VISUALIZER_H
#define DISC_VISUALIZER_H
#include "visual_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum VisualMode { PLASMA_MODE, SPECTROGRAM_MODE, SPECTRUM_MODE, OSCILLOSCOPE_MODE, VIS_MODE_COUNT };
static const char *const mode_name[]={"Plasma","Spectrogram","Spectrum analyzer","Oscilloscope"};
enum { VS_W=360, VX=63, VY=82, VW=250, VH=192, SPEC_BANDS=50, HIST_BANDS=100 };
#define VIS_PI 3.14159265358979323846
#define VIS_FLOOR (-80.f)
#define VIS_MIN_HZ 40.f
typedef struct {
    float window[VIS_FFT],cosine[VIS_FFT/2],sine[VIS_FFT/2],re[VIS_FFT],im[VIS_FFT],power[VIS_FFT/2+1];
    uint16_t reverse[VIS_FFT];
    float bars[SPEC_BANDS],peaks[SPEC_BANDS];
    unsigned char heat[HIST_BANDS][VW];
    uint32_t heat_color[256];
    float high_hz;
    unsigned rate,generation,head,filled;
    uint64_t serial;
    bool have_frame;
} Visualizer;

static float vis_clamp(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}
static unsigned vis_mix(unsigned a,unsigned b,unsigned n){return (a*(255-n)+b*n)/255;}
static uint32_t vis_rgb(unsigned r,unsigned g,unsigned b){return 0xff000000u|(r<<16)|(g<<8)|b;}
static void vis_init(Visualizer *v){
    memset(v,0,sizeof *v);
    for(unsigned i=0;i<VIS_FFT;++i){
        unsigned tmp=i,rev=0;
        for(unsigned j=VIS_FFT;j>1;j>>=1){rev=(rev<<1)|(tmp&1);tmp>>=1;}
        v->reverse[i]=(uint16_t)rev;
        v->window[i]=(float)(.5-.5*cos(2*VIS_PI*i/(VIS_FFT-1)));
    }
    for(unsigned i=0;i<VIS_FFT/2;++i){
        v->cosine[i]=(float)cos(-2*VIS_PI*i/VIS_FFT);v->sine[i]=(float)sin(-2*VIS_PI*i/VIS_FFT);
    }
    const uint32_t ramp[]={0xff080e1b,0xff192368,0xff9137a0,0xfff46149,0xffffdf76};
    for(unsigned i=0;i<256;++i){
        unsigned step=i/64,t=(i%64)*255/63,a=ramp[step],b=ramp[step+1];
        v->heat_color[i]=vis_rgb(vis_mix(a>>16&255,b>>16&255,t),vis_mix(a>>8&255,b>>8&255,t),vis_mix(a&255,b&255,t));
    }
    v->high_hz=20000.f;
}
static void vis_reset(Visualizer *v){
    v->head=v->filled=0;v->have_frame=false;
    memset(v->heat,0,sizeof v->heat);
    for(unsigned i=0;i<SPEC_BANDS;++i)v->bars[i]=v->peaks[i]=VIS_FLOOR;
}
/* One packed complex transform of L + iR. The conjugate bins contain the
 * sum of both channels' powers, so anti-phase stereo never disappears. */
static void vis_fft(Visualizer *v,const VisSnapshot *s){
    unsigned missing=VIS_FFT-s->count;
    for(unsigned i=0;i<VIS_FFT;++i){
        unsigned j=v->reverse[i];
        float w=v->window[i]/32768.f;
        v->re[j]=i<missing?0.f:w*s->left[i-missing];
        v->im[j]=i<missing?0.f:w*s->right[i-missing];
    }
    for(unsigned len=2;len<=VIS_FFT;len<<=1){
        unsigned half=len/2,step=VIS_FFT/len;
        for(unsigned off=0;off<VIS_FFT;off+=len){
            for(unsigned j=0,k=0;j<half;++j,k+=step){
                unsigned a=off+j,b=a+half;
                float r=v->re[b]*v->cosine[k]-v->im[b]*v->sine[k];
                float m=v->re[b]*v->sine[k]+v->im[b]*v->cosine[k];
                float ar=v->re[a],am=v->im[a];
                v->re[a]=ar+r;v->im[a]=am+m;v->re[b]=ar-r;v->im[b]=am-m;
            }
        }
    }
    const float norm=8.f/(VIS_FFT*(float)VIS_FFT);
    for(unsigned k=0;k<=VIS_FFT/2;++k){
        unsigned m=(VIS_FFT-k)&(VIS_FFT-1);
        float a=v->re[k]*v->re[k]+v->im[k]*v->im[k];
        float b=v->re[m]*v->re[m]+v->im[m]*v->im[m];
        v->power[k]=(a+b)*.5f*norm;
    }
}
static float vis_band(const Visualizer *v,unsigned band,unsigned bands){
    if(!v->rate||v->high_hz<=VIS_MIN_HZ)return VIS_FLOOR;
    float ratio=v->high_hz/VIS_MIN_HZ;
    float lo=VIS_MIN_HZ*powf(ratio,band/(float)bands)*VIS_FFT/v->rate;
    float hi=VIS_MIN_HZ*powf(ratio,(band+1.f)/bands)*VIS_FFT/v->rate;
    unsigned first=(unsigned)floorf(lo+.5f),last=(unsigned)floorf(hi+.5f);
    if(first<1)first=1;
    if(last>VIS_FFT/2)last=VIS_FFT/2;
    if(first>last)return VIS_FLOOR;
    float p=0.f;
    for(unsigned k=first;k<=last;++k)if(v->power[k]>p)p=v->power[k];
    return p>1e-8f?vis_clamp(10.f*log10f(p),VIS_FLOOR,0.f):VIS_FLOOR;
}
static bool vis_analyze(Visualizer *v,const VisSnapshot *s,enum VisualMode mode){
    if(!s->rate||s->count>VIS_FFT)return false;
    if(s->count<(mode==OSCILLOSCOPE_MODE?s->rate/50:VIS_FFT))return false;
    if(v->generation!=s->generation||v->rate!=s->rate){
        vis_reset(v);v->generation=s->generation;v->rate=s->rate;
        v->high_hz=fminf(20000.f,s->rate*.5f);
    }
    if(v->have_frame&&v->serial==s->serial)return false;
    v->have_frame=true;v->serial=s->serial;
    if(mode==OSCILLOSCOPE_MODE||mode==PLASMA_MODE)return true;
    vis_fft(v,s);
    if(mode==SPECTRUM_MODE){
        for(unsigned b=0;b<SPEC_BANDS;++b){
            float db=vis_band(v,b,SPEC_BANDS);
            v->bars[b]=fmaxf(db,v->bars[b]-3.f);
            v->peaks[b]=fmaxf(v->bars[b],v->peaks[b]-.75f);
        }
    }else{
        for(unsigned b=0;b<HIST_BANDS;++b){
            float db=vis_band(v,b,HIST_BANDS);
            v->heat[b][v->head]=(unsigned char)lroundf((db-VIS_FLOOR)*255/-VIS_FLOOR);
        }
        v->head=(v->head+1)%VW;
        if(v->filled<VW)++v->filled;
    }
    return true;
}
static void vrect(uint32_t *out,int x,int y,int w,int h,uint32_t color){
    if(x<0){w+=x;x=0;}if(y<0){h+=y;y=0;}
    if(x+w>VS_W)w=VS_W-x;
    if(y+h>VS_W)h=VS_W-y;
    if(w<=0||h<=0)return;
    for(int j=0;j<h;++j)for(int i=0;i<w;++i)out[(y+j)*VS_W+x+i]=color;
}
static void vline(uint32_t *out,int x,int y,int x2,int y2,uint32_t color){
    int dx=abs(x2-x),sx=x<x2?1:-1,dy=-abs(y2-y),sy=y<y2?1:-1,err=dx+dy;
    for(;;){
        if((unsigned)x<VS_W&&(unsigned)y<VS_W)out[y*VS_W+x]=color;
        if(x==x2&&y==y2)break;
        int e=2*err;
        if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}
    }
}
/* Tiny bitmap axis labels, drawn into the same framebuffer as the plots. */
static void vtext(uint32_t *out,int x,int y,const char *s,uint32_t color){
    static const char chars[]="0123456789-+.kHzmsdBFSLR";
    static const uint8_t bits[][5]={
        {31,17,17,17,31},{0,18,31,16,0},{29,21,21,21,23},{17,21,21,21,31},{7,4,4,4,31},
        {23,21,21,21,29},{31,21,21,21,29},{1,1,25,5,3},{31,21,21,21,31},{23,21,21,21,31},
        {4,4,4,4,4},{4,4,31,4,4},{0,0,16,0,0},{31,4,10,17,0},{31,4,4,4,31},
        {17,25,21,19,17},{31,2,4,2,28},{0,18,21,21,9},{14,17,17,17,31},
        {31,21,21,21,10},{31,5,5,5,1},{18,21,21,21,9},{31,16,16,16,16},{31,5,13,21,2}
    };
    for(;*s;++s,x+=6){
        const char *p=strchr(chars,*s);if(!p)continue;
        for(int j=0;j<5;++j)for(int k=0;k<5;++k)if(bits[p-chars][j]&(1u<<k))vrect(out,x+j,y+k*2,1,2,color);
    }
}
static int freq_pos(float hz,float high,int span){
    if(hz<VIS_MIN_HZ||hz>high||high<=VIS_MIN_HZ)return -1;
    return (int)lroundf(logf(hz/VIS_MIN_HZ)/logf(high/VIS_MIN_HZ)*(span-1));
}
static void draw_visual(Visualizer *v,uint32_t *out,const VisSnapshot *s,enum VisualMode mode,bool active){
    const uint32_t bg=0xff090f1c,grid=0xff25354a,axis=0xffa4b5ca,mint=0xff5de5d0,amber=0xffffbf70;
    for(unsigned i=0;i<VS_W*VS_W;++i)out[i]=bg;
    vrect(out,VX,VY,VW,VH,0xff101a2b);
    float high=v->high_hz;
    const float ticks[]={50,100,200,500,1000,2000,5000,10000,20000};
    const char *names[]={"50","100","200","500","1k","2k","5k","10k","20k"};
    if(mode==SPECTRUM_MODE){
        const char *db[]={"0","-20","-40","-60","-80"};
        vtext(out,VX,65,"dBFS",axis);
        for(unsigned i=0;i<5;++i){
            int y=VY+i*(VH-1)/4;
            vrect(out,VX,y,VW,1,grid);vtext(out,VX-24,y-5,db[i],axis);
        }
        for(unsigned i=0;i<sizeof ticks/sizeof *ticks;++i){
            int x=freq_pos(ticks[i],high,VW);
            if(x<0)continue;
            vrect(out,VX+x,VY,1,VH,grid);
            if(i==0||i==2||i==3||i==4||i==6||i==8)vtext(out,VX+x-(int)strlen(names[i])*3,VY+VH+5,names[i],axis);
        }
        vtext(out,165,300,"Hz",axis);
        if(active&&v->have_frame)for(unsigned b=0;b<SPEC_BANDS;++b){
            int h=(int)lroundf((v->bars[b]-VIS_FLOOR)*(VH-1)/-VIS_FLOOR);
            int p=(int)lroundf((v->peaks[b]-VIS_FLOOR)*(VH-1)/-VIS_FLOOR);
            for(int j=0;j<h;++j){
                unsigned mix=(unsigned)j*255/(VH-1);
                vrect(out,VX+b*5+1,VY+VH-1-j,3,1,vis_rgb(vis_mix(43,255,mix),vis_mix(190,189,mix),vis_mix(172,85,mix)));
            }
            if(p>0)vrect(out,VX+b*5+1,VY+VH-1-p,3,1,amber);
        }
    }else if(mode==SPECTROGRAM_MODE){
        for(int y=0;y<VH;++y){
            unsigned band=(VH-1-y)*HIST_BANDS/VH;
            uint32_t *row=out+(VY+y)*VS_W+VX;
            for(unsigned x=VW-v->filled;x<VW;++x){
                unsigned col=(v->head+VW-v->filled+x-(VW-v->filled))%VW;
                row[x]=v->heat_color[v->heat[band][col]];
            }
        }
        vtext(out,VX,65,"Hz",axis);
        for(unsigned i=0;i<sizeof ticks/sizeof *ticks;++i){
            int y=freq_pos(ticks[i],high,VH);if(y<0)continue;
            if(i==0||i==2||i==3||i==4||i==6||i==8){
                vrect(out,VX-4,VY+VH-1-y,4,1,axis);vtext(out,VX-25,VY+VH-1-y-5,names[i],axis);
            }
        }
        for(unsigned i=0;i<120;++i)vrect(out,120+i,293,1,8,v->heat_color[i*255/119]);
        vtext(out,91,292,"-80",axis);vtext(out,245,292,"0",axis);
    }else if(mode==OSCILLOSCOPE_MODE){
        for(int i=0;i<=4;++i){
            vrect(out,VX+i*(VW-1)/4,VY,1,VH,grid);
            vrect(out,VX,VY+i*(VH-1)/4,VW,1,grid);
        }
        vtext(out,VX-23,VY-5,"+1",axis);vtext(out,VX-15,VY+VH/2-5,"0",axis);vtext(out,VX-23,VY+VH-10,"-1",axis);
        vtext(out,76,292,"L",mint);vtext(out,92,292,"R",amber);vtext(out,154,292,"20ms",axis);
        if(active&&s->count>1&&s->rate){
            unsigned n=s->rate/50;if(n<2)n=2;if(n>s->count)n=s->count;
            unsigned start=s->count-n;
            /* Trigger on a rising zero crossing to steady periodic signals. */
            unsigned search=start>s->rate/200?start-s->rate/200:0;
            for(unsigned i=start;i>search;--i)if(s->left[i]>=0&&s->left[i-1]<0){start=i;break;}
            for(unsigned c=0;c<2;++c){
                const int16_t *pcm=c?s->right:s->left;
                int last=VY+VH/2-(int)pcm[start]*(VH/2-2)/32768;
                for(int x=1;x<VW;++x){
                    unsigned a=start+(unsigned)(x-1)*(n-1)/(VW-1),i=start+(unsigned)x*(n-1)/(VW-1);
                    int lo=pcm[a],hi=lo;
                    for(unsigned j=a;j<=i;++j){if(pcm[j]<lo)lo=pcm[j];if(pcm[j]>hi)hi=pcm[j];}
                    int y=VY+VH/2-(int)pcm[i]*(VH/2-2)/32768;
                    int top=VY+VH/2-hi*(VH/2-2)/32768,bottom=VY+VH/2-lo*(VH/2-2)/32768;
                    vline(out,VX+x,top,VX+x,bottom,c?amber:mint);
                    vline(out,VX+x-1,last,VX+x,y,c?amber:mint);last=y;
                }
            }
        }
    }
}
#endif
