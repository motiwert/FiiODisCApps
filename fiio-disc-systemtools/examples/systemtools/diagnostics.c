#include "diagnostics.h"
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <sound/asound.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

void report_add(Scan *s,const char *fmt,...)
{
    if(s->used>=sizeof s->text-1)return;
    va_list ap;va_start(ap,fmt);
    size_t room=sizeof s->text-s->used;
    int n=vsnprintf(s->text+s->used,room,fmt,ap);va_end(ap);
    if(n>0)s->used+=(size_t)n<room?(size_t)n:room-1;
}
static bool path_join(char *out,size_t n,const char *root,const char *path)
{
    int k=snprintf(out,n,"%s%s",root,path);
    return k>=0&&(size_t)k<n;
}
static bool exists(const char *root,const char *path)
{
    char p[PATH_MAX];struct stat st;
    return path_join(p,sizeof p,root,path)&&!stat(p,&st);
}
static bool read_line(const char *path,char *value,size_t n)
{
    FILE *f=fopen(path,"r");if(!f)return false;
    bool ok=fgets(value,n,f)!=NULL;fclose(f);
    if(ok)value[strcspn(value,"\r\n")]=0;
    return ok;
}
static void read_section(Scan *s,const char *root,const char *path)
{
    char p[PATH_MAX],line[512];
    report_add(s,"\n%s\n",path);
    if(!path_join(p,sizeof p,root,path))return;
    FILE *f=fopen(p,"r");
    if(!f){report_add(s,"  unavailable (%s)\n",strerror(errno));return;}
    unsigned lines=0;
    while(lines++<128&&fgets(line,sizeof line,f))report_add(s,"  %s",line);
    fclose(f);report_add(s,"\n");
}
static void config_line(Scan *s,const char *line)
{
    const char *names[]={"CONFIG_SND_USB_AUDIO","CONFIG_USB","CONFIG_USB_DWC2",
        "CONFIG_USB_DWC2_HOST","CONFIG_USB_DWC2_DUAL_ROLE","CONFIG_USB_OTG","CONFIG_USB_GADGET","CONFIG_USB_XHCI_HCD","CONFIG_USB_EHCI_HCD","CONFIG_INPUT_EVDEV"};
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
        size_t n=strlen(names[i]);
        if((!strncmp(line,names[i],n)&&line[n]=='=')||
           (!strncmp(line,"# ",2)&&!strncmp(line+2,names[i],n)&&line[2+n]==' ')){
            report_add(s,"  %s",line);
            if(i==0){s->config_known=true;
                if(line[n]=='='&&(line[n+1]=='y'||line[n+1]=='m'))s->audio_config=true;}
            break;
        }
    }
}
static void kernel_config(Scan *s,const char *root,const char *release)
{
    char p[PATH_MAX],line[512],suffix[300];
    report_add(s,"\nKernel configuration (selected flags)\n");
    if(path_join(p,sizeof p,root,"/proc/config.gz")&&access(p,R_OK)==0){
        void *z=dlopen("libz.so.1",RTLD_NOW|RTLD_LOCAL);
        if(z){
            void *(*open_gz)(const char*,const char*)=dlsym(z,"gzopen");
            char *(*gets_gz)(void*,char*,int)=dlsym(z,"gzgets");
            int (*close_gz)(void*)=dlsym(z,"gzclose");
            void *f=open_gz&&gets_gz&&close_gz?open_gz(p,"rb"):NULL;
            if(f){while(gets_gz(f,line,sizeof line))config_line(s,line);close_gz(f);}
            dlclose(z);
        }
    }
    if(!s->config_known){
        snprintf(suffix,sizeof suffix,"/boot/config-%s",release);
        if(path_join(p,sizeof p,root,suffix)){
            FILE *f=fopen(p,"r");
            if(f){while(fgets(line,sizeof line,f))config_line(s,line);fclose(f);}
        }
    }
    if(!s->config_known)report_add(s,"  USB audio config unavailable; absence is not proof of no support.\n");
}
static void usb(Scan *s,const char *root)
{
    char path[PATH_MAX],p[PATH_MAX],v[128],product[128],pid[128];
    glob_t g={0};
    report_add(s,"\nUSB enumeration (no serial numbers)\n");
    if(path_join(path,sizeof path,root,"/sys/bus/usb/devices/*")&&!glob(path,0,NULL,&g)){
        for(size_t i=0;i<g.gl_pathc;i++){
            const char *d=g.gl_pathv[i],*base=strrchr(d,'/');base=base?base+1:d;
            if(path_join(p,sizeof p,d,"/idVendor")&&read_line(p,v,sizeof v)){
                strcpy(pid,"?");strcpy(product,"");
                if(path_join(p,sizeof p,d,"/idProduct"))read_line(p,pid,sizeof pid);
                if(path_join(p,sizeof p,d,"/product"))read_line(p,product,sizeof product);
                ++s->usb_devices;report_add(s,"  %s %s:%s %s\n",base,v,pid,product);
            }
            if(path_join(p,sizeof p,d,"/bInterfaceClass")&&read_line(p,v,sizeof v)&&!strcmp(v,"01")){
                ++s->usb_audio;
                strcpy(product,"?");if(path_join(p,sizeof p,d,"/bInterfaceSubClass"))read_line(p,product,sizeof product);
                report_add(s,"  Audio interface %s subclass %s\n",base,product);
            }
        }
    }
    globfree(&g);
    if(!s->usb_devices)report_add(s,"  No readable USB device descriptors.\n");
    s->usb_driver=exists(root,"/sys/bus/usb/drivers/snd-usb-audio")||exists(root,"/sys/module/snd_usb_audio");
    /* Firmware may ship the driver as an unloaded module. Presence is
       evidence only; do not load modules or change USB roles. */
    const char *module_patterns[]={"/lib/modules/*/kernel/sound/usb/snd-usb-audio.ko*","/module_driver/*usb*audio*.ko*","/usr/lib/modules/*/kernel/sound/usb/snd-usb-audio.ko*"};
    for(unsigned k=0;k<sizeof module_patterns/sizeof module_patterns[0];k++){
        memset(&g,0,sizeof g);
        if(path_join(path,sizeof path,root,module_patterns[k])&&!glob(path,0,NULL,&g)){
            for(size_t i=0;i<g.gl_pathc;i++)report_add(s,"  USB audio module file: %s\n",g.gl_pathv[i]+strlen(root));
            if(g.gl_pathc)s->usb_module_file=true;
        }
        globfree(&g);
    }
    report_add(s,"USB audio driver visible: %s\n",s->usb_driver?"yes":"not observed");
    const char *patterns[]={"/sys/class/usb_role/*/role","/sys/class/udc/*/state","/sys/class/dual_role_usb/*/mode"};
    for(unsigned k=0;k<3;k++){
        memset(&g,0,sizeof g);
        if(path_join(path,sizeof path,root,patterns[k])&&!glob(path,0,NULL,&g)){
            for(size_t i=0;i<g.gl_pathc;i++)
                if(read_line(g.gl_pathv[i],v,sizeof v))report_add(s,"  %s: %s\n",g.gl_pathv[i]+strlen(root),v);
        }
        globfree(&g);
    }
}
static void pcm(Scan *s,const char *root)
{
    char p[PATH_MAX],line[512];glob_t g={0};
    read_section(s,root,"/proc/asound/cards");
    read_section(s,root,"/proc/asound/pcm");
    report_add(s,"\nPCM device nodes\n");
    if(path_join(p,sizeof p,root,"/dev/snd/pcmC*D*")&&!glob(p,0,NULL,&g)){
        for(size_t i=0;i<g.gl_pathc;i++){
            unsigned c,d;char direction;int len=0;
            const char *base=strrchr(g.gl_pathv[i],'/')+1;
            if(sscanf(base,"pcmC%uD%u%c%n",&c,&d,&direction,&len)!=3||
                base[len]|| (direction!='p'&&direction!='c'))continue;
            report_add(s,"  %s (%s)\n",base,direction=='c'?"capture":"playback");
            if(direction=='p'){++s->playback;continue;}
            if(s->captures>=MAX_CAPTURE){report_add(s,"  Capture list limit reached\n");continue;}
            CaptureDevice *dev=&s->devices[s->captures++];
            dev->card=c;dev->device=d;
            char usb_id[128];snprintf(usb_id,sizeof usb_id,"/proc/asound/card%u/usbid",c);
            dev->usb=exists(root,usb_id);
            if(!dev->usb){
                char driver[128],link[PATH_MAX];snprintf(driver,sizeof driver,"/sys/class/sound/card%u/device/driver",c);
                if(path_join(p,sizeof p,root,driver)){
                    ssize_t n=readlink(p,link,sizeof link-1);if(n>0){link[n]=0;const char *base=strrchr(link,'/');dev->usb=base&&!strcmp(base+1,"snd-usb-audio");}
                }
            }
            if(dev->usb){++s->usb_captures;report_add(s,"    USB audio capture hw:%u,%u\n",c,d);
                char stream[128];snprintf(stream,sizeof stream,"/proc/asound/card%u/stream0",c);
                if(exists(root,stream))read_section(s,root,stream);
            }
            snprintf(dev->name,sizeof dev->name,"hw:%u,%u",c,d);
            char suffix[128];snprintf(suffix,sizeof suffix,"/proc/asound/card%u/pcm%uc/info",c,d);
            if(path_join(p,sizeof p,root,suffix)){
                FILE *f=fopen(p,"r");
                if(f){while(fgets(line,sizeof line,f)){
                    if(!strncmp(line,"name: ",6)){line[strcspn(line,"\r\n")]=0;
                        snprintf(dev->name,sizeof dev->name,"%.95s",line+6);break;}
                }fclose(f);}
            }
        }
    }
    globfree(&g);
    if(!s->captures)report_add(s,"  No capture nodes visible.\n");
}
static void mixers(Scan *s,const char *root)
{
    char p[PATH_MAX];glob_t g={0};report_add(s,"\nALSA mixer control names (read only)\n");
    if(path_join(p,sizeof p,root,"/dev/snd/controlC*")&&!glob(p,0,NULL,&g)){
        for(size_t i=0;i<g.gl_pathc;i++){
            report_add(s,"  %s\n",g.gl_pathv[i]+strlen(root));
            int fd=open(g.gl_pathv[i],O_RDONLY|O_CLOEXEC|O_NONBLOCK);
            if(fd<0){report_add(s,"    %s\n",strerror(errno));continue;}
            struct snd_ctl_elem_list list={0};
            if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_LIST,&list)<0){
                report_add(s,"    control list: %s\n",strerror(errno));close(fd);continue;
            }
            unsigned total=list.count>512?512:list.count;
            struct snd_ctl_elem_id ids[32];
            for(unsigned offset=0;offset<total;){
                list.offset=offset;list.space=total-offset>32?32:total-offset;list.used=0;list.pids=ids;
                if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_LIST,&list)<0||!list.used||list.used>list.space)break;
                for(unsigned j=0;j<list.used;j++){
                    report_add(s,"    %.*s\n",SNDRV_CTL_ELEM_ID_NAME_MAXLEN,ids[j].name);
                    ++s->mixers;
                }
                offset+=list.used;
            }
            close(fd);
        }
    }
    globfree(&g);
}
unsigned probe_touch(int fd,bool *mt)
{
    struct input_absinfo info;
    *mt=ioctl(fd,EVIOCGABS(ABS_MT_POSITION_X),&info)==0&&
        ioctl(fd,EVIOCGABS(ABS_MT_POSITION_Y),&info)==0;
    if(ioctl(fd,EVIOCGABS(ABS_MT_SLOT),&info)==0&&info.minimum==0&&info.maximum>=0&&info.maximum<TOUCH_MAX)
        return (unsigned)info.maximum+1;
    return 0;
}
void scan_system(Scan *s,const char *root,const char *touch_path)
{
    memset(s,0,sizeof *s);
    struct utsname u;memset(&u,0,sizeof u);uname(&u);
    report_add(s,"System Tools - DISC diagnostic report\nKernel: %s %s %s\n",u.sysname,u.release,u.machine);
    kernel_config(s,root,u.release);usb(s,root);pcm(s,root);mixers(s,root);
    report_add(s,"\nTouchscreen\n");
    if(touch_path&&*touch_path){
        int fd=open(touch_path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd>=0){
            bool mt;char name[128]={0};ioctl(fd,EVIOCGNAME(sizeof name-1),name);
            s->touch_slots=probe_touch(fd,&mt);close(fd);
            report_add(s,"  %s (%s)\n  MT coordinates: %s; advertised slots: %u (0 = no slot protocol)\n",touch_path,name,mt?"yes":"not reported",s->touch_slots);
        }else report_add(s,"  open: %s\n",strerror(errno));
    }else report_add(s,"  Unknown touchscreen device\n");
    report_add(s,"\nSummary: %u USB devices, %u USB audio interfaces, %u playback and %u capture nodes, %u mixer controls.\nUSB capture nodes: %u. A capture node does not prove a physical analog input.\n",s->usb_devices,s->usb_audio,s->playback,s->captures,s->mixers,s->usb_captures);
}
FILE *new_card_file(const char *card,const char *prefix,const char *extension,char *name,size_t n)
{
    /* mkdirat and O_NOFOLLOW avoid following a substituted output directory. */
    int base=open(card,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(base<0)return NULL;
    if(mkdirat(base,"System Tools",0777)<0&&errno!=EEXIST){close(base);return NULL;}
    int dir=openat(base,"System Tools",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    close(base);if(dir<0)return NULL;
    FILE *f=NULL;int saved=EEXIST;
    for(unsigned i=1;i<=9999;i++){
        int k=snprintf(name,n,"%s-%04u.%s",prefix,i,extension);
        if(k<0||(size_t)k>=n){saved=ENAMETOOLONG;break;}
        int fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0666);
        if(fd<0){saved=errno;if(errno==EEXIST)continue;break;}
        f=fdopen(fd,"wb");
        if(!f){saved=errno;close(fd);unlinkat(dir,name,0);}
        break;
    }
    close(dir);if(!f)errno=saved;return f;
}
int save_report(const Scan *s,const char *card,char *name,size_t size)
{
    FILE *f=new_card_file(card,"system-report","txt",name,size);
    if(!f)return errno;
    int err=fwrite(s->text,1,s->used,f)==s->used?0:EIO;
    if(fclose(f)&&!err)err=EIO;
    return err;
}
void touch_reset(TouchState *s,unsigned slots,bool mt)
{
    memset(s,0,sizeof *s);s->mt=mt;s->slots=slots>TOUCH_MAX?TOUCH_MAX:slots;s->slot_protocol=s->slots>0;
}
void touch_event(TouchState *s,const struct input_event *e)
{
    if(e->type==EV_SYN&&e->code==SYN_DROPPED){memset(s->active,0,sizeof s->active);s->single=false;s->contacts=s->frame_contacts=0;s->point=false;s->dropped=true;return;}
    if(s->dropped){if(e->type==EV_SYN&&e->code==SYN_REPORT)s->dropped=false;return;}
    if(e->type==EV_KEY&&e->code==BTN_TOUCH)s->single=e->value!=0;
    if(e->type==EV_ABS){
        if(e->code==ABS_MT_SLOT&&s->slot_protocol)s->slot=e->value>=0&&(unsigned)e->value<s->slots?(unsigned)e->value:TOUCH_MAX;
        else if(e->code==ABS_MT_TRACKING_ID&&s->slot_protocol){if(s->slot<s->slots)s->active[s->slot]=e->value>=0;}
        else if(!s->slot_protocol&&(e->code==ABS_MT_POSITION_X||e->code==ABS_MT_POSITION_Y))s->point=true;
        else if(!s->slot_protocol&&e->code==ABS_MT_TRACKING_ID&&e->value>=0)s->point=true;
    }
    if(e->type!=EV_SYN)return;
    if(e->code==SYN_MT_REPORT){if(s->point)++s->frame_contacts;s->point=false;}
    if(e->code==SYN_REPORT){
        unsigned n=0;
        if(s->slot_protocol){for(unsigned i=0;i<s->slots;i++)if(s->active[i])++n;}
        else {n=s->frame_contacts+(s->point?1:0);if(!n&&s->single)n=1;s->frame_contacts=0;s->point=false;}
        s->contacts=n;if(n>s->peak)s->peak=n;++s->frames;
    }
}
