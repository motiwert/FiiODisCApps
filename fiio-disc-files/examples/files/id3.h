// Lossless editing of ordinary ID3v2.3 and v2.4 text frames. Keep offsets
// into the original file so large cover images never need to fit in RAM.
enum {TAG_TITLE,TAG_ARTIST,TAG_ALBUM,TAG_TRACK,TAG_ALBUM_ARTIST,TAG_DISC,TAG_YEAR,TAG_GENRE,TAG_COUNT};
static const char *tag_names[]={"Title","Artist","Album","Track","Album artist","Disc","Year","Genre"};
static const char *tag_ids[]={"TIT2","TPE1","TALB","TRCK","TPE2","TPOS","TYER","TCON"};
#define TAG_LIMIT (16*1024*1024)
typedef struct {
    char old[1024],value[1024];
    unsigned offset,span;
    bool locked;
} TagField;
typedef struct {
    struct stat stamp;
    int version;
    unsigned audio,end;
    TagField fields[TAG_COUNT];
} Tags;
static bool mp3_file(const char *path){
    const char *dot=strrchr(path,'.');
    return dot&&!strcasecmp(dot,".mp3");
}
static const char *tag_id(const Tags *t,int i){
    return i==TAG_YEAR&&t->version==4?"TDRC":tag_ids[i];
}
static bool tag_changed(const TagField *f){
    return !f->locked&&strcmp(f->value,f->old);
}
static bool tags_changed(const Tags *t){
    for(int i=0;i<TAG_COUNT;i++)if(tag_changed(&t->fields[i]))return true;
    return false;
}
static int read_at(int fd,off_t pos,unsigned char *p,size_t len){
    while(len){
        ssize_t n=pread(fd,p,len,pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return n<0?errno:EIO;
        len-=n;pos+=n;p+=n;
    }
    return 0;
}
// Tag headers and v2.4 frame sizes use seven bits per byte (synchsafe).
static unsigned id3_size(const unsigned char *p,int bits){
    unsigned n=0;
    for(int i=0;i<4;i++){
        if(bits==7&&p[i]>=128)return UINT_MAX;
        n=(n<<bits)|p[i];
    }
    return n;
}
static void put_size(unsigned char *p,unsigned n,int bits){
    for(int i=3;i>=0;i--){p[i]=n&((1u<<bits)-1);n>>=bits;}
}
static int utf8_char(const unsigned char **src,const unsigned char *end){
    const unsigned char *p=*src;
    unsigned a=*p++;
    int count=a<128?0:a<194?-1:a<224?1:a<240?2:a<245?3:-1;
    if(count<0||end-p<count)return -1;
    unsigned c=count?a&(63>>count):a;
    for(int i=0;i<count;i++){
        if((*p&192)!=128)return -1;
        c=(c<<6)|(*p++&63);
    }
    if((count==2&&c<2048)||(count==3&&c<65536)||c>0x10ffff||
       (c>=0xd800&&c<=0xdfff))return -1;
    *src=p;return (int)c;
}
static int unit16(const unsigned char *p,bool le){
    return le?p[0]+256*p[1]:p[1]+256*p[0];
}
// Reject invalid, multi-value or overlong fields instead of truncating them.
static bool decode_text(TagField *f,const unsigned char *p,size_t len){
    const unsigned char *end=p+len;
    int enc=*p++,count=0;
    bool le=false;
    if(enc>3)return false;
    if(enc==1){
        if(end-p<2)return false;
        le=p[0]==255&&p[1]==254;
        if(!le&&!(p[0]==254&&p[1]==255))return false;
        p+=2;
    }
    char *s=f->old;
    while(p<end){
        int c;
        if(enc==0)c=*p++;
        else if(enc==3)c=utf8_char(&p,end);
        else{
            if(end-p<2)return false;
            c=unit16(p,le);p+=2;
            if(c>=0xd800&&c<0xdc00){
                if(end-p<2)return false;
                int low=unit16(p,le);p+=2;
                if(low<0xdc00||low>0xdfff)return false;
                c=0x10000+((c-0xd800)<<10)+low-0xdc00;
            }else if(c>=0xdc00&&c<=0xdfff)return false;
        }
        if(!c){while(p<end)if(*p++)return false;break;}
        if(c<32||++count>255)return false;
        if(c<128)*s++=c;
        else{
            if(c<2048)*s++=192|(c>>6);
            else{
                if(c<65536)*s++=224|(c>>12);
                else{*s++=240|(c>>18);*s++=128|((c>>12)&63);}
                *s++=128|((c>>6)&63);
            }
            *s++=128|(c&63);
        }
    }
    *s=0;strcpy(f->value,f->old);
    return true;
}
static int read_frames(int fd,Tags *t){
    unsigned char h[10],raw[1024];
    int count=0,err;
    while(t->end<t->audio){
        unsigned left=t->audio-t->end;
        err=read_at(fd,t->end,h,left<10?left:10);
        if(err)return err;
        if(!h[0])break;
        if(left<10||++count>4096)return EILSEQ;
        for(int i=0;i<4;i++)
            if(!(h[i]>='A'&&h[i]<='Z')&&!(h[i]>='0'&&h[i]<='9'))return EILSEQ;
        unsigned n=id3_size(h+4,t->version==3?8:7);
        if(!n||n>left-10)return EILSEQ;
        for(int i=0;i<TAG_COUNT;i++)if(!memcmp(h,tag_id(t,i),4)){
            TagField *f=&t->fields[i];
            if(f->offset||h[8]||h[9]||n>sizeof raw)f->locked=true;
            else{
                err=read_at(fd,t->end+10,raw,n);
                if(err)return err;
                f->locked=!decode_text(f,raw,n);
            }
            f->offset=t->end;f->span=10+n;
        }
        t->end+=10+n;
    }
    // Don't discard unrecognized data after the last frame.
    for(unsigned pos=t->end;pos<t->audio;){
        unsigned n=t->audio-pos;
        if(n>sizeof block)n=sizeof block;
        err=read_at(fd,pos,(unsigned char*)block,n);
        if(err)return err;
        for(unsigned i=0;i<n;i++)if(block[i])return EILSEQ;
        pos+=n;
    }
    return 0;
}
static int read_tags(int fd,Tags *t){
    *t=(Tags){.version=3};
    if(fstat(fd,&t->stamp))return errno;
    if(!S_ISREG(t->stamp.st_mode)||t->stamp.st_size<10)return EILSEQ;
    unsigned char h[10];
    int err=read_at(fd,0,h,10);
    if(err)return err;
    if(!memcmp(h,"ID3",3)){
        // No ambiguous v2.2, unsynchronisation, extended headers or footers.
        if((h[3]!=3&&h[3]!=4)||h[4]||h[5])return ENOTSUP;
        t->version=h[3];
        unsigned n=id3_size(h+6,7);
        if(n>TAG_LIMIT||n+14>t->stamp.st_size)return EILSEQ;
        t->audio=10+n;t->end=10;
        err=read_frames(fd,t);
        if(err)return err;
        err=read_at(fd,t->audio,h,4);
        if(err)return err;
    }
    // Require a complete first MPEG Layer III frame before allowing replacement.
    if(h[0]!=255||(h[1]&0xe6)!=0xe2||(h[1]&24)==8||
       (h[2]&12)==12||(h[2]>>4)==15||!(h[2]>>4))return EILSEQ;
    static const int rates[]={44100,48000,32000};
    static const int mpeg1[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
    static const int mpeg2[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
    int version=(h[1]>>3)&3,bitrate=h[2]>>4;
    int rate=rates[(h[2]>>2)&3]/(version==3?1:version==2?2:4);
    int bytes=(version==3?144000*mpeg1[bitrate]:72000*mpeg2[bitrate])/rate+((h[2]>>1)&1);
    if(t->stamp.st_size-t->audio<bytes)return EILSEQ;
    return 0;
}
static int load_tags(const char *path,Tags *t){
    int err=check_path(path);
    if(err)return err;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno;
    err=read_tags(fd,t);
    close(fd);
    return err;
}
// ID3v2.3 uses UTF-16 with a byte order mark. v2.4 can store UTF-8.
static int encode_field(const Tags *t,int i,unsigned char *out){
    const unsigned char *s=(const unsigned char*)t->fields[i].value;
    if(!*s)return 0;
    const unsigned char *end=s+strlen((const char*)s);
    unsigned char *p=out+10;
    if(t->version==3){*p++=1;*p++=255;*p++=254;}
    else *p++=3;
    int count=0;
    while(s<end){
        const unsigned char *start=s;
        int c=utf8_char(&s,end);
        if(c<32||++count>255)return -1;
        if(t->version==4){while(start<s)*p++=*start++;continue;}
        if(c>65535){
            c-=65536;
            int high=0xd800+(c>>10);
            *p++=high;*p++=high>>8;
            c=0xdc00+(c&1023);
        }
        *p++=c;*p++=c>>8;
    }
    memcpy(out,tag_id(t,i),4);
    put_size(out+4,p-out-10,t->version==3?8:7);
    out[8]=out[9]=0;
    return p-out;
}
static int copy_region(int in,int out,off_t start,off_t end){
    if(lseek(in,start,SEEK_SET)<0)return errno;
    return transfer(in,out,end-start);
}
static int rewrite_tags(int in,int out,const Tags *t){
    unsigned char data[1040],header[10]={'I','D','3',t->version};
    unsigned size=t->end?t->end-10:0;
    int lengths[TAG_COUNT]={0};
    for(int i=0;i<TAG_COUNT;i++)if(tag_changed(&t->fields[i])){
        lengths[i]=encode_field(t,i,data);
        if(lengths[i]<0)return EILSEQ;
        size=size-t->fields[i].span+lengths[i];
    }
    if(size>TAG_LIMIT)return EFBIG;
    // Reuse available padding so offsets into the audio stay stable when possible.
    unsigned total=size+10>t->audio?size+10:t->audio;
    put_size(header+6,total-10,7);
    int err=write_all(out,header,10);
    if(err)return err;
    unsigned start=t->end?10:0;
    while(start<t->end){
        unsigned next=t->end,skip=0;
        for(int i=0;i<TAG_COUNT;i++){
            const TagField *f=&t->fields[i];
            if(f->offset>=start&&f->offset<next&&tag_changed(f)){
                next=f->offset;skip=f->span;
            }
        }
        err=copy_region(in,out,start,next);
        if(err)return err;
        start=next+skip;
    }
    for(int i=0;i<TAG_COUNT;i++)if(lengths[i]){
        if(encode_field(t,i,data)!=lengths[i])return EILSEQ;
        err=write_all(out,data,lengths[i]);
        if(err)return err;
    }
    memset(block,0,sizeof block);
    for(unsigned remain=total-10-size;remain;){
        if(atomic_load(&cancel_copy))return ECANCELED;
        unsigned n=remain>sizeof block?sizeof block:remain;
        err=write_all(out,block,n);
        if(err)return err;
        remain-=n;
    }
    return copy_region(in,out,t->audio,t->stamp.st_size);
}
static int save_tags(const char *path,const Tags *t){
    if(!tags_changed(t))return 0;
    int err=check_path(path);
    if(err)return err;
    if(!strcmp(path,ROOT)||!mp3_file(path))return EINVAL;
    char parent[PATH_MAX],temp[PATH_MAX];
    strcpy(parent,path);*strrchr(parent,'/')=0;
    err=join(temp,parent,".disc-tags-XXXXXX");
    if(err)return err;
    int in=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(in<0)return errno;
    struct stat st;
    if(fstat(in,&st))err=errno;
    else if(!same_item(&st,&t->stamp)||!S_ISREG(st.st_mode))err=ESTALE;
    else if(st.st_nlink!=1||!(st.st_mode&0222))err=EACCES;
    if(err){close(in);return err;}
    int out=mkstemp(temp);
    if(out<0){err=errno;close(in);return err;}
    err=rewrite_tags(in,out,t);
    if(!err&&fchmod(out,st.st_mode&0777))err=errno;
    if(!err&&fsync(out))err=errno;
    if(close(out)&&!err)err=errno;
    close(in);
    if(!err)err=check_path(path);
    if(!err&&lstat(path,&st))err=errno;
    if(!err&&!same_item(&st,&t->stamp))err=ESTALE;
    if(!err&&atomic_load(&cancel_copy))err=ECANCELED;
    if(!err&&rename(temp,path))err=errno;
    if(err)unlink(temp);
    else{
        int dir=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
        if(dir>=0){fsync(dir);close(dir);}
    }
    return err;
}
