#include "export_hq.h"
#include <string.h>
#include <stdio.h>
#include <limits.h>
int hq_export_path(const char *source,int pitch,int tempo,char *dest,size_t capacity){
    if(!source||!dest||!capacity||pitch<-6||pitch>6||tempo<50||tempo>150)return HQ_INVALID;
    const char *base=strrchr(source,'/');
    base=base?base+1:source;
    if(!*base)return HQ_INVALID;
    const char *dot=strrchr(base,'.');
    size_t length=dot&&dot!=base?(size_t)(dot-source):strlen(source);
    if(length>INT_MAX)return HQ_INVALID;
    int n=snprintf(dest,capacity,"%.*s%+dx%d%%.mp3",(int)length,source,pitch,tempo);
    return n<0||(size_t)n>=capacity?HQ_INVALID:HQ_OK;
}
