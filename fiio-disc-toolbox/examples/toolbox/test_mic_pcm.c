/* Fake BlueALSA CLI: diagnostic sine PCM, never plays or records sound. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
int main(void){
    for(int off=0;off<4000;off+=200){
        unsigned char bytes[400];
        for(int i=0;i<200;++i){
            int16_t v=(int16_t)(11000*sin(2*M_PI*440*(off+i)/8000.));
            bytes[2*i]=(unsigned char)v;bytes[2*i+1]=(uint16_t)v>>8;
        }
        if(fwrite(bytes,1,sizeof bytes,stdout)!=sizeof bytes||fflush(stdout))return 1;
        usleep(25000);
    }
    for(;;)pause();
}
