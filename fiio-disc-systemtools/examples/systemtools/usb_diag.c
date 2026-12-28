#include "usb_diag.h"
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <unistd.h>

#define MAX_KERNEL (512u*1024u)
#define KEEP_LINES 64
#define LINE_LEN 256
static bool contains(const char *text,const char *word){return strcasestr(text,word)!=NULL;}
static void clean(char *s){
    for(unsigned char *p=(unsigned char*)s;*p;p++)
        if(*p<32||*p>126)*p=' ';
}
static bool join(char *out,size_t cap,const char *root,const char *path){
    int n=snprintf(out,cap,"%s%s",root,path);return n>=0&&(size_t)n<cap;
}
static bool value(const char *path,char *out,size_t cap){
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)return false;
    ssize_t n=read(fd,out,cap-1);close(fd);
    if(n<=0)return false;
    out[n]=0;while(n>0&&(out[n-1]=='\n'||out[n-1]=='\r'))out[--n]=0;
    clean(out);return n>0;
}
static unsigned properties(Scan *s,const char *root,const char *const *patterns,size_t count){
    unsigned found=0;
    for(size_t k=0;k<count&&found<96;k++){
        char p[PATH_MAX];glob_t g={0};
        if(!join(p,sizeof p,root,patterns[k]))continue;
        if(!glob(p,0,NULL,&g)){
            for(size_t i=0;i<g.gl_pathc&&found<96;i++){
                char v[512];
                if(value(g.gl_pathv[i],v,sizeof v)){
                    report_add(s,"  %s: %s\n",g.gl_pathv[i]+strlen(root),v);++found;
                }
            }
        }
        globfree(&g);
    }
    if(!found)report_add(s,"  No readable attributes\n");
    else if(found==96)report_add(s,"  Attribute limit reached\n");
    return found;
}
static void regulators(Scan *s,const char *root){
    char pattern[PATH_MAX];glob_t g={0};unsigned found=0;
    if(!join(pattern,sizeof pattern,root,"/sys/class/regulator/regulator*"))return;
    if(!glob(pattern,0,NULL,&g))for(size_t i=0;i<g.gl_pathc&&found<16;i++){
        char p[PATH_MAX],name[128],v[128];
        if(!join(p,sizeof p,g.gl_pathv[i],"/name")||!value(p,name,sizeof name))continue;
        if(!contains(name,"usb")&&!contains(name,"vbus")&&!contains(name,"otg"))continue;
        ++found;report_add(s,"  %s (%s)\n",g.gl_pathv[i]+strlen(root),name);
        const char *attrs[]={"/state","/status","/microvolts","/num_users","/type"};
        for(unsigned j=0;j<sizeof attrs/sizeof *attrs;j++)
            if(join(p,sizeof p,g.gl_pathv[i],attrs[j])&&value(p,v,sizeof v))report_add(s,"    %s: %s\n",attrs[j]+1,v);
    }
    globfree(&g);
    if(!found)report_add(s,"  No readable USB/VBUS/OTG regulator names\n");
}
static bool related(const char *line){
    if(contains(line,"serialnumber")||contains(line,"serial number")||contains(line,"password")||contains(line,"link key"))return false;
    const char *words[]={"usb","dwc","otg","vbus","type-c","typec","extcon","gadget","xhci","ehci","ohci","charger"};
    for(unsigned i=0;i<sizeof words/sizeof *words;i++)if(contains(line,words[i]))return true;
    return false;
}
static void selected_lines(Scan *s,const char *path){
    FILE *f=fopen(path,"r");if(!f){report_add(s,"  unavailable (%s)\n",strerror(errno));return;}
    char line[512];unsigned found=0,read=0;
    while(read++<4096&&found<48&&fgets(line,sizeof line,f))if(related(line)){
        line[strcspn(line,"\r\n")]=0;clean(line);report_add(s,"  %s\n",line);++found;
    }
    fclose(f);if(!found)report_add(s,"  No matching lines\n");
}
static void log_tail(Scan *s,const char *raw,size_t size){
    char lines[KEEP_LINES][LINE_LEN];unsigned total=0;
    for(size_t i=0;i<size;){
        size_t end=i;while(end<size&&raw[end]!='\n')++end;
        size_t n=end-i;if(n>=LINE_LEN)n=LINE_LEN-1;
        char line[LINE_LEN];memcpy(line,raw+i,n);line[n]=0;
        if(related(line)){clean(line);snprintf(lines[total++%KEEP_LINES],LINE_LEN,"%s",line);}
        i=end<size?end+1:end;
    }
    if(!total){report_add(s,"  No matching USB-related lines\n");return;}
    unsigned begin=total>KEEP_LINES?total-KEEP_LINES:0;
    report_add(s,"  Showing newest %u of %u matching lines (bounded snapshot).\n",total-begin,total);
    for(unsigned i=begin;i<total;i++)report_add(s,"  %s\n",lines[i%KEEP_LINES]);
}
static void kernel_log(Scan *s,const char *root){
    char *raw=NULL;ssize_t n=-1;
    if(*root){
        /* Test fixture only; never read /proc/kmsg, which consumes messages. */
        char path[PATH_MAX];
        if(join(path,sizeof path,root,"/test-usb-kernel-log.txt")){
            int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
            if(fd>=0){raw=malloc(MAX_KERNEL);if(raw)n=read(fd,raw,MAX_KERNEL);close(fd);}
        }
    }else{
        int length=klogctl(10,NULL,0); /* SYSLOG_ACTION_SIZE_BUFFER */
        if(length>0){
            if((unsigned)length>MAX_KERNEL)length=MAX_KERNEL;
            raw=malloc((size_t)length);
            if(raw)n=klogctl(3,raw,length); /* READ_ALL, not READ_CLEAR */
        }
    }
    if(n>0)log_tail(s,raw,(size_t)n);
    else report_add(s,"  Kernel ring snapshot unavailable or empty (%s)\n",n<0?strerror(errno):"no data");
    free(raw);
}
static void driver_path(Scan *s,const char *root,const char *pattern){
    char full[PATH_MAX];glob_t g={0};unsigned found=0;
    if(join(full,sizeof full,root,pattern)&&!glob(full,0,NULL,&g))for(size_t i=0;i<g.gl_pathc&&found<8;i++){
        char link[PATH_MAX];ssize_t n=readlink(g.gl_pathv[i],link,sizeof link-1);
        if(n>0){link[n]=0;clean(link);report_add(s,"  %s -> %s\n",g.gl_pathv[i]+strlen(root),link);++found;}
    }
    globfree(&g);if(!found)report_add(s,"  %s unavailable\n",pattern);
}
void usb_diag_append(Scan *s,const char *root){
    char path[PATH_MAX];
    report_add(s,"\nAdvanced USB diagnostics (live, read-only snapshot)\n");
    report_add(s,"Controller and gadget state\n");
    const char *const controller[]={
        "/sys/class/usb_role/*/role","/sys/class/udc/*/state","/sys/class/udc/*/current_speed","/sys/class/udc/*/maximum_speed","/sys/class/udc/*/is_otg",
        "/sys/class/dual_role_usb/*/mode","/sys/class/dual_role_usb/*/power_role","/sys/class/dual_role_usb/*/data_role",
        "/sys/bus/platform/devices/*otg*/power/runtime_status","/sys/bus/platform/devices/*otg*/power/control",
        "/sys/bus/platform/devices/*otg*/mode","/sys/bus/platform/devices/*otg*/otg_state","/sys/bus/platform/devices/*otg*/vbus",
        "/sys/kernel/debug/usb/*/state","/sys/kernel/debug/usb/*/mode","/sys/kernel/debug/usb/*/otg_state",
        "/sys/bus/usb/devices/usb*/authorized","/sys/bus/usb/devices/usb*/power/runtime_status"
    };
    properties(s,root,controller,sizeof controller/sizeof *controller);
    driver_path(s,root,"/sys/class/udc/*/device/driver");driver_path(s,root,"/sys/bus/platform/devices/*otg*/driver");
    report_add(s,"USB-C / extcon connection evidence\n");
    const char *const typec[]={
        "/sys/class/typec/port*/data_role","/sys/class/typec/port*/power_role","/sys/class/typec/port*/port_type",
        "/sys/class/typec/port*/power_operation_mode","/sys/class/typec/port*/orientation","/sys/class/typec/port*-partner/accessory_mode",
        "/sys/class/extcon/*/name","/sys/class/extcon/*/state","/sys/class/extcon/*/cable.*/name","/sys/class/extcon/*/cable.*/state",
        "/sys/class/switch/*usb*/state"
    };
    properties(s,root,typec,sizeof typec/sizeof *typec);
    report_add(s,"Power-supply evidence (values as reported by kernel)\n");
    const char *const power[]={
        "/sys/class/power_supply/*/type","/sys/class/power_supply/*/online","/sys/class/power_supply/*/present",
        "/sys/class/power_supply/*/status","/sys/class/power_supply/*/usb_type","/sys/class/power_supply/*/voltage_now",
        "/sys/class/power_supply/*/current_now","/sys/class/power_supply/*/input_current_limit"
    };
    properties(s,root,power,sizeof power/sizeof *power);
    report_add(s,"USB/VBUS/OTG regulator evidence\n");regulators(s,root);
    report_add(s,"USB-related interrupt counters\n");
    if(join(path,sizeof path,root,"/proc/interrupts"))selected_lines(s,path);
    report_add(s,"USB-related loaded modules\n");
    if(join(path,sizeof path,root,"/proc/modules"))selected_lines(s,path);
    report_add(s,"Recent USB-related kernel messages (read without clearing)\n");kernel_log(s,root);
    report_add(s,"Absence of attributes is not proof of no VBUS or no connected cable. No GPIO, role or power setting was changed by this snapshot.\n");
}
