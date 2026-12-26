#include "export_hq.h"
#include "trainer_limits.h"
#include <string.h>
#include <stdio.h>
#include <limits.h>
int hq_export_path(const char *source,int pitch,int tempo,char *dest,size_t capacity){
    if(!source||!dest||!capacity||pitch<TRAINER_PITCH_MIN||pitch>TRAINER_PITCH_MAX||tempo<TRAINER_SPEED_MIN||tempo>TRAINER_SPEED_MAX)return HQ_INVALID;
    const char *base=strrchr(source,'/');
    base=base?base+1:source;
    if(!*base)return HQ_INVALID;
    const char *dot=strrchr(base,'.');
    size_t length=dot&&dot!=base?(size_t)(dot-source):strlen(source);
    if(length>INT_MAX)return HQ_INVALID;
    int n=snprintf(dest,capacity,"%.*s%+dx%d%%.mp3",(int)length,source,pitch,tempo);
    return n<0||(size_t)n>=capacity?HQ_INVALID:HQ_OK;
}
