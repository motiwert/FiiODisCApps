#include "shift.h"
#include <stdio.h>
#include <time.h>
static Shifter s;
static void measure(double freq,int pitch,int speed){
    memset(&s,0,sizeof s);int n=0;
    double rms=0;
    clock_t start=clock();
    for(int block=0;block<200;block++){
        while(s.used<N){
            double t=(n++)/44100.;
            double x=freq>0?sin(2*M_PI*t*freq):
                .4*sin(2*M_PI*t*220)+.3*sin(2*M_PI*t*329.63)+.12*sin(2*M_PI*t*554.37)+.18*exp(-80*fmod(t,.25))*sin(t*40000);
            s.in[s.used][0]=s.in[s.used][1]=x*1e9;s.used++;
        }
        render(&s,pitch*100,speed);
        if(block>4)for(int i=0;i<H;i++){
            double x=s.out[i*2]/1e9;rms+=x*x;
        }
    }
    printf("%.0fHz %+d %d%% relative RMS %.2f dB, %.1f ms\n",freq,pitch,speed,
        10*log10(rms*2/(195*H)),(clock()-start)*1000./CLOCKS_PER_SEC);
}
int main(void){measure(21000,6,100);measure(440,2,75);measure(0,2,75);measure(0,0,75);}
