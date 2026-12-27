#define main device_main
static char card[]="disc-files-XXXXXX";
#define ROOT card
#define FILES_TEST_CARD 1
static char linux_root[]="/tmp/disc-system-XXXXXX";
static char linux_data[4096];
#define SYSTEM_ROOT linux_root
#define SYSTEM_DATA linux_data
#include <unistd.h>
static ssize_t test_read(int fd,void *buf,size_t size);
#define read test_read
#include "main.c"
#undef read
#undef main
#include <assert.h>
// Simulate a short source or a canceled operation after a whole block.
static enum {NORMAL,SHORT_SOURCE,CANCEL_COPY,INTERRUPT_ONCE} fault;
static ssize_t test_read(int fd,void *buf,size_t size){
    if(fault==INTERRUPT_ONCE){fault=NORMAL;errno=EINTR;return -1;}
    if(fault==SHORT_SOURCE)return 0;
    ssize_t count=read(fd,buf,size);
    if(fault==CANCEL_COPY)atomic_store(&cancel_copy,true);
    return count;
}
static void write_text(const char *str){
    FILE *f=fopen(source,"wb");assert(f);
    assert(fputs(str,f)>=0 && !fclose(f));
}
static void reader_cases(void){
    char buf[32];bool more;
    assert(text_file("שיר.Lrc") && text_file("list.m3u8"));
    assert(!text_file("file.t") && !text_file("foo.m") && !text_file("track"));
    write_text("abcא");
    assert(!text_chunk(buf,4,0,&more)&&!more&&!strcmp(buf,"abcא"));
    write_text("abc😀שלום");
    assert(!text_chunk(buf,4,0,&more)&&more&&!strcmp(buf,"abc😀"));
    assert(!text_chunk(buf,4,4,&more)&&more&&!strcmp(buf,"ש"));
    assert(!text_chunk(buf,4,8,&more)&&more&&!strcmp(buf,"לו"));
    assert(!text_chunk(buf,4,12,&more)&&!more&&!strcmp(buf,"ם"));
    write_text("abc\r\nx");
    assert(!text_chunk(buf,4,0,&more)&&more&&!strcmp(buf,"abc"));
    assert(!text_chunk(buf,4,4,&more)&&!more&&!strcmp(buf,"\nx"));
    write_text("\xef\xbb\xbf" "a\tb\rc");
    assert(!text_chunk(buf,16,0,&more)&&!more&&!strcmp(buf,"a b\nc"));
    const char *bad[]={"\x80","\xc0\xaf","\xe0\x80\x80","\xed\xa0\x80",
                       "\xf4\x90\x80\x80","\xf0\x8f\x8f\x8f","abc\xd7"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        write_text(bad[i]);
        assert(text_chunk(buf,4,0,&more)==EILSEQ);
    }
}
static void flush(lv_disp_drv_t*d,const lv_area_t*r,lv_color_t*p){lv_disp_flush_ready(d);}
static void snap(char*name){
 lv_obj_invalidate(lv_scr_act());lv_refr_now(NULL);
 FILE*f=fopen(name,"wb");fprintf(f,"P6\n360 360\n255\n");
 for(int i=0;i<360*360;i++){
 int x=i%360-180,y=i/360-180;
 lv_color_t c=x*x+y*y<32400?pixels[i]:lv_color_hex(0x000000);
 fputc(c.ch.red,f);fputc(c.ch.green,f);fputc(c.ch.blue,f);}
 fclose(f);
}
static void tap(int id){
 lv_obj_t *parent=(id>=ROW&&id<KEY)?window:lv_scr_act();
 for(unsigned i=0;i<lv_obj_get_child_cnt(parent);i++){
    lv_obj_t *o=lv_obj_get_child(parent,i);
    if(!lv_obj_check_type(o,&lv_btn_class))continue;
    if((intptr_t)lv_obj_get_event_user_data(o,event)==id){
        lv_event_send(o,LV_EVENT_CLICKED,NULL);
        if(dirty)draw();
        return;
    }
 }
 fprintf(stderr,"Missing button %d on screen %d\n",id,screen);
 assert(0);
}
static int pressed,px=150,py;
static void touch_test(lv_indev_drv_t *driver,lv_indev_data_t *data){
 (void)driver;data->point=(lv_point_t){px,py};
 data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;check_exit_swipe(driver,data);
}
static void step(int down,int y){
 py=y;pressed=down;
 for(int i=0;i<10;i++){lv_tick_inc(10);lv_timer_handler();}
}
static void wait_for_image(void){
    assert(screen==LOADING&&running);
    while(running){poll_job();usleep(1000);}
    assert(!image_memory);
    draw();
}
static void preview_cases(void){
    assert(image_file("a.JpG")&&image_file("a.JPEG")&&image_file("א.PNG"));
    assert(!image_file("noext")&&!image_file("x.jpg.bak"));
    char dir[PATH_MAX],path[PATH_MAX];
    assert(!join(dir,ROOT,"Pictures")&&!rename("testdata",dir));
    reload(dir,NULL);draw();
    assert(list.count==4&&!strcmp(leaf(list.entries[3].path),"wide.PNG"));
    fault=INTERRUPT_ONCE;
    tap(ROW+3);wait_for_image();
    assert(fault==NORMAL&&screen==VIEWER&&preview.header.w==252&&preview.header.h==50);
    assert(thumbnail[125].ch.red==255&&thumbnail[125].ch.alpha==255&&!thumbnail[126].ch.alpha);
    snap("wide.ppm");
    assert(pixels[204*360+100].ch.red==255&&pixels[204*360+260].full==lv_color_hex(INK).full);
    tap(BACK);assert(screen==ACTIONS);tap(BACK);
    tap(MORE);tap(VIEW_IMAGE);wait_for_image();
    assert(screen==VIEWER&&preview.header.w==10&&preview.header.h==200&&thumbnail[0].ch.green>250);
    snap("tall.ppm");
    assert(pixels[204*360+180].ch.green>250);
    tap(BACK);tap(BACK);tap(ROW+1);wait_for_image();
    assert(screen==VIEWER&&preview.header.w==3&&preview.header.h==2&&thumbnail[0].ch.blue==255);
    tap(BACK);tap(BACK);tap(ROW+2);wait_for_image();
    assert(screen==VIEWER&&strstr(dimensions,"First frame")&&thumbnail[0].ch.red==255);
    assert(!join(path,dir,"Files.png")&&!rename("icon.png",path));
    reload(dir,NULL);draw();tap(ROW);wait_for_image();
    assert(screen==VIEWER&&preview.header.w==144&&preview.header.h==144);
    snap("preview.ppm");
    fault=SHORT_SOURCE;assert(load_preview(path)==EIO);fault=NORMAL;
    assert(!join(source,dir,"bad.png"));write_text("\x89PNG\r\n\x1a\n");
    reload(dir,NULL);draw();tap(ROW);wait_for_image();
    assert(screen==ALERT);tap(DISMISS);assert(screen==ACTIONS);tap(BACK);
    assert(!truncate(source,IMAGE_BYTES+1)&&load_preview(source)==EFBIG);
    assert(!join(path,dir,"tile.bmp"));
    FILE *f=fopen(path,"r+b");assert(f);
    // A small file that claims to contain 3072 x 3072 pixels.
    assert(!fseek(f,18,SEEK_SET)&&fwrite("\0\014\0\0\0\014\0\0",1,8,f)==8&&!fclose(f));
    assert(load_preview(path)==EFBIG&&!image_memory);
    assert(!unlink(source)&&!symlink("tile.bmp",source)&&load_preview(source)==EPERM);
    puts("PNG, progressive JPEG, BMP, GIF, resizing, corrupt and oversized images passed");
}
static void delete_cases(void){
    char dir[PATH_MAX],folder[PATH_MAX],file[PATH_MAX],other[PATH_MAX];
    struct stat st;
    assert(delete_info((Entry){ROOT,true},&st)==EINVAL);
    assert(delete_info((Entry){"../outside",false},&st)==EINVAL);
    assert(!apply(NEW_DIR,"",ROOT,"Test",dir));
    assert(!apply(NEW_DIR,"",dir,"Keep",folder));
    assert(!join(source,folder,".hidden"));write_text("protected");
    assert(!join(file,dir,"Notes.txt"));strcpy(source,file);write_text("remove");
    reload(dir,NULL);draw();
    tap(MORE);tap(DELETE_BTN);assert(screen==CONFIRM_DELETE);
    tap(DELETE_OK);assert(screen==ALERT&&!access(folder,F_OK)&&list.count==2);
    tap(DISMISS);assert(screen==HOME);
    tap(MORE+1);tap(COPY_BTN);assert(!strcmp(clip,file));
    tap(MORE+1);tap(DELETE_BTN);assert(screen==CONFIRM_DELETE&&!access(file,F_OK));
    snap("confirm.ppm");
    // A second physical tap where the menu's Delete button was must be safe.
    px=241;step(1,281);step(0,281);px=150;
    assert(screen==ACTIONS&&dirty&&!access(file,F_OK)&&!strcmp(clip,file));draw();
    tap(DELETE_BTN);tap(DELETE_OK);
    assert(screen==HOME&&list.count==1&&access(file,F_OK)&&errno==ENOENT&&!*clip);
    assert(!join(other,folder,".hidden")&&!unlink(other));
    tap(MORE);tap(DELETE_BTN);tap(DELETE_OK);
    assert(screen==HOME&&!list.count&&access(folder,F_OK)&&errno==ENOENT);
    write_text("before");reload(dir,NULL);draw();tap(MORE);tap(DELETE_BTN);
    assert(!join(other,dir,"old")&&!rename(file,other));write_text("replacement");
    tap(DELETE_OK);assert(screen==ALERT&&!access(file,F_OK)&&!access(other,F_OK));
    tap(DISMISS);tap(MORE);tap(DELETE_BTN);
    assert(!unlink(file)&&!symlink("old",file));
    tap(DELETE_OK);assert(screen==ALERT&&!access(other,F_OK)&&check_path(file)==EPERM);
    tap(DISMISS);tap(MORE);tap(DELETE_BTN);
    assert(!unlink(other));tap(DELETE_OK);assert(screen==ALERT&&!list.count);
    tap(DISMISS);assert(screen==HOME);
    puts("Confirmed deletion, double tap, clipboard, hidden contents and replaced items passed");
}
static void tag_cases(void){
    char dir[PATH_MAX],file[PATH_MAX];
    assert(!apply(NEW_DIR,"",ROOT,"Music",dir));
    assert(!join(file,dir,"Sunrise.MP3")&&mp3_file(file)&&!mp3_file("mp3.zip"));
    static const unsigned char audio[70000]={0xff,0xfb,0x90,0x64,[69999]=42};
    static const unsigned char art[]="APIC\0\0\0\020\0\0\0image/png\0\3\0abc";
    static const unsigned char title_frame[]="TIT2\0\0\0\10\0\0\0Sunrise";
    for(int v=3;v<=4;v++){
        unsigned char head[10]={'I','D','3',v,0,0,0,0,0,sizeof art+sizeof title_frame-2};
        FILE *f=fopen(file,"wb");assert(f);
        assert(fwrite(head,1,10,f)==10);
        assert(fwrite(title_frame,1,sizeof title_frame-1,f)==sizeof title_frame-1);
        assert(fwrite(art,1,sizeof art-1,f)==sizeof art-1);
        assert(fwrite(audio,1,sizeof audio,f)==sizeof audio&&!fclose(f));
        reload(dir,NULL);draw();tap(ROW);
        assert(screen==TAGS&&tags.version==v&&!strcmp(tags.fields[TAG_TITLE].value,"Sunrise"));
        tap(TAG_ROW);tap(CLEAR);tap(KEY+1);tap(SAVE);tap(BACK);
        assert(screen==ACTIONS);tap(EDIT_TAGS);assert(!strcmp(tags.fields[TAG_TITLE].value,"Sunrise"));
        tap(TAG_ROW+TAG_ARTIST);tap(MODE);tap(MODE);tap(MODE);tap(KEY);tap(KEY+1);tap(SAVE);
        assert(!strcmp(tags.fields[TAG_ARTIST].value,"אב")&&tags_changed(&tags));
        tap(TAG_ROW+TAG_TRACK);tap(KEY+1);tap(SAVE);tap(NEXT);
        tap(TAG_ROW+TAG_YEAR);lv_textarea_set_text(field,"2025");tap(SAVE);tap(PREV);
        snap("tags.ppm");
        tap(SAVE_TAGS);
        while(running){poll_job();usleep(1000);}
        assert(screen==ALERT&&!strcmp(message,"Tags saved"));draw();tap(DISMISS);tap(EDIT_TAGS);
        assert(!strcmp(tags.fields[TAG_ARTIST].value,"אב")&&!strcmp(tags.fields[TAG_TRACK].value,"2"));
        assert(!strcmp(tags.fields[TAG_YEAR].value,"2025")&&!tags_changed(&tags));
        strcpy(tags.fields[TAG_ALBUM].value,"א Song 😀");
        memset(tags.fields[TAG_GENRE].value,'X',200);
        tags.fields[TAG_GENRE].value[200]=0;
        tags.fields[TAG_TITLE].value[0]=0;
        struct stat original=tags.stamp;
        fault=SHORT_SOURCE;assert(save_tags(file,&tags)==EIO);
        fault=CANCEL_COPY;assert(save_tags(file,&tags)==ECANCELED);
        atomic_store(&cancel_copy,false);fault=NORMAL;
        struct stat st;assert(!stat(file,&st)&&same_item(&st,&original));
        assert(!save_tags(file,&tags)&&save_tags(file,&tags)==ESTALE);
        assert(!load_tags(file,&tags)&&tags.version==v&&!tags.fields[TAG_TITLE].offset);
        assert(!strcmp(tags.fields[TAG_ALBUM].value,"א Song 😀")&&strlen(tags.fields[TAG_GENRE].value)==200);
        int fd=open(file,O_RDONLY);assert(fd>=0);
        unsigned char readback[sizeof audio];
        assert(!read_at(fd,10,readback,sizeof art-1)&&!memcmp(readback,art,sizeof art-1));
        assert(!read_at(fd,tags.audio,readback,sizeof audio)&&!memcmp(readback,audio,sizeof audio));
        close(fd);reload(dir,NULL);draw();assert(list.count==1);
    }
    FILE *f=fopen(file,"wb");assert(f);
    assert(fwrite(audio,1,sizeof audio,f)==sizeof audio&&!fclose(f));
    assert(!load_tags(file,&tags)&&!tags.audio);
    strcpy(tags.fields[TAG_TITLE].value,"New title");
    assert(!save_tags(file,&tags)&&!load_tags(file,&tags)&&!strcmp(tags.fields[0].value,"New title"));
    strcpy(source,file);write_text("not a real MP3");
    assert(load_tags(file,&tags)==EILSEQ);
    write_text("ID3\2invalid");assert(load_tags(file,&tags)==ENOTSUP);
    f=fopen(file,"wb");assert(f&&fwrite("ID3\3\0\0\0\0\0\177",1,10,f)==10&&!fclose(f));
    assert(load_tags(file,&tags)==EILSEQ);
    TagField tmp={0};
    assert(!decode_text(&tmp,(const unsigned char*)"\3a\0b",4));
    assert(decode_text(&tmp,(const unsigned char*)"\2\5\320",3)&&!strcmp(tmp.value,"א"));
    puts("MP3 ID3v2.3/v2.4, tag creation, Unicode, cover art, cancellation and audio preservation passed");
}

static void await_copy(void){
    assert(running);
    while(running){poll_job();usleep(1000);}
    if(dirty)draw();
}
static int find_entry(const char *name){
    for(size_t i=0;i<list.count;i++)if(!strcmp(leaf(list.entries[i].path),name))return (int)i;
    assert(!"missing entry");return -1;
}
static void select_action(const char *name){
    int i=find_entry(name);first=(size_t)i;draw();tap(MORE+i-(int)first);
    assert(screen==ACTIONS&&!strcmp(leaf(list.entries[selected].path),name));
}
static void system_cases(void){
    int root_check=pinned_path("/","/"),proc_check=pinned_path("/","/proc");
    assert(root_check>=0&&proc_check>=0&&virtual_filesystem(proc_check));
    if(fd_mount_id(root_check)&&fd_mount_id(proc_check))assert(fd_mount_id(root_check)!=fd_mount_id(proc_check));
    close(root_check);close(proc_check);
    assert(mkdtemp(linux_root));
    char usr[PATH_MAX],etc[PATH_MAX],file[PATH_MAX],folder[PATH_MAX],sub[PATH_MAX];
    char dest[PATH_MAX],link[PATH_MAX],tmp[PATH_MAX];
    assert(!join(usr,linux_root,"usr")&&!mkdir(usr,0700));
    assert(!join(linux_data,usr,"data")&&!mkdir(linux_data,0700));
    assert(!join(etc,linux_root,"etc")&&!mkdir(etc,0700));
    assert(!join(file,etc,"settings.conf"));strcpy(source,file);write_text("original system settings\n");
    assert(!join(folder,linux_data,"config")&&!mkdir(folder,0700));
    assert(!join(sub,folder,"nested")&&!mkdir(sub,0700));
    assert(!join(tmp,sub,"data.txt"));strcpy(source,tmp);write_text("nested system file\n");
    assert(!join(tmp,folder,"hidden"));strcpy(source,tmp);write_text("system file\n");
    assert(!join(tmp,folder,".secret"));strcpy(source,tmp);write_text("hidden file\n");
    assert(snprintf(tmp,sizeof tmp,"%s/named:bad",folder)>0);strcpy(source,tmp);write_text("invalid FAT name\n");
    assert(!join(tmp,folder,"pipe")&&!mkfifo(tmp,0600));
    assert(!join(link,folder,"linked")&&!symlink(file,link));
    assert(!join(tmp,linux_root,"alias")&&!symlink(usr,tmp));
    assert(!join(tmp,linux_root,"proc")&&!mkdir(tmp,0700));
    assert(!join(dest,tmp,"virtual.txt"));strcpy(source,dest);write_text("virtual file\n");
    assert(system_read_fd(dest)<0&&errno==EPERM);
    assert(!system_copyable(dest)&&!system_copyable(linux_root));
    int fd=system_read_fd(file);assert(fd>=0);char buffer[65]={0};
    assert(read(fd,buffer,sizeof buffer)>0&&!strcmp(buffer,"original system settings\n"));close(fd);
    assert(system_read_fd(link)<0&&errno==EPERM);
    assert(snprintf(tmp,sizeof tmp,"%s/alias/data",linux_root)>0);
    assert(pinned_path(linux_root,tmp)<0);
    // Storage-level mutation guards remain TF-only, regardless of UI mode.
    assert(apply(RENAME,file,ROOT,"MustNotMove",dest)==EINVAL);
    assert(apply(MOVE,file,ROOT,"MustNotMove",dest)==EINVAL);
    assert(apply(NEW_DIR,"",etc,"MustNotCreate",dest)==EINVAL);
    assert(apply(COPY,file,ROOT,"NotNormalCopy",dest)==EINVAL);
    assert(apply(SYSTEM_COPY,file,etc,"MustNotWrite",dest)==EINVAL);
    assert(apply(SYSTEM_COPY,link,ROOT,"LinkCopy",dest)==EPERM);
    assert(!join(tmp,ROOT,"destination-link")&&!symlink(etc,tmp));
    assert(apply(SYSTEM_COPY,file,tmp,"MustNotWrite",dest)==EPERM);
    assert(!join(tmp,etc,"MustNotCreate")&&access(tmp,F_OK)<0);
    struct stat before,after;assert(!stat(file,&before));
    // Enter system files from the ordinary TF UI; navigate, view, and copy.
    reload_mode(ROOT,NULL,false);draw();tap(TOOLS_BTN);tap(SYSTEM_BTN);
    assert(system_mode&&!strcmp(list.dir,linux_root));snap("system-root.ppm");
    select_action("alias");tap(LINK_TARGET);assert(system_mode&&!strcmp(list.dir,usr));
    tap(UP);assert(!strcmp(list.dir,linux_root));
    select_action("etc");tap(ENTER);assert(system_mode&&!strcmp(list.dir,etc));
    select_action("settings.conf");snap("system-actions.ppm");tap(READ);assert(screen==READER);
    strcpy(source,file);bool more;assert(!text_chunk(buffer,60,0,&more)&&!more&&!strcmp(buffer,"original system settings\n"));
    tap(BACK);tap(COPY_BTN);assert(!system_mode&&!strcmp(list.dir,ROOT)&&clipop==SYSTEM_COPY&&!strcmp(clip,file));
    tap(PASTE);assert(op==SYSTEM_COPY&&!strcmp(namebuf,"settings.conf"));
    tap(SAVE);await_copy();assert(screen==HOME&&!*clip);
    assert(!join(dest,ROOT,"settings.conf"));
    assert(!stat(file,&after)&&same_item(&before,&after));
    fd=open(dest,O_RDONLY);assert(fd>=0);memset(buffer,0,sizeof buffer);
    assert(read(fd,buffer,sizeof buffer)>0&&!strcmp(buffer,"original system settings\n"));close(fd);
    // No overwrite, cancellation, short read and source unchanged.
    assert(apply(SYSTEM_COPY,file,ROOT,"settings.conf",dest)==EEXIST);
    atomic_store(&cancel_copy,true);
    assert(apply(SYSTEM_COPY,file,ROOT,"CanceledSystem",dest)==ECANCELED&&access(dest,F_OK)<0);
    atomic_store(&cancel_copy,false);fault=SHORT_SOURCE;
    assert(apply(SYSTEM_COPY,file,ROOT,"ShortSystem",dest)==EIO&&access(dest,F_OK)<0);fault=NORMAL;
    // Persistent data shortcut, folder copy skipping links and special nodes.
    tap(TOOLS_BTN);tap(DATA_BTN);assert(system_mode&&!strcmp(list.dir,linux_data));
    select_action("config");tap(COPY_BTN);assert(!system_mode&&clipop==SYSTEM_COPY);
    tap(PASTE);assert(!strcmp(namebuf,"config"));tap(SAVE);await_copy();
    assert(screen==ALERT&&system_skipped==3&&strstr(message,"3 entries"));tap(DISMISS);
    assert(!join(dest,ROOT,"config")&&!join(tmp,dest,"nested")&&!join(link,tmp,"data.txt")&&!access(link,F_OK));
    assert(!join(tmp,dest,".secret")&&!access(tmp,F_OK));
    assert(!join(tmp,dest,"linked")&&access(tmp,F_OK)<0);
    assert(!join(tmp,dest,"pipe")&&access(tmp,F_OK)<0);
    assert(snprintf(tmp,sizeof tmp,"%s/named:bad",dest)>0&&access(tmp,F_OK)<0);
    assert(!stat(file,&after)&&same_item(&before,&after));
    // Source selection remains on clipboard while navigating TF dirs.
    tap(TOOLS_BTN);tap(SYSTEM_BTN);select_action("etc");tap(ENTER);
    select_action("settings.conf");tap(COPY_BTN);assert(!system_mode&&clipop==SYSTEM_COPY);
    select_action("config");tap(ENTER);assert(!system_mode&&strstr(list.dir,"/config")&&*clip);
    tap(PASTE);tap(SAVE);await_copy();assert(screen==HOME&&!*clip);
    assert(!join(tmp,list.dir,"settings.conf")&&!access(tmp,F_OK));
    tap(TOOLS_BTN);tap(DATA_BTN);assert(system_mode);tap(UP);assert(!strcmp(list.dir,usr));
    tap(UP);assert(!strcmp(list.dir,linux_root));
    tap(TOOLS_BTN);tap(ROOT_BTN);assert(!system_mode&&!strcmp(list.dir,ROOT));
    puts("System read-only navigation, persistent shortcut, links, guarded copying, no overwrite and special-entry filtering passed");
}

int main(){
 lv_init();lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
 lv_disp_drv_t d;lv_disp_drv_init(&d);d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;lv_disp_t *display=lv_disp_drv_register(&d);assert(display);
 assert(mkdtemp(ROOT));
 char a[PATH_MAX],b[PATH_MAX],c[PATH_MAX],dest[PATH_MAX];
 assert(!apply(NEW_DIR,"",ROOT,"Albums",a));
 assert(!apply(NEW_DIR,"",ROOT,"שירים",b));
 assert(!apply(NEW_DIR,"",a,"Live",c));
 assert(!join(source,c,"Track.txt"));
 reader_cases();
 FILE *f=fopen(source,"w");assert(f);
 for(int i=0;i<55;i++)fputs("0123456789 - שלום עולם\n",f);
 fclose(f);
 char textbuf[CHUNK+5];bool more;
 assert(!text_chunk(textbuf,CHUNK,0,&more)&&more);
 assert(!text_chunk(textbuf,CHUNK,CHUNK,&more)&&!more);
 assert(apply(COPY,a,c,"nested",dest)==EINVAL);
 assert(apply(NEW_DIR,"",ROOT,"../escape",dest)==EINVAL);
 assert(apply(MOVE,b,ROOT,"Albums",dest)==EEXIST);
 fault=SHORT_SOURCE;
 assert(apply(COPY,source,b,"Short",dest)==EIO && access(dest,F_OK)<0);
 fault=CANCEL_COPY;
 assert(apply(COPY,source,b,"Canceled",dest)==ECANCELED && access(dest,F_OK)<0);
 atomic_store(&cancel_copy,false);
 fault=INTERRUPT_ONCE;
 assert(!apply(COPY,a,b,"Music",dest) && fault==NORMAL);
 assert(!apply(RENAME,dest,b,"Copied",a));
 assert(!apply(MOVE,a,ROOT,"Practice",dest));
 assert(join(c,dest,"Live/Track.txt")==EINVAL);
 assert(!join(a,dest,"Live"));assert(!join(c,a,"Track.txt"));
 FILE *orig=fopen(source,"rb"),*copy=fopen(c,"rb");assert(orig&&copy);
 for(;;){int ch=fgetc(orig);assert(ch==fgetc(copy));if(ch==EOF)break;}
 fclose(orig);fclose(copy);
 assert(!join(c,ROOT,"Notes.txt"));
 assert(!rename(source,c));
 f=fopen(c,"w");assert(f);fputs("Practice notes\n\n01   Warm up in A minor\n02   Transpose to B minor\n03   Repeat at 75% speed\n\nשלום עולם\n",f);fclose(f);
 atomic_store(&cancel_copy,true);assert(apply(COPY,c,b,"Canceled",dest)==ECANCELED);
 atomic_store(&cancel_copy,false);
 build_ui();snap("start.ppm");
 selected=3;show(ACTIONS);draw();snap("actions.ppm");
 edit_name(RENAME,c);draw();snap("keyboard.ppm");
 strcpy(source,c);show(READER);draw();snap("reader.ppm");
 tap(BACK);tap(COPY_BTN);tap(PASTE);tap(CLEAR);tap(KEY+23);tap(KEY+26);tap(KEY+19);tap(KEY+23);tap(KEY+19);tap(SAVE);
 while(running){poll_job();usleep(1000);}
 assert(screen==HOME);assert(!join(a,ROOT,"x.txt"));assert(!access(a,F_OK));
 draw();tap(TOOLS_BTN);tap(MKDIR);tap(MODE);tap(MODE);tap(MODE);tap(KEY);tap(KEY+1);tap(SAVE);
 while(running){poll_job();usleep(1000);}
 assert(screen==HOME);assert(!join(a,ROOT,"אב"));assert(!access(a,F_OK));
 assert(!join(a,ROOT,"link"));assert(!symlink("/tmp",a));assert(check_path(a)==EPERM);
 for(int i=0;i<10;i++){
    char folder[10];snprintf(folder,sizeof folder,"F%d",i);
    assert(!apply(NEW_DIR,"",ROOT,folder,b));
 }
 reload(ROOT,NULL);draw();
 lv_indev_drv_t driver;lv_indev_drv_init(&driver);driver.read_cb=touch_test;driver.type=LV_INDEV_TYPE_POINTER;lv_indev_t *indev=lv_indev_drv_register(&driver);assert(indev);
 step(1,236);step(1,192);step(1,137);step(0,137);
 assert(first==2&&!dirty&&screen==HOME);
 step(1,140);step(1,193);step(1,237);step(0,237);
 assert(!first&&!dirty&&screen==HOME);
 step(1,125);step(0,125);assert(dirty&&strcmp(list.dir,ROOT));
 puts("Drag and tap passed");
 preview_cases();
 delete_cases();
 tag_cases();
 system_cases();
 edit_name(NEW_DIR,"");draw();
 px=75;step(1,180);px=125;step(1,180);px=185;step(1,180);
 px=255;step(1,180);step(0,180);assert(!done&&screen==EDIT&&lv_obj_get_x(lv_scr_act())==0);
 show(HOME);draw();px=75;step(1,180);px=125;step(1,180);
 assert(!done&&lv_obj_get_x(lv_scr_act())==50);
 step(0,180);step(0,180);step(0,180);assert(!done&&lv_obj_get_x(lv_scr_act())==0);
 px=75;step(1,180);px=125;step(1,180);px=185;step(1,180);
 px=255;step(1,180);step(0,180);assert(!done);step(0,180);step(0,180);
 assert(done&&screen==HOME&&lv_obj_get_x(lv_scr_act())==360);
 lv_indev_delete(indev);
 lv_disp_remove(display);
 lv_mem_free(d.draw_ctx);
 release(&list);
 puts("UTF-8 pagination, copy interruptions, storage and UI passed");
}
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
