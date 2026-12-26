#include "export_hq.h"
#include "vendor/signalsmith-stretch.h"
#include "vendor/lame.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <climits>
#include <dlfcn.h>
#include <fcntl.h>
#include <memory>
#include <new>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
constexpr unsigned BLOCK=2048;
struct Temp {
    std::string name;
    FILE *file=nullptr;
    explicit Temp(const std::string& pattern):name(pattern){
        std::vector<char> path(name.begin(),name.end());path.push_back(0);
        int fd=mkstemp(path.data());
        if(fd<0){name.clear();return;}
        name=path.data();
        file=fdopen(fd,"w+b");
        if(!file){close(fd);unlink(name.c_str());name.clear();}
    }
    ~Temp(){if(file)fclose(file);if(!name.empty())unlink(name.c_str());}
    bool finish(){if(!file)return false;bool ok=fflush(file)==0&&fsync(fileno(file))==0;int err=fclose(file);file=nullptr;return ok&&err==0;}
    bool commit(const char *dest){
        if(!finish())return false;
        /* FAT does not support hard links; exclusively reserve the destination
         * before rename. Never overwrite an existing file. */
        int fd=open(dest,O_WRONLY|O_CREAT|O_EXCL,0666);
        if(fd<0)return false;
        close(fd);
        if(rename(name.c_str(),dest)!=0){int saved=errno;unlink(dest);errno=saved;return false;}
        name.clear();return true;
    }
};
struct Lame {
    void *so=nullptr;
    lame_t g=nullptr;
    decltype(&lame_init) init=nullptr;
    decltype(&lame_close) close=nullptr;
    decltype(&lame_set_in_samplerate) in_rate=nullptr;
    decltype(&lame_set_out_samplerate) out_rate=nullptr;
    decltype(&lame_set_num_channels) channels=nullptr;
    decltype(&lame_set_brate) bitrate=nullptr;
    decltype(&lame_set_quality) quality=nullptr;
    decltype(&lame_set_bWriteVbrTag) tag=nullptr;
    decltype(&lame_init_params) params=nullptr;
    decltype(&lame_encode_buffer_ieee_float) encode=nullptr;
    decltype(&lame_encode_flush) flush=nullptr;
    decltype(&lame_mp3_tags_fid) write_tags=nullptr;
    template<class T> bool sym(T &fn,const char *name){fn=reinterpret_cast<T>(dlsym(so,name));return fn!=nullptr;}
    bool open(int rate){
        so=dlopen("libmp3lame.so.0",RTLD_NOW|RTLD_LOCAL);
        if(!so)return false;
        if(!(sym(init,"lame_init")&&sym(close,"lame_close")&&sym(in_rate,"lame_set_in_samplerate")&&
            sym(out_rate,"lame_set_out_samplerate")&&sym(channels,"lame_set_num_channels")&&
            sym(bitrate,"lame_set_brate")&&sym(quality,"lame_set_quality")&&sym(tag,"lame_set_bWriteVbrTag")&&
            sym(params,"lame_init_params")&&sym(encode,"lame_encode_buffer_ieee_float")&&
            sym(flush,"lame_encode_flush")&&sym(write_tags,"lame_mp3_tags_fid")))return false;
        g=init();
        return g&&in_rate(g,rate)==0&&out_rate(g,rate)==0&&channels(g,2)==0&&
            bitrate(g,rate>=32000?320:rate>=16000?160:64)==0&&quality(g,2)==0&&tag(g,1)==0&&params(g)>=0;
    }
    ~Lame(){if(g&&close)close(g);if(so)dlclose(so);}
};
struct Render {
    signalsmith::stretch::SignalsmithStretch<float> shifter{0L};
    FILE *raw;
    int tempo,latency,skip;
    uint64_t real_frames=0,process_frames=0,output_frames=0,written=0;
    float peak=0;
    std::vector<float> initial[2],input[2],out[2],interleaved;
    bool started=false;
    Render(FILE *f,int rate,int pitch,int speed):raw(f),tempo(speed){
        shifter.presetDefault(2,rate);
        shifter.setTransposeSemitones(pitch/100.f);
        latency=shifter.inputLatency();skip=shifter.outputLatency();
        for(auto& b:initial)b.reserve(latency);
        for(auto& b:input)b.resize(BLOCK);
    }
    bool write_output(unsigned n){
        unsigned drop=std::min<unsigned>((unsigned)skip,n);skip-=drop;
        unsigned count=n-drop;
        if(!count)return true;
        interleaved.resize(count*2);
        for(unsigned i=0;i<count;++i)for(unsigned c=0;c<2;++c){
            float v=out[c][i+drop];if(!std::isfinite(v))return false;
            peak=std::max(peak,std::abs(v));interleaved[i*2+c]=v;
        }
        written+=count;
        return fwrite(interleaved.data(),sizeof(float)*2,count,raw)==count;
    }
    bool process(int n){
        process_frames+=(unsigned)n;
        uint64_t target=(process_frames*100+tempo/2)/tempo;
        unsigned m=(unsigned)(target-output_frames);
        output_frames=target;
        for(auto& b:out)b.resize(m);
        float *a[]={input[0].data(),input[1].data()},*b[]={out[0].data(),out[1].data()};
        shifter.process(a,n,b,(int)m);
        return write_output(m);
    }
    void start(){
        for(auto& b:initial)b.resize(latency,0);
        float *in[]={initial[0].data(),initial[1].data()};
        shifter.seek(in,latency,tempo/100.);
        started=true;
    }
    bool feed(const int32_t *samples,unsigned n){
        real_frames+=n;
        unsigned pos=0;
        if(!started){
            unsigned take=std::min<unsigned>(n,latency-initial[0].size());
            for(unsigned c=0;c<2;++c)for(unsigned i=0;i<take;++i)
                initial[c].push_back(samples[2*i+c]*(1.f/2147483648.f));
            pos=take;
            if(initial[0].size()==(unsigned)latency)start();
        }
        while(pos<n){
            unsigned take=std::min<unsigned>(n-pos,BLOCK);
            for(unsigned c=0;c<2;++c)for(unsigned i=0;i<take;++i)
                input[c][i]=samples[2*(pos+i)+c]*(1.f/2147483648.f);
            if(!process(take))return false;
            pos+=take;
        }
        return true;
    }
    bool finish(){
        if(!real_frames)return false;
        if(!started)start();
        uint64_t tail=std::min<uint64_t>(real_frames,latency);
        for(auto& b:input)std::fill(b.begin(),b.end(),0.f);
        while(tail){unsigned take=(unsigned)std::min<uint64_t>(tail,BLOCK);if(!process(take))return false;tail-=take;}
        int count=shifter.outputLatency();
        for(auto& b:out)b.resize(count);
        float *b[]={out[0].data(),out[1].data()};
        shifter.flush(b,count,tempo/100.f);
        return write_output(count)&&written==(real_frames*100+tempo/2)/tempo&&fflush(raw)==0&&fseeko(raw,0,SEEK_SET)==0;
    }
};
bool valid_rate(int rate){for(int r:{8000,11025,12000,16000,22050,24000,32000,44100,48000})if(r==rate)return true;return false;}
}
extern "C" int hq_render_mp3_cents(const char *source,int rate,int pitch,int tempo,hq_reader reader,hq_cancel cancel,hq_progress progress,void *context){
    if(!reader||!cancel||!progress)return HQ_INVALID;
    if(!valid_rate(rate))return HQ_RATE;
    char dest[4096];
    if(hq_export_path(source,pitch,tempo,dest,sizeof dest)!=HQ_OK)return HQ_INVALID;
    if(pitch==0&&tempo==100)return HQ_INVALID;
    if(access(dest,F_OK)==0)return HQ_EXISTS;
    if(cancel(context))return HQ_CANCELLED;
    try{
        Lame lame;if(!lame.open(rate))return HQ_ENCODER;
        std::string dir(source);
        auto slash=dir.rfind('/');dir=slash==std::string::npos?"./":dir.substr(0,slash+1);
        Temp raw(dir+".trainer-pcm-XXXXXX");
        if(!raw.file)return HQ_IO;
        Render render(raw.file,rate,pitch,tempo);
        int32_t pcm[BLOCK*2];
        while(true){
            if(cancel(context))return HQ_CANCELLED;
            int frames=reader(context,pcm,BLOCK);
            if(frames<0||frames>(int)BLOCK)return cancel(context)?HQ_CANCELLED:HQ_DECODE;
            if(frames==0)break;
            if(!render.feed(pcm,(unsigned)frames))return HQ_IO;
            progress(context,HQ_RENDER,(unsigned)(render.real_frames/rate));
        }
        if(cancel(context))return HQ_CANCELLED;
        if(!render.finish())return render.real_frames?HQ_IO:HQ_DECODE;
        if(cancel(context))return HQ_CANCELLED;
        Temp encoded(dir+".trainer-mp3-XXXXXX");
        if(!encoded.file)return HQ_IO;
        /* Only attenuate if the transformed signal would clip. Never boost quiet recordings. */
        float scale=render.peak>0.95f?0.95f/render.peak:1.f;
        float l[BLOCK],r[BLOCK],data[BLOCK*2];
        unsigned char mp3[BLOCK*5/4+7200];
        uint64_t processed=0;
        progress(context,HQ_ENCODE,0);
        while(processed<render.written){
            if(cancel(context))return HQ_CANCELLED;
            unsigned n=(unsigned)std::min<uint64_t>(BLOCK,render.written-processed);
            if(fread(data,sizeof(float)*2,n,raw.file)!=n)return HQ_IO;
            for(unsigned i=0;i<n;++i){l[i]=data[i*2]*scale;r[i]=data[i*2+1]*scale;}
            int bytes=lame.encode(lame.g,l,r,n,mp3,sizeof mp3);
            if(bytes<0)return HQ_ENCODER;
            if(fwrite(mp3,1,bytes,encoded.file)!=(size_t)bytes)return HQ_IO;
            processed+=n;
            progress(context,HQ_ENCODE,(unsigned)(processed*100/render.written));
        }
        int bytes=lame.flush(lame.g,mp3,sizeof mp3);
        if(bytes<0)return HQ_ENCODER;
        if(fwrite(mp3,1,bytes,encoded.file)!=(size_t)bytes)return HQ_IO;
        lame.write_tags(lame.g,encoded.file);
        if(ferror(encoded.file))return HQ_IO;
        if(cancel(context))return HQ_CANCELLED;
        if(!encoded.commit(dest))return errno==EEXIST?HQ_EXISTS:HQ_IO;
        return HQ_OK;
    }catch(const std::bad_alloc&){return HQ_MEMORY;}
    catch(...){return HQ_INVALID;}
}
