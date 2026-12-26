#ifndef TRAINER_SEEK_PROBE_H
#define TRAINER_SEEK_PROBE_H
/* The SDK declares seek(double position) and MediaInfo.duration but supplies
 * no units. Validate them once per app process against a short diagnostic WAV
 * in /tmp, not against the user's music. Never guess a unit on a real track.
 * A failed probe disables seek while leaving ordinary playback functional. */
typedef enum { SEEK_UNVERIFIED, SEEK_FRACTION, SEEK_SECONDS, SEEK_PERCENT,
               SEEK_MILLISECONDS, SEEK_DURATION_UNITS } SeekUnit;
typedef struct {SeekUnit unit;double duration_units;} SeekCalibration;

static double seek_argument(SeekCalibration c,unsigned ms,unsigned duration_ms){
    switch(c.unit){
        case SEEK_FRACTION:return duration_ms?(double)ms/duration_ms:0;
        case SEEK_SECONDS:return ms/1000.;
        case SEEK_PERCENT:return duration_ms?100.*ms/duration_ms:0;
        case SEEK_MILLISECONDS:return ms;
        case SEEK_DURATION_UNITS:return ms*c.duration_units/1000.;
        default:return 0;
    }
}
static unsigned seek_duration_ms(SeekCalibration c,int duration){
    if(c.duration_units<=0||duration<=0)return 0;
    double ms=duration*1000./c.duration_units;
    return ms>=INT_MAX?INT_MAX:(unsigned)(ms+.5);
}
static void seek_put16(unsigned char *p,unsigned n){p[0]=n;p[1]=n>>8;}
static void seek_put32(unsigned char *p,unsigned n){seek_put16(p,n);seek_put16(p+2,n>>16);}
static bool seek_probe_wav(FILE *f){
    enum { RATE=44100, SECONDS=4, BYTES=RATE*SECONDS*4 };
    unsigned char header[44]={0};
    memcpy(header,"RIFF",4);seek_put32(header+4,BYTES+36);memcpy(header+8,"WAVEfmt ",8);
    seek_put32(header+16,16);seek_put16(header+20,1);seek_put16(header+22,2);
    seek_put32(header+24,RATE);seek_put32(header+28,RATE*4);seek_put16(header+32,4);seek_put16(header+34,16);
    memcpy(header+36,"data",4);seek_put32(header+40,BYTES);
    if(fwrite(header,1,sizeof header,f)!=sizeof header)return false;
    unsigned char pcm[4096];
    for(unsigned pos=0;pos<RATE*SECONDS;){
        unsigned n=RATE*SECONDS-pos;if(n>sizeof pcm/4)n=sizeof pcm/4;
        for(unsigned j=0;j<n;j++){
            /* The target at exactly two seconds sits in a full-second
             * marker, allowing for decoder packet granularity. */
            unsigned half=(pos+j)/(RATE/2);
            int marker=half<2?1000:half<3?3000:half<5?7000:half<7?11000:15000;
            seek_put16(pcm+4*j,marker);seek_put16(pcm+4*j+2,marker);
        }
        if(fwrite(pcm,4,n,f)!=n)return false;
        pos+=n;
    }
    return true;
}
static bool seek_probe_marker(const decoder_api *decoder,int handle){
    int32_t pcm[BLOCK_FRAMES*2];
    /* The two-second target sits in the +7000 marker's one-second plateau. */
    for(int retry=0;retry<4&&!atomic_load(&stop_requested);retry++){
        int n=decoder->read(handle,(char *)pcm,sizeof pcm);
        if(n<=0){if(n<0)break;continue;}
        if(n%8||(unsigned)n>sizeof pcm)return false;
        long long sum=0;for(int i=0;i<n/4;i++)sum+=pcm[i]/65536;
        int average=sum/(n/4);
        if(average>6500&&average<7500)return true;
        return false;
    }
    return false;
}
static SeekCalibration seek_calibrate(const decoder_api *decoder){
    SeekCalibration result={0};
    if(!decoder->seek||!decoder->info)return result;
    char path[]="/tmp/disc-seek-XXXXXX.wav";
    int fd=mkstemps(path,4);
    if(fd<0)return result;
    FILE *f=fdopen(fd,"wb");
    if(!f){close(fd);unlink(path);return result;}
    bool ok=seek_probe_wav(f);
    if(fclose(f)!=0)ok=false;
    if(ok&&!atomic_load(&stop_requested)){
        struct MediaInfo *info=NULL;
        int status=decoder->info(path,&info);
        if(status>0&&info&&info->duration>0){
            static const unsigned units[]={1,10,100,1000,1000000};
            double measured=info->duration/4.;
            for(unsigned i=0;i<sizeof units/sizeof *units;i++)
                if(measured>=units[i]*.75&&measured<=units[i]*1.25){result.duration_units=units[i];break;}
        }
        free_media_info(info);
        /* Increasingly large arguments, checking actual decoded PCM instead
         * of trusting an undocumented integer return. Reopen on each try. */
        static const SeekUnit choices[]={SEEK_FRACTION,SEEK_SECONDS,SEEK_PERCENT,
                                         SEEK_MILLISECONDS,SEEK_DURATION_UNITS};
        if(result.duration_units>0)for(unsigned i=0;i<sizeof choices/sizeof *choices&&!atomic_load(&stop_requested);i++){
            SeekCalibration candidate={choices[i],result.duration_units};
            int handle=decoder->open(path,NULL,NULL,0);
            if(handle<0)break;
            int r=decoder->seek(handle,seek_argument(candidate,2000,4000));
            bool match=r>=0&&seek_probe_marker(decoder,handle);
            decoder->close(handle);
            if(match){result.unit=candidate.unit;break;}
        }
    }
    unlink(path);
    if(result.unit==SEEK_UNVERIFIED)fprintf(stderr,"Trainer: decoder seek units could not be verified\n");
    else fprintf(stderr,"Trainer: decoder seek unit %d; duration units/second %.1f\n",result.unit,result.duration_units);
    return result;
}
#endif
