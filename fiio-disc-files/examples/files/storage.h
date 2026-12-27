#include "browser.h"
#include <unistd.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <stdint.h>

static atomic_bool cancel_copy;
static atomic_uint copied_kib;
static char block[65536];

static int join(char *dst,const char *base,const char *name){
    size_t len=strlen(name);
    if(!len||name[len-1]==' '||name[len-1]=='.'||strpbrk(name,"/\\:*?\"<>|"))return EINVAL;
    for(const unsigned char *p=(const unsigned char*)name;*p;p++)if(*p<32)return EINVAL;
    if(len>255||strlen(base)+len+2>PATH_MAX)return ENAMETOOLONG;
    strcpy(dst,base);strcat(dst,"/");strcat(dst,name);
    return 0;
}
// Only paths selected from the listing, with no symlink components.
static int check_path(const char *path){
    size_t n=strlen(ROOT);
    if(strncmp(path,ROOT,n)||(path[n]&&path[n]!='/'))return EINVAL;
    char part[PATH_MAX];
    struct stat st;
    if(lstat(ROOT,&st)||!S_ISDIR(st.st_mode))return ENODEV;
    dev_t dev=st.st_dev;
    while(path[n]){
        const char *name=path+n+1;
        size_t k=strcspn(name,"/");
        if(!k||(k==1&&*name=='.')||(k==2&&!strncmp(name,"..",2)))return EINVAL;
        n+=k+1;
        if(n>=sizeof part)return ENAMETOOLONG;
        memcpy(part,path,n);part[n]=0;
        if(lstat(part,&st))return errno;
        if(st.st_dev!=dev||(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode)))return EPERM;
    }
    return 0;
}
static int delete_info(Entry e,struct stat *st){
    if(!strcmp(e.path,ROOT))return EINVAL;
    int err=check_path(e.path);
    if(err)return err;
    if(lstat(e.path,st))return errno;
    return (e.folder?S_ISDIR(st->st_mode):S_ISREG(st->st_mode))?0:ESTALE;
}
static bool same_item(const struct stat *a,const struct stat *b){
    return a->st_dev==b->st_dev&&a->st_ino==b->st_ino&&a->st_size==b->st_size&&
           a->st_ctim.tv_sec==b->st_ctim.tv_sec&&a->st_ctim.tv_nsec==b->st_ctim.tv_nsec&&
           a->st_mtim.tv_sec==b->st_mtim.tv_sec&&a->st_mtim.tv_nsec==b->st_mtim.tv_nsec;
}
static int delete_item(Entry e,const struct stat *confirmed){
    // Recheck the card, path and selection after the user has read the prompt.
    struct stat st;
    int err=delete_info(e,&st);
    if(err)return err;
    if(!same_item(&st,confirmed))return ESTALE;
    // Let the filesystem reject nonempty folders, including hidden contents.
    return (e.folder?rmdir(e.path):unlink(e.path))?errno:0;
}
static int move_new(const char *from,const char *to){
#ifdef SYS_renameat2
    if(!syscall(SYS_renameat2,AT_FDCWD,from,AT_FDCWD,to,1))return 0;
    if(errno!=ENOSYS&&errno!=EINVAL&&errno!=EOPNOTSUPP)return errno;
#endif
    // Older DISC kernels. The card must have only one writer.
    struct stat st;
    if(!lstat(to,&st))return EEXIST;
    if(errno!=ENOENT)return errno;
    return rename(from,to)?errno:0;
}
static int write_all(int fd,const void *data,size_t size){
    const unsigned char *p=data;
    while(size){
        ssize_t n=write(fd,p,size);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return n<0?errno:EIO;
        p+=n;size-=n;
    }
    return 0;
}
static int transfer(int in,int out,off_t remaining){
    while(remaining){
        if(atomic_load(&cancel_copy))return ECANCELED;
        size_t want=remaining<(off_t)sizeof block?(size_t)remaining:sizeof block;
        ssize_t n=read(in,block,want);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return n<0?errno:EIO;
        int err=write_all(out,block,n);
        if(err)return err;
        remaining-=n;
        atomic_fetch_add(&copied_kib,n/1024);
    }
    return 0;
}
static int duplicate(const char *from,const char *to,int depth,dev_t dev){
    if(atomic_load(&cancel_copy))return ECANCELED;
    if(depth>48)return ELOOP;
    struct stat st;
    if(lstat(from,&st))return errno;
    if(st.st_dev!=dev)return EXDEV;
    int err=0;
    if(S_ISDIR(st.st_mode)){
        DIR *dir=opendir(from);
        if(!dir)return errno;
        if(mkdir(to,0755))err=errno;
        while(!err){
            errno=0;
            struct dirent *e=readdir(dir);
            if(!e){err=errno;break;}
            if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
            char *a,*b;
            if(asprintf(&a,"%s/%s",from,e->d_name)<0){err=ENOMEM;break;}
            if(asprintf(&b,"%s/%s",to,e->d_name)<0)err=ENOMEM;
            else{
                err=duplicate(a,b,depth+1,dev);
                free(b);
            }
            free(a);
        }
        closedir(dir);
        return err;
    }
    if(!S_ISREG(st.st_mode))return EPERM;
    int in=open(from,O_RDONLY|O_NOFOLLOW);
    if(in<0)return errno;
    struct stat opened;
    if(fstat(in,&opened)){err=errno;close(in);return err;}
    if(opened.st_dev!=dev || opened.st_ino!=st.st_ino || !S_ISREG(opened.st_mode)){
        close(in);return EIO;
    }
    int out=open(to,O_CREAT|O_WRONLY|O_EXCL,0644);
    if(out<0){err=errno;close(in);return err;}
    err=transfer(in,out,opened.st_size);
    if(!err&&fstat(in,&st))err=errno;
    if(!err&&!same_item(&opened,&st))err=EIO;
    if(!err&&fsync(out))err=errno;
    if(close(out)&&!err)err=errno;
    close(in);
    if(!err && atomic_load(&cancel_copy))err=ECANCELED;
    if(err)unlink(to);
    return err;
}
enum operation {NEW_DIR,RENAME,COPY,MOVE,WRITE_TAGS,SYSTEM_COPY};
static bool partial;
#include "system_files.h"
static int apply(enum operation op,const char *src,const char *dir,const char *name,char *target){
    partial=false;
    if(op==SYSTEM_COPY)return copy_system_to_card(src,dir,name,target);
    int err=check_path(dir);
    if(!err)err=join(target,dir,name);
    if(err)return err;
    struct stat st;
    if(!lstat(target,&st))return EEXIST;
    if(errno!=ENOENT)return errno;
    if(op==NEW_DIR)return mkdir(target,0755)?errno:0;
    if(!strcmp(src,ROOT))return EINVAL;
    if((err=check_path(src)))return err;
    if(lstat(src,&st))return errno;
    if(S_ISDIR(st.st_mode)){
        // Compare directory identities, including FAT aliases and case variants.
        char parent[PATH_MAX];strcpy(parent,dir);
        for(;;){
            struct stat p;
            if(stat(parent,&p))return errno;
            if(p.st_ino==st.st_ino&&p.st_dev==st.st_dev)return EINVAL;
            if(!strcmp(parent,ROOT))break;
            *strrchr(parent,'/')=0;
        }
    }
    if(op!=COPY)return move_new(src,target);
    err=duplicate(src,target,0,st.st_dev);
    if(err&&S_ISDIR(st.st_mode)&&!lstat(target,&st))partial=true;
    return err;
}
