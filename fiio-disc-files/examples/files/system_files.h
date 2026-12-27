// All system paths are opened read-only, independently of the TF-card
// mutation path. Walk components with O_PATH + O_NOFOLLOW; a symbolic
// link is listed but never traversed implicitly or copied.
#include <sys/vfs.h>

static bool below(const char *path,const char *root)
{
    size_t n=strlen(root);
    if(n==1&&root[0]=='/')return path[0]=='/';
    return !strncmp(path,root,n)&&(path[n]=='/'||!path[n]);
}
static const char *relative_to(const char *path,const char *root)
{
    if(!below(path,root))return NULL;
    const char *p=path+strlen(root);
    if(*p=='/')p++;
    return p;
}
/* Return a pinned path descriptor, even for a final symlink. No . / ..
 * components, no implicit symlink traversal, no device node is opened. */
static int pinned_path(const char *root,const char *path)
{
    const char *p=relative_to(path,root);
    if(!p){errno=EINVAL;return -1;}
    int fd=open(root,O_PATH|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return -1;
    while(*p){
        size_t n=strcspn(p,"/");
        if(!n||n>NAME_MAX||(n==1&&p[0]=='.')||(n==2&&!memcmp(p,"..",2))||
           (p[n]=='/'&&!p[n+1])){close(fd);errno=EINVAL;return -1;}
        char name[NAME_MAX+1];memcpy(name,p,n);name[n]=0;
        int flags=O_PATH|O_CLOEXEC|O_NOFOLLOW;
        if(p[n])flags|=O_DIRECTORY;
        int next=openat(fd,name,flags);
        int saved=errno;close(fd);
        if(next<0){errno=saved;return -1;}
        fd=next;p+=n;if(*p)p++;
    }
    return fd;
}
static bool virtual_filesystem(int fd)
{
    struct statfs v;
    if(fstatfs(fd,&v))return true;
    // proc, sysfs, devpts, debugfs, tracefs, configfs, securityfs,
    // cgroup v1/v2, BPF, efivarfs, binfmt_misc, mqueue, fusectl.
    switch((unsigned long)v.f_type){
    case 0x9fa0:case 0x62656572:case 0x1cd1:case 0x64626720:
    case 0x74726163:case 0x62656570:case 0x73636673:case 0x27e0eb:
    case 0x63677270:case 0xcafe4a11:case 0xde5e81e4:case 0x42494e4d:
    case 0x19800202:case 0x65735543:return true;
    default:return false;
    }
}
static bool kernel_path(const char *path)
{
    const char *rel=relative_to(path,SYSTEM_ROOT);
    return !rel||below(rel,"proc")||below(rel,"sys")||below(rel,"dev");
}
/* Reopen the verified object by descriptor, not by its original
 * mutable pathname. Only regular files or directories reach this call. */
static int reopen_pinned(int fd,int flags)
{
    char p[64];snprintf(p,sizeof p,"/proc/self/fd/%d",fd);
    return open(p,flags|O_CLOEXEC|O_NONBLOCK);
}
static int system_read_fd(const char *path)
{
    if(kernel_path(path)){errno=EPERM;return -1;}
    int pinned=pinned_path(SYSTEM_ROOT,path);if(pinned<0)return -1;
    struct stat st;
    if(fstat(pinned,&st)){int err=errno;close(pinned);errno=err;return -1;}
    if(!S_ISREG(st.st_mode)||virtual_filesystem(pinned)){close(pinned);errno=EPERM;return -1;}
    int fd=reopen_pinned(pinned,O_RDONLY);
    int err=errno;close(pinned);errno=err;return fd;
}
static bool scan_system_path(Listing *dest,const char *path)
{
    int pinned=pinned_path(SYSTEM_ROOT,path);if(pinned<0)return false;
    struct stat st;int fd=-1;
    if(!fstat(pinned,&st)&&S_ISDIR(st.st_mode))fd=reopen_pinned(pinned,O_RDONLY|O_DIRECTORY);
    close(pinned);if(fd<0)return false;
    DIR *dir=fdopendir(fd);
    if(!dir){close(fd);return false;}
    return scan_directory(dest,path,dir,true);
}
static int system_realpath(const char *path,char *resolved)
{
    if(!below(path,SYSTEM_ROOT))return EINVAL;
    if(!realpath(path,resolved))return errno;
    if(!below(resolved,SYSTEM_ROOT))return EPERM;
    int fd=pinned_path(SYSTEM_ROOT,resolved);if(fd<0)return errno;
    close(fd);return 0;
}
static int link_description(const char *path,char *out,size_t cap)
{
    int fd=pinned_path(SYSTEM_ROOT,path);if(fd<0)return errno;
    ssize_t n=readlinkat(fd,"",out,cap-1);
    int err=errno;close(fd);if(n<0)return err;
    out[n]=0;return 0;
}
static bool system_copyable(const char *path)
{
    if(kernel_path(path)||!strcmp(path,SYSTEM_ROOT)||below(path,ROOT))return false;
    int fd=pinned_path(SYSTEM_ROOT,path);if(fd<0)return false;
    struct stat st;bool ok=!fstat(fd,&st)&&(S_ISDIR(st.st_mode)||S_ISREG(st.st_mode))&&!virtual_filesystem(fd);
    close(fd);return ok;
}

static unsigned system_skipped;
// Linux 4.4 exposes mnt_id in fdinfo. Distinguish bind mounts on the
// same device as well as ordinary mounts; fall back to st_dev if absent.
static unsigned fd_mount_id(int fd)
{
    char path[64],line[128];snprintf(path,sizeof path,"/proc/self/fdinfo/%d",fd);
    FILE *f=fopen(path,"r");if(!f)return 0;
    unsigned id=0;
    while(fgets(line,sizeof line,f))if(sscanf(line,"mnt_id: %u",&id)==1)break;
    fclose(f);return id;
}

typedef struct {dev_t dev;ino_t ino;} Identity;
static bool is_identity(const struct stat *st,Identity id){return st->st_dev==id.dev&&st->st_ino==id.ino;}

/* System -> TF tree copy. The destination is a pinned card directory;
 * all creates use openat/mkdirat and O_EXCL. Links, nonregular nodes,
 * virtual filesystems and nested mounts are skipped rather than followed.
 * The TF root itself is never recursively copied back onto its own card. */
static int copy_system_tree(int src,int dest,const char *name,dev_t volume,
                            Identity card,bool card_distinct,unsigned source_mount,unsigned card_mount,
                            Identity *ancestors,unsigned depth)
{
    if(atomic_load(&cancel_copy))return ECANCELED;
    if(depth>48)return ELOOP;
    struct stat st;
    if(fstat(src,&st))return errno;
    unsigned mount=source_mount?fd_mount_id(src):0;
    if(st.st_dev!=volume||(source_mount&&mount&&mount!=source_mount)||
       virtual_filesystem(src)||is_identity(&st,card)||
       (card_distinct&&st.st_dev==card.dev)||(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode))){
        if(!depth)return EPERM;
        ++system_skipped;return 0;
    }
    if(S_ISREG(st.st_mode)){
        int in=reopen_pinned(src,O_RDONLY);if(in<0)return errno;
        int out=openat(dest,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0644);
        if(out<0){int err=errno;close(in);return err;}
        int err=transfer(in,out,st.st_size);
        struct stat after;
        if(!err&&fstat(in,&after))err=errno;
        if(!err&&!same_item(&st,&after))err=EIO;
        if(!err&&fsync(out))err=errno;
        if(close(out)&&!err)err=errno;
        close(in);
        if(!err&&atomic_load(&cancel_copy))err=ECANCELED;
        if(err)unlinkat(dest,name,0);
        return err;
    }
    for(unsigned i=0;i<depth;i++)if(is_identity(&st,ancestors[i])){
        ++system_skipped;return 0;
    }
    ancestors[depth]=(Identity){st.st_dev,st.st_ino};
    int input=reopen_pinned(src,O_RDONLY|O_DIRECTORY);if(input<0)return errno;
    DIR *dir=fdopendir(input);if(!dir){int err=errno;close(input);return err;}
    if(mkdirat(dest,name,0755)){int err=errno;closedir(dir);return err;}
    int output=openat(dest,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(output<0){int err=errno;closedir(dir);return err;}
    struct stat outstat;unsigned outmount=card_mount?fd_mount_id(output):0;
    if(fstat(output,&outstat)||outstat.st_dev!=card.dev||
       (card_mount&&outmount&&card_mount!=outmount)){close(output);closedir(dir);return EPERM;}
    int err=0;
    while(!err){
        if(atomic_load(&cancel_copy)){err=ECANCELED;break;}
        errno=0;struct dirent *e=readdir(dir);
        if(!e){err=errno;break;}
        if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
        // FAT filenames have restrictions. Don't invent a replacement.
        char check[PATH_MAX];
        if(join(check,"",e->d_name)){++system_skipped;continue;}
        int child=openat(input,e->d_name,O_PATH|O_NOFOLLOW|O_CLOEXEC);
        if(child<0){err=errno;break;}
        err=copy_system_tree(child,output,e->d_name,volume,card,card_distinct,source_mount,card_mount,ancestors,depth+1);
        close(child);
    }
    close(output);closedir(dir);return err;
}
static bool tf_is_mounted(const struct stat *card)
{
#ifdef FILES_TEST_CARD
    // The host tests use an ordinary directory to simulate a mounted TF.
    (void)card;return true;
#else
    char parent[PATH_MAX];size_t n=strlen(ROOT);
    if(n>=sizeof parent)return false;
    strcpy(parent,ROOT);char *slash=strrchr(parent,'/');
    if(!slash)return false;
    if(slash==parent)slash[1]=0;else *slash=0;
    struct stat st;
    return !stat(parent,&st)&&st.st_dev!=card->st_dev;
#endif
}
static int copy_system_to_card(const char *src,const char *dir,const char *name,char *target)
{
    system_skipped=0;
    if(!system_copyable(src))return EPERM;
    int err=check_path(dir);
    if(!err)err=join(target,dir,name);
    if(err)return err;
    int cardfd=pinned_path(ROOT,ROOT);if(cardfd<0)return errno;
    int destfd=pinned_path(ROOT,dir);
    if(destfd<0){err=errno;close(cardfd);return err;}
    int srcfd=pinned_path(SYSTEM_ROOT,src);
    if(srcfd<0){err=errno;close(destfd);close(cardfd);return err;}
    struct stat card,ds,ss,root;
    int rootfd=pinned_path(SYSTEM_ROOT,SYSTEM_ROOT);
    if(rootfd<0||fstat(rootfd,&root)||fstat(cardfd,&card)||fstat(destfd,&ds)||fstat(srcfd,&ss)){
        err=errno;goto end;
    }
    if(!tf_is_mounted(&card)){err=ENODEV;goto end;}
    unsigned card_mount=fd_mount_id(cardfd),dest_mount=fd_mount_id(destfd);
    if(!S_ISDIR(ds.st_mode)||ds.st_dev!=card.st_dev||
       (card_mount&&dest_mount&&card_mount!=dest_mount)){err=EPERM;goto end;}
    struct stat exists;
    if(!fstatat(destfd,name,&exists,AT_SYMLINK_NOFOLLOW)){err=EEXIST;goto end;}
    if(errno!=ENOENT){err=errno;goto end;}
    /* Pin the destination, verify every directory along the selected
       path by the existing TF boundary checker, and create exclusively. */
    int output=reopen_pinned(destfd,O_RDONLY|O_DIRECTORY);
    if(output<0){err=errno;goto end;}
    Identity ancestors[49],cardid={card.st_dev,card.st_ino};
    err=copy_system_tree(srcfd,output,name,ss.st_dev,cardid,root.st_dev!=card.st_dev,fd_mount_id(srcfd),card_mount,ancestors,0);
    if(err&&S_ISDIR(ss.st_mode)&&!fstatat(output,name,&exists,AT_SYMLINK_NOFOLLOW))partial=true;
    close(output);
end:
    if(rootfd>=0)close(rootfd);
    close(srcfd);close(destfd);close(cardfd);return err;
}
