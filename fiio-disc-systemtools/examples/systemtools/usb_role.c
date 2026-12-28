#include "usb_role.h"
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static bool read_value(const char *path,char *s,size_t n){
    FILE *f=fopen(path,"r");if(!f)return false;
    bool ok=fgets(s,n,f)!=NULL;fclose(f);
    if(ok)s[strcspn(s,"\r\n")]=0;
    return ok;
}
static bool valid(const char *s){return !strcmp(s,"host")||!strcmp(s,"device")||!strcmp(s,"none");}
static bool unattached(UsbRole *u,const char *root){
    char path[PATH_MAX],s[64];glob_t g={0};bool ok=false;
    strcpy(u->udc_state,"unavailable");
    int n=snprintf(path,sizeof path,"%s/sys/class/udc/*/state",root);
    if(n>=0&&(size_t)n<sizeof path&&!glob(path,0,NULL,&g)&&g.gl_pathc){
        ok=true;for(size_t i=0;i<g.gl_pathc;i++){
            if(!read_value(g.gl_pathv[i],s,sizeof s)){ok=false;strcpy(s,"unavailable");}
            if(!i)strcpy(u->udc_state,s);
            else if(strcmp(u->udc_state,s))strcpy(u->udc_state,"mixed");
            if(strcmp(s,"not attached"))ok=false;
        }
    }
    globfree(&g);return ok;
}
void usb_role_probe(UsbRole *u,const char *root){
    char path[PATH_MAX];glob_t g={0};
    u->writable=false;u->unattached=false;strcpy(u->role,"unknown");
    u->unattached=unattached(u,root);
    int n=snprintf(path,sizeof path,"%s/sys/class/usb_role/*/role",root);
    if(!u->changed){
        u->path[0]=0;
        if(n>=0&&(size_t)n<sizeof path&&!glob(path,0,NULL,&g)&&g.gl_pathc==1&&strlen(g.gl_pathv[0])<sizeof u->path)
            strcpy(u->path,g.gl_pathv[0]);
        globfree(&g);
    }
    if(u->path[0]&&read_value(u->path,u->role,sizeof u->role)&&valid(u->role)){
        u->writable=!access(u->path,W_OK);
    }else strcpy(u->role,"unknown");
}
static bool set(UsbRole *u,const char *value){
    int fd=open(u->path,O_WRONLY|O_CLOEXEC);if(fd<0){snprintf(u->message,sizeof u->message,"Role switch: %s",strerror(errno));return false;}
    char text[20];int n=snprintf(text,sizeof text,"%s\n",value);
    ssize_t r=write(fd,text,n);int err=errno;close(fd);
    if(r!=n){snprintf(u->message,sizeof u->message,"Role switch: %s",r<0?strerror(err):"partial write");return false;}
    /* Read back the kernel's actual role; a successful write alone is not evidence. */
    if(!read_value(u->path,u->role,sizeof u->role)||strcmp(u->role,value)){
        snprintf(u->message,sizeof u->message,"Role not confirmed: %.15s",u->role);return false;
    }
    return true;
}
bool usb_role_host(UsbRole *u,const char *root){
    usb_role_probe(u,root);
    if(!strcmp(u->role,"host")){strcpy(u->message,"Already in host mode");return true;}
    if(u->changed){strcpy(u->message,"Restore previous mode first");return false;}
    if(!u->writable||!valid(u->role)){strcpy(u->message,"No writable USB role switch");return false;}
    if(!u->unattached){strcpy(u->message,"Unplug USB: port not confirmed idle");return false;}
    strcpy(u->original,u->role);
    /* Track even an unconfirmed write so cleanup can restore original state. */
    u->changed=true;
    if(!set(u,"host")){
        char error[sizeof u->message];strcpy(error,u->message);
        if(usb_role_restore(u))strcpy(u->message,error);
        return false;
    }
    strcpy(u->message,"Host enabled; plug in USB microphone");return true;
}
bool usb_role_restore(UsbRole *u){
    if(!u->changed)return true;
    if(read_value(u->path,u->role,sizeof u->role)&&!strcmp(u->role,u->original)){
        u->changed=false;strcpy(u->message,"Previous USB mode restored");return true;
    }
    if(!set(u,u->original)){
        strcpy(u->message,"Restore failed; unplug USB and restart DISC");return false;
    }
    u->changed=false;strcpy(u->message,"Previous USB mode restored");return true;
}
