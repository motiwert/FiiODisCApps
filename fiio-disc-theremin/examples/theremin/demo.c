#include <stdio.h>
#include "synth.h"
// Render a short phrase in each voice using the same gesture mapping as the pad.
int main(void){
    waves();
    int notes[]={110,180,210,250,230,180,130,110};
    Voice v={0};
    for(int sound=0;sound<3;sound++){
        for(int b=0;b<1500;b++){
            int i=b/180;
            double s=(b%180)/180.;
            if(i>7)i=7;
            double glide=fmin(1.,s*4);
            glide=.5-.5*cos(glide*M_PI);
            int x=lround(notes[i]+(i?(notes[i-1]-notes[i])*(1-glide):0)+2.2*sin(b*.094)*s);
            int y=120+18*cos(b/66.)+95*exp(-b/44.)+(b>1300?(b-1300)*.75:0);
            int32_t data[BLOCK*2];
            render(&v,control(x,y,0,sound,b<1430),data);
            for(int k=0;k<BLOCK;k++){
                int16_t sample=data[k*2]>>16;
                fwrite(&sample,sizeof sample,1,stdout);
            }
        }
    }
}
