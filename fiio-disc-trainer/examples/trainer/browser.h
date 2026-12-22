#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

#define ROOT "/tmp/sdcard"
typedef struct { char *path; bool folder; } Entry;
typedef struct {
    Entry *entries;
    size_t count, first;
    char dir[PATH_MAX];
} Listing;

static void release(Listing *l){
    for(size_t i=0;i<l->count;i++) free(l->entries[i].path);
    free(l->entries);
    *l=(Listing){0};
}
static const char *leaf(const char *path){ return strrchr(path,'/')+1; }
static int compare_entry(const void *a,const void *b){
    const Entry *x=a,*y=b;
    if(x->folder!=y->folder) return x->folder?-1:1;
    return strcasecmp(x->path,y->path);
}
static bool common_audio(const char *name){
    static const char *ext[]={"mp3","wav","flac","aif","aiff","aifc","aac","m4a","mp4",
        "alac","ogg","oga","opus","wma","ape","wv","mp2","mpa","mpc","tak","tta",
        "ac3","dts","mka","caf","au","amr","dsf","dff","ofr","shn","m4b","webm"};
    const char *dot=strrchr(name,'.');
    if(dot) for(size_t i=0;i<sizeof ext/sizeof *ext;i++)
        if(!strcasecmp(dot+1,ext[i])) return true;
    return false;
}
// Commit only a complete directory so a failed read preserves navigation.
static bool scan(Listing *dest,const char *path,bool all){
    if(strlen(path)>=PATH_MAX) return false;
    DIR *d=opendir(path);
    if(!d) return false;
    Listing next={0};
    size_t capacity=0;
    strcpy(next.dir,path);
    for(;;){
        errno=0;
        struct dirent *e=readdir(d);
        if(!e){if(errno) goto fail; break;}
        if(!strcmp(e->d_name,".")||!strcmp(e->d_name,"..")) continue;
        struct stat st;
        if(fstatat(dirfd(d),e->d_name,&st,AT_SYMLINK_NOFOLLOW)){
            if(errno==ENOENT) continue; // Gone between readdir and stat.
            goto fail;
        }
        bool folder=S_ISDIR(st.st_mode);
        if(!folder && (!S_ISREG(st.st_mode)||(!all&&!common_audio(e->d_name)))) continue;
        if(next.count==capacity){
            capacity=capacity?capacity*2:32;
            Entry *p=realloc(next.entries,capacity*sizeof *p);
            if(!p) goto fail;
            next.entries=p;
        }
        char *full;
        if(strlen(path)+strlen(e->d_name)+2>PATH_MAX) continue;
        if(asprintf(&full,"%s/%s",path,e->d_name)<0) goto fail;
        next.entries[next.count++]=(Entry){full,folder};
        next.first+=folder;
    }
    closedir(d);
    if(next.count>1) qsort(next.entries,next.count,sizeof(Entry),compare_entry);
    release(dest);
    *dest=next;
    return true;
fail:
    closedir(d);
    release(&next);
    return false;
}
