#ifndef DISC_BT_PREFS_H
#define DISC_BT_PREFS_H
#include <stdbool.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Shared TF-card preference, not pairing keys. An explicit "off" record
// prevents import of obsolete per-app preferences after a disconnect.
static inline bool bt_pref_address(const char *s){
    if(!s||strlen(s)!=17)return false;
    for(int i=0;i<17;i++)
        if(i%3==2?s[i]!=':':!isxdigit((unsigned char)s[i]))return false;
    return true;
}
static inline bool bt_pref_path(char *path,size_t capacity,const char *root,const char *suffix){
    int n=snprintf(path,capacity,"%s/apps/%s",root,suffix);
    return n>=0&&(size_t)n<capacity;
}
// 1 valid; 0 invalid/disabled; -1 file missing. Never follow a symlink.
static inline int bt_pref_read(const char *path,char address[18],int *level){
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?-1:0;
    struct stat st;char buf[32];
    ssize_t n=fstat(fd,&st)==0&&S_ISREG(st.st_mode)?read(fd,buf,sizeof buf):-1;
    close(fd);
    if(n>0&&buf[n-1]=='\n')n--;
    if((n!=19&&n!=20)||buf[17]!=' ')return 0;
    buf[17]=0;
    if(!bt_pref_address(buf)||!isdigit((unsigned char)buf[18]))return 0;
    if(n==20&&(buf[18]!='1'||buf[19]!='0'))return 0;
    for(int i=0;i<18;i++)address[i]=(char)toupper((unsigned char)buf[i]);
    *level=n==20?10:buf[18]-'0';
    return 1;
}
static inline bool bt_pref_save(const char *root,const char *address,int level){
    char path[PATH_MAX],tmp[PATH_MAX+16];
    if(!bt_pref_path(path,sizeof path,root,".last-bt"))return false;
    if(address&&(!bt_pref_address(address)||level<0||level>10))return false;
    snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    int fd=mkstemp(tmp);if(fd<0)return false;
    int n=address?dprintf(fd,"%s %d\n",address,level):dprintf(fd,"off\n");
    bool ok=n>0&&fsync(fd)==0;
    if(close(fd)||!ok||rename(tmp,path)){unlink(tmp);return false;}
    return true;
}
static inline bool bt_pref_load(const char *root,char address[18],int *level){
    char path[PATH_MAX];
    address[0]=0;
    if(!bt_pref_path(path,sizeof path,root,".last-bt"))return false;
    int result=bt_pref_read(path,address,level);
    if(result>=0)return result==1;
    // One-time migration: choose the newest valid saved playback device.
    const char *legacy[]={"trainer/.last-bt","plasma/.last-bt","toolbox/.last-bt","theremin/.last-bt"};
    struct stat best={0};bool found=false;int value=0;
    for(unsigned i=0;i<sizeof legacy/sizeof *legacy;i++){
        struct stat st;char candidate[18];int v;
        if(!bt_pref_path(path,sizeof path,root,legacy[i])||lstat(path,&st)||!S_ISREG(st.st_mode))continue;
        if(bt_pref_read(path,candidate,&v)!=1)continue;
        if(!found||st.st_mtim.tv_sec>best.st_mtim.tv_sec||
           (st.st_mtim.tv_sec==best.st_mtim.tv_sec&&st.st_mtim.tv_nsec>best.st_mtim.tv_nsec)){
            best=st;found=true;strcpy(address,candidate);value=v;
        }
    }
    if(found){*level=value;bt_pref_save(root,address,value);}
    return found;
}
#endif
