#include "export_hq.h"
#include "trainer_limits.h"
#include <string.h>
#include <stdio.h>
#include <limits.h>
int hq_export_path(const char *source,int pitch,int tempo,char *dest,size_t capacity){
    if(!source||!dest||!capacity||pitch<TRAINER_TOTAL_MIN||pitch>TRAINER_TOTAL_MAX||tempo<TRAINER_SPEED_MIN||tempo>TRAINER_SPEED_MAX)return HQ_INVALID;
    const char *base=strrchr(source,'/');
    base=base?base+1:source;
    if(!*base)return HQ_INVALID;
    const char *dot=strrchr(base,'.');
    size_t length=dot&&dot!=base?(size_t)(dot-source):strlen(source);
    if(length>INT_MAX)return HQ_INVALID;
    char shift[24];
    if(pitch%100){
        int magnitude=pitch<0?-pitch:pitch;
        snprintf(shift,sizeof shift,"%c%d.%02d",pitch<0?'-':'+',magnitude/100,magnitude%100);
    }else snprintf(shift,sizeof shift,"%+d",pitch/100);
    int n=snprintf(dest,capacity,"%.*s%sx%d%%.mp3",(int)length,source,shift,tempo);
    return n<0||(size_t)n>=capacity?HQ_INVALID:HQ_OK;
}
