// Only one preview worker runs at a time. Limit its live allocations as well
// as the size of the card file and the declared image dimensions.
#include <stddef.h>
#define IMAGE_BYTES (8*1024*1024)
#define IMAGE_PIXELS (4*1024*1024)
#define DECODE_BYTES (32*1024*1024)
#define PREVIEW_W 252
#define PREVIEW_H 200
typedef union {max_align_t alignment;size_t size;} ImageBlock;
static size_t image_memory;
static bool image_limit;
static void *image_realloc(void *ptr,size_t size){
    ImageBlock *block=ptr?(ImageBlock*)ptr-1:NULL;
    size_t other=image_memory-(block?block->size:0);
    if(size>DECODE_BYTES-other){image_limit=true;return NULL;}
    block=realloc(block,sizeof *block+size);
    if(!block)return NULL;
    image_memory=other+size;
    block->size=size;
    return block+1;
}
static void image_free(void *ptr){
    if(!ptr)return;
    ImageBlock *block=(ImageBlock*)ptr-1;
    image_memory-=block->size;
    free(block);
}
#define STBI_MALLOC(n) image_realloc(NULL,n)
#define STBI_REALLOC(p,n) image_realloc(p,n)
#define STBI_FREE(p) image_free(p)
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

static bool image_file(const char *name){
    const char *ext=strrchr(name,'.');
    return ext&&(!strcasecmp(ext,".png")||!strcasecmp(ext,".jpg")||
        !strcasecmp(ext,".jpeg")||!strcasecmp(ext,".bmp")||!strcasecmp(ext,".gif"));
}

static lv_color_t thumbnail[PREVIEW_W*PREVIEW_H];
static lv_img_dsc_t preview;
static char dimensions[64];

// Fit the entire picture inside the round display. Average covered pixels
// with alpha weighting so transparent borders don't darken the image.
static void shrink_image(const unsigned char *rgba,int w,int h){
    int width=w,height=h;
    if(w>PREVIEW_W||h>PREVIEW_H){
        if(w*PREVIEW_H>h*PREVIEW_W){
            width=PREVIEW_W;height=(h*width+w/2)/w;
            if(height<1)height=1;
        }else{
            height=PREVIEW_H;width=(w*height+h/2)/h;
            if(width<1)width=1;
        }
    }
    for(int y=0;y<height;y++){
        int y0=y*h/height,y1=(y+1)*h/height;
        for(int x=0;x<width;x++){
            int x0=x*w/width,x1=(x+1)*w/width;
            unsigned r=0,g=0,b=0,a=0;
            for(int j=y0;j<y1;j++){
                const unsigned char *p=rgba+4*(j*w+x0);
                for(int i=x0;i<x1;i++,p+=4){
                    r+=p[0]*p[3];g+=p[1]*p[3];b+=p[2]*p[3];a+=p[3];
                }
            }
            lv_color_t color=a?lv_color_make(r/a,g/a,b/a):lv_color_make(0,0,0);
            color.ch.alpha=a/((x1-x0)*(y1-y0));
            thumbnail[y*width+x]=color;
        }
    }
    preview=(lv_img_dsc_t){
        .header={.cf=LV_IMG_CF_TRUE_COLOR_ALPHA,.w=width,.h=height},
        .data_size=width*height*sizeof *thumbnail,.data=(const uint8_t*)thumbnail
    };
}

static int decode_image(const unsigned char *data,int size){
    image_limit=false;
    stbi_info_res info=stbi_info2_from_memory(data,size);
    if(!info.type||info.x<=0||info.y<=0)return EILSEQ;
    if(info.x>STBI_MAX_DIMENSIONS||info.y>STBI_MAX_DIMENSIONS||
       info.x>IMAGE_PIXELS/info.y)return EFBIG;
    int w,h;
    unsigned char *rgba=stbi_load_from_memory(data,size,&w,&h,NULL,4);
    if(!rgba)return image_limit?EFBIG:EILSEQ;
    if(w!=info.x||h!=info.y){stbi_image_free(rgba);return EILSEQ;}
    shrink_image(rgba,w,h);
    stbi_image_free(rgba);
    snprintf(dimensions,sizeof dimensions,"%d x %d%s",w,h,
             info.type==STBI_type_gif?"   First frame":"");
    return 0;
}
static int load_preview_mode(const char *path,bool readonly){
    int err=readonly?0:check_path(path);
    if(err)return err;
    int fd=readonly?system_read_fd(path):open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno;
    struct stat st;
    unsigned char *data=NULL;
    if(fstat(fd,&st))err=errno;
    else if(!S_ISREG(st.st_mode)||st.st_size<=0)err=EILSEQ;
    else if(st.st_size>IMAGE_BYTES)err=EFBIG;
    else if(!(data=malloc(st.st_size)))err=ENOMEM;
    else{
        size_t pos=0;
        while(pos<(size_t)st.st_size){
            ssize_t n=read(fd,data+pos,st.st_size-pos);
            if(n<0&&errno==EINTR)continue;
            if(n<=0){err=n<0?errno:EIO;break;}
            pos+=n;
        }
    }
    close(fd);
    if(!err)err=decode_image(data,st.st_size);
    free(data);
    return err;
}

static int load_preview(const char *path){return load_preview_mode(path,false);}
