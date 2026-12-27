#include "lvgl/lvgl.h"
#include "fbdev.h"
#include "evdev.h"

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <glob.h>
#include <limits.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_SIZE 360
#define TOUCH_NAME "cst816t"

static lv_color_t pixels[SCREEN_SIZE * SCREEN_SIZE];
static bool open_touch(const char *path)
{
    if (path)
        return evdev_set_file(path);

    glob_t devices = {0};
    bool opened = false;
    if (glob("/dev/input/event*", 0, NULL, &devices) == 0) {
        for (size_t i = 0; i < devices.gl_pathc; ++i) {
            char name[64] = {0};
            int fd = open(devices.gl_pathv[i], O_RDONLY | O_CLOEXEC);
            if (fd < 0)
                continue;
            int result = ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
            close(fd);
            if (result > 0 && strcmp(name, TOUCH_NAME) == 0) {
                opened = evdev_set_file(devices.gl_pathv[i]);
                break;
            }
        }
    }
    globfree(&devices);
    return opened;
}

#include "exit_swipe.h"
static void check_exit_swipe(lv_indev_drv_t *driver, const lv_indev_data_t *data);
static void read_touch(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    data->continue_reading = evdev_read(driver, data);
    check_exit_swipe(driver,data);
}

static uint32_t monotonic_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

LV_FONT_DECLARE(hebrew_14);
LV_FONT_DECLARE(hebrew_20);
static lv_font_t names14, names20;

// Keep the file extension and folder icon anchored while LVGL reorders Hebrew runs.
static void filename_style(lv_obj_t *label, const lv_font_t *font){
    lv_obj_set_style_text_font(label,font,0);
    lv_obj_set_style_base_dir(label,LV_BASE_DIR_LTR,0);
}

static volatile sig_atomic_t done;
static void quit(int sig){ (void)sig; done=1; }
#include "storage.h"
#include "id3.h"
#include "preview.h"
#include "drag.h"
#include <sys/statvfs.h>
static Listing list;
static size_t first,selected;
static char clip[PATH_MAX],source[PATH_MAX],target[PATH_MAX],namebuf[1024],message[256];
static enum operation op,clipop;
static enum view {HOME,ACTIONS,EDIT,READER,BUSY,ALERT,TOOLS,CONFIRM_DELETE,LOADING,VIEWER,TAGS} screen;
static Tags tags;
static int tag_page,tag_index;
static struct stat pending_delete;
static enum view previous_view;
static bool dirty,running,system_mode;
static pthread_t task;
static atomic_bool finished;
static int result,layout;
static lv_obj_t *field,*progress;
static off_t position;
static const char *layouts[]={"abcdefghijklmnopqrstuvwxyz._","ABCDEFGHIJKLMNOPQRSTUVWXYZ._","1234567890-_.,()[]+!@#$%&='~","אבגדהוזחטיכלמנסעפצקרשתךםןףץ."};
enum {EXIT=1,UP,BACK,TOOLS_BTN,PASTE,MKDIR,PREV,NEXT,ENTER,READ,RENAME_BTN,COPY_BTN,MOVE_BTN,
      SAVE,MODE,SPACE,ERASE,CLEAR,CANCEL,ROOT_BTN,REFRESH,CLEAR_CLIP,DISMISS,
      DELETE_BTN,DELETE_OK,VIEW_IMAGE,EDIT_TAGS,SAVE_TAGS,SYSTEM_BTN,DATA_BTN,COPY_CURRENT,LINK_TARGET,TAG_ROW=40,ROW=50,MORE=60,KEY=100};
static void event(lv_event_t*);
static void show(enum view v){screen=v;dirty=true;}
static void alert(const char *s){
    snprintf(message,sizeof message,"%s",s);
    previous_view=screen;show(ALERT);
}
static bool reload_mode(const char *path,const char *focus,bool readonly){
    if(readonly?!scan_system_path(&list,path):(check_path(path)||!scan(&list,path))){
        alert("Cannot read folder");return false;
    }
    system_mode=readonly;
    first=0;
    if(focus)for(size_t i=0;i<list.count;i++)
        if(!strcmp(focus,list.entries[i].path)){first=i/4*4;break;}
    show(HOME);return true;
}
static void reload(const char *path,const char *focus){reload_mode(path,focus,system_mode);}
static bool copy_operation(void){return op==COPY||op==SYSTEM_COPY;}
static void *work(void *unused){
    (void)unused;
    result=op==WRITE_TAGS?save_tags(source,&tags):apply(op,source,list.dir,namebuf,target);
    atomic_store(&finished,true);
    return NULL;
}
static void *load_image(void *unused){
    (void)unused;
    result=system_mode?load_preview_mode(source,true):load_preview(source);
    atomic_store(&finished,true);
    return NULL;
}
static void start_job(enum view view){
    atomic_store(&finished,false);
    if(pthread_create(&task,NULL,view==LOADING?load_image:work,NULL)){
        alert("Cannot start operation");return;
    }
    running=true;show(view);
}
static void open_image(const char *path){
    strcpy(source,path);
    lv_img_cache_invalidate_src(&preview);
    start_job(LOADING);
}
static void open_tags(const char *path){
    int err=load_tags(path,&tags);
    if(err){
        show(ACTIONS);
        alert(err==ENOTSUP?"Unsupported ID3 format":err==EILSEQ?
              "Invalid MP3 or ID3 tag":strerror(err));
        return;
    }
    strcpy(source,path);op=WRITE_TAGS;tag_page=0;show(TAGS);
}
static void poll_job(void){
    if(!running)return;
    if(!atomic_load(&finished)){
        if((copy_operation()||op==WRITE_TAGS)&&screen==BUSY&&!dirty)
            lv_label_set_text_fmt(progress,"%u MiB",atomic_load(&copied_kib)/1024);
        return;
    }
    pthread_join(task,NULL);running=false;
    if(screen==LOADING){
        if(!result)show(VIEWER);
        else{
            show(ACTIONS);
            alert(result==EFBIG?"Image too large":result==EILSEQ?
                  "Invalid or unsupported image":strerror(result));
        }
        return;
    }
    if(op==WRITE_TAGS){
        show(result?TAGS:ACTIONS);
        alert(!result?"Tags saved":result==ESTALE?"File changed. Reopen it.":
              result==ECANCELED?"Save canceled":result==ENOSPC?"Not enough space for a copy":strerror(result));
        return;
    }
    if(result){
        show(EDIT);
        alert(partial?"Incomplete folder copy.\nOriginal unchanged.":result==EEXIST?"Name already exists":result==ENODEV?"TF card is not mounted":result==EINVAL?"Invalid name or destination":strerror(result));
    }else{
        if(op==MOVE||op==RENAME||op==SYSTEM_COPY)clip[0]=0;
        show(HOME);reload(list.dir,target);
        if(op==SYSTEM_COPY&&system_skipped&&screen==HOME){
            char note[100];snprintf(note,sizeof note,"Copied to TF.\n%u entries skipped.",system_skipped);
            alert(note);
        }
    }
}
static void edit_name(enum operation what,const char *path){
    op=what;strcpy(source,path);layout=0;
    strcpy(namebuf,*path?leaf(path):"");show(EDIT);
}
static int text_chunk(char *text,size_t size,off_t offset,bool *more){
    int err=system_mode?0:check_path(source);
    if(err)return err;
    int fd=system_mode?system_read_fd(source):open(source,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno;
    // Finish any character that starts on this page. One extra byte tells
    // us whether there is really another page after that character.
    size_t n=0;
    while(n<size+4){
        ssize_t got=pread(fd,text+n,size+4-n,offset+n);
        if(got<0 && errno==EINTR)continue;
        if(got<0){err=errno;close(fd);return err;}
        if(!got)break;
        n+=got;
    }
    close(fd);
    size_t i=0,out=0;
    if(!offset && n>=3 && !memcmp(text,"\xef\xbb\xbf",3))i=3;
    if(offset)while(i<n && i<3 && (text[i]&192)==128)i++;
    while(i<n && i<size){
        unsigned char c=text[i];
        if(!c)return EILSEQ;
        int bytes=c<128?1:c<194?0:c<224?2:c<240?3:c<=244?4:0;
        if(!bytes || i+bytes>n)return EILSEQ;
        for(int k=1;k<bytes;k++)if((text[i+k]&192)!=128)return EILSEQ;
        if(bytes>=3){
            unsigned char second=text[i+1];
            if((c==0xe0 && second<0xa0) || (c==0xed && second>=0xa0) ||
               (c==0xf0 && second<0x90) || (c==0xf4 && second>=0x90))return EILSEQ;
        }
        if(c=='\r'){
            if(i+1<n && text[i+1]=='\n'){i++;continue;}
            text[i]='\n';
        }
        if(c=='\t')text[i]=' ';
        for(int k=0;k<bytes;k++)text[out++]=text[i++];
    }
    *more=i<n;
    text[out]=0;return 0;
}
static bool text_file(const char *name){
    static const char *ext[]={"txt","log","lrc","csv","md","ini","json","xml","cue",
                              "m3u","m3u8","srt","yaml","conf"};
    const char *dot=strrchr(name,'.');
    if(dot)for(size_t i=0;i<sizeof ext/sizeof *ext;i++)
        if(!strcasecmp(dot+1,ext[i]))return true;
    return false;
}
#define CHUNK 1024
static void copy_to_tf(const char *path){
    if(!system_copyable(path)){alert("Cannot copy this system entry");return;}
    char saved[PATH_MAX];strcpy(saved,path);
    if(!reload_mode(ROOT,NULL,false))return;
    strcpy(clip,saved);clipop=SYSTEM_COPY;
}
static bool regular_entry(Entry e){return S_ISREG(e.mode);}
static void follow_link(const char *path){
    char resolved[PATH_MAX];int err=system_realpath(path,resolved);
    if(err){alert("Cannot resolve link");return;}
    struct stat st;
    if(lstat(resolved,&st)){alert("Link target unavailable");return;}
    if(S_ISDIR(st.st_mode)){reload(resolved,NULL);return;}
    char parent[PATH_MAX];strcpy(parent,resolved);
    char *slash=strrchr(parent,'/');
    if(!slash){alert("Link target unavailable");return;}
    if(slash==parent)slash[1]=0;else *slash=0;
    reload(parent,resolved);
}
static void event(lv_event_t *ev){
    if(dirty)return;
    int id=(intptr_t)lv_event_get_user_data(ev);
    if(system_mode&&(id==MKDIR||id==PASTE||id==RENAME_BTN||id==MOVE_BTN||id==DELETE_BTN||
       id==DELETE_OK||id==EDIT_TAGS||id==SAVE_TAGS||id==SAVE||id>=KEY||
       (id>=TAG_ROW&&id<ROW)))return;
    if(id>=KEY){
        const char *key=lv_label_get_text(lv_obj_get_child(lv_event_get_target(ev),0));
        lv_textarea_add_text(field,key);return;
    }
    if(id>=ROW){
        if(dragging || screen!=HOME || first+id%10>=list.count)return;
        selected=first+id%10;
        Entry e=list.entries[selected];
        if(id<MORE&&e.folder)reload(e.path,NULL);
        else if(id<MORE&&(!system_mode||(regular_entry(e)&&!kernel_path(e.path)))&&image_file(leaf(e.path)))open_image(e.path);
        else if(id<MORE&&!system_mode&&mp3_file(leaf(e.path)))open_tags(e.path);
        else if(id<MORE&&(!system_mode||(regular_entry(e)&&!kernel_path(e.path)))&&text_file(leaf(e.path))){
            strcpy(source,e.path);position=0;show(READER);
        }else show(ACTIONS);
        return;
    }
    if(id>=TAG_ROW&&id<TAG_ROW+TAG_COUNT&&screen==TAGS){
        tag_index=id-TAG_ROW;
        TagField *f=&tags.fields[tag_index];
        if(f->locked){alert("This field is read-only");return;}
        strcpy(namebuf,f->value);
        layout=tag_index==TAG_TRACK||tag_index==TAG_YEAR||tag_index==TAG_DISC?2:0;
        show(EDIT);return;
    }
    switch(id){
    case EXIT:done=1;break;
    case DISMISS:show(previous_view);break;
    case BACK:
        if(screen==EDIT&&op==WRITE_TAGS)show(TAGS);
        else show(screen==READER||screen==VIEWER||screen==CONFIRM_DELETE||screen==TAGS?ACTIONS:HOME);
        break;
    case UP:{
        char parent[PATH_MAX],old[PATH_MAX];
        strcpy(old,list.dir);strcpy(parent,old);
        const char *root=system_mode?SYSTEM_ROOT:ROOT;
        if(strcmp(parent,root)){char *slash=strrchr(parent,'/');if(!slash)break;
            if(slash==parent)slash[1]=0;else *slash=0;}
        reload(parent,old);break;}
    case TOOLS_BTN:show(TOOLS);break;
    case ROOT_BTN:reload_mode(ROOT,NULL,false);break;
    case SYSTEM_BTN:reload_mode(SYSTEM_ROOT,NULL,true);break;
    case DATA_BTN:{char resolved[PATH_MAX];
        if(system_realpath(SYSTEM_DATA,resolved)){alert("/usr/data unavailable");break;}
        reload_mode(resolved,NULL,true);break;}
    case COPY_CURRENT:if(system_mode)copy_to_tf(list.dir);break;
    case LINK_TARGET:if(system_mode&&screen==ACTIONS&&selected<list.count)follow_link(list.entries[selected].path);break;
    case CLEAR_CLIP:clip[0]=0;show(HOME);break;
    case REFRESH:reload(list.dir,NULL);break;
    case PREV:case NEXT:
        if(screen==READER)position+=id==NEXT?CHUNK:-CHUNK;
        else if(screen==TAGS)tag_page=id==NEXT?1:0;
        else if(id==NEXT)first+=4;else first=first>4?first-4:0;
        dirty=true;break;
    case ENTER:reload(list.entries[selected].path,NULL);break;
    case VIEW_IMAGE:open_image(list.entries[selected].path);break;
    case EDIT_TAGS:open_tags(list.entries[selected].path);break;
    case SAVE_TAGS:
        if(screen!=TAGS||!tags_changed(&tags))break;
        atomic_store(&cancel_copy,false);atomic_store(&copied_kib,0);
        start_job(BUSY);break;
    case READ:if(system_mode&&(!regular_entry(list.entries[selected])||kernel_path(list.entries[selected].path)))break;
        strcpy(source,list.entries[selected].path);position=0;show(READER);break;
    case COPY_BTN:case MOVE_BTN:
        if(system_mode){if(id==COPY_BTN&&screen==ACTIONS&&selected<list.count)copy_to_tf(list.entries[selected].path);break;}
        strcpy(clip,list.entries[selected].path);clipop=id==COPY_BTN?COPY:MOVE;show(HOME);break;
    case RENAME_BTN:edit_name(RENAME,list.entries[selected].path);break;
    case DELETE_BTN:{
        if(screen!=ACTIONS)break;
        int err=delete_info(list.entries[selected],&pending_delete);
        if(err)alert("Cannot access item");
        else show(CONFIRM_DELETE);
        break;}
    case DELETE_OK:{
        if(screen!=CONFIRM_DELETE)break;
        Entry e=list.entries[selected];
        int err=delete_item(e,&pending_delete);
        if(!err&&!strcmp(clip,e.path))clip[0]=0;
        size_t old_first=first;
        show(HOME);reload(list.dir,NULL);first=old_first;
        if(err&&screen==HOME)
            alert(err==ENOTEMPTY||err==EEXIST?"Folder is not empty":
                  err==ESTALE||err==ENOENT?"Item changed or missing":strerror(err));
        break;}
    case MKDIR:edit_name(NEW_DIR,"");break;
    case PASTE:edit_name(clipop,clip);break;
    case MODE:case SAVE:{
        const char *s=lv_textarea_get_text(field);
        if(strlen(s)>=sizeof namebuf){alert("Name too long");break;}
        strcpy(namebuf,s);
        if(id==MODE){layout=(layout+1)%4;dirty=true;break;}
        if(op==WRITE_TAGS){strcpy(tags.fields[tag_index].value,namebuf);show(TAGS);break;}
        atomic_store(&cancel_copy,false);atomic_store(&copied_kib,0);
        start_job(BUSY);break;}
    case CANCEL:atomic_store(&cancel_copy,true);break;
    case SPACE:lv_textarea_add_char(field,' ');break;
    case ERASE:lv_textarea_del_char(field);break;
    case CLEAR:lv_textarea_set_text(field,"");break;
    }
}
#define MINT 0x64edc9
#define INK 0x0b1422
#define PANEL 0x203249
#define GOLD 0xffc572
#define RED 0xad3547
#define WHITE 0xf5f8fd
static lv_obj_t *item(const char *s,int x,int y,int w,int h,int id,unsigned color,bool small){
    lv_obj_t *p=lv_scr_act();
    if(id){
        p=lv_btn_create(p);lv_obj_set_size(p,w,h);lv_obj_align(p,LV_ALIGN_CENTER,x,y);
        lv_obj_set_style_pad_all(p,0,0);lv_obj_set_style_shadow_width(p,0,0);
        lv_obj_set_style_radius(p,h>36?16:9,0);
        lv_obj_set_style_bg_color(p,lv_color_hex(color),0);
        lv_obj_set_style_bg_color(p,lv_color_hex(0x477397),LV_STATE_PRESSED);
        lv_obj_add_event_cb(p,event,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    }
    lv_obj_t *l=lv_label_create(p);filename_style(l,small?&names14:&names20);
    lv_obj_set_style_text_color(l,lv_color_hex(!id?color:color==MINT||color==GOLD?INK:WHITE),0);
    lv_label_set_text(l,s);
    lv_obj_set_width(l,id?w-6:w);
    lv_label_set_long_mode(l,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(l,LV_ALIGN_CENTER,id?0:x,id?0:y);return l;
}
static void title(const char *s,int y){item(s,0,y,252,0,0,MINT,false);}
static void back(void){item(LV_SYMBOL_LEFT " Back",0,-131,126,48,BACK,PANEL,false);}
static void pages(bool less,bool more,int y,const char *s){
    if(less)item(LV_SYMBOL_LEFT,-90,y,54,40,PREV,PANEL,false);
    if(more)item(LV_SYMBOL_RIGHT,90,y,54,40,NEXT,PANEL,false);
    item(s,0,y,120,0,0,WHITE,true);
}
static lv_obj_t *names[5],*symbols[5],*range_label;
static void paint_files(void){
    if(first>(size_t)limit())first=limit();
    for(int i=0;i<5&&first+i<list.count;i++){
        Entry e=list.entries[first+i];
        lv_label_set_text(names[i],leaf(e.path));
        lv_label_set_text(symbols[i],e.folder?LV_SYMBOL_DIRECTORY:
                          system_mode&&S_ISLNK(e.mode)?LV_SYMBOL_RIGHT:
                          system_mode&&!S_ISREG(e.mode)?LV_SYMBOL_WARNING:
                          image_file(leaf(e.path))?LV_SYMBOL_IMAGE:
                          mp3_file(leaf(e.path))?LV_SYMBOL_AUDIO:LV_SYMBOL_FILE);
        lv_obj_set_style_text_color(symbols[i],lv_color_hex(e.folder?GOLD:MINT),0);
    }
    if(list.count)lv_label_set_text_fmt(range_label,"%s%d-%d / %d  |  Right: exit",system_mode?"RO  ":"",(int)first+1,(int)(first+4<list.count?first+4:list.count),(int)list.count);
    else lv_label_set_text(range_label,system_mode?"Read-only | Right: exit":"Swipe right to exit");
    place_rows();
}
static void home(void){
    item(LV_SYMBOL_LIST " Tools",-52,-129,100,46,TOOLS_BTN,PANEL,false);
    if(strcmp(list.dir,system_mode?SYSTEM_ROOT:ROOT))item(LV_SYMBOL_UP " Up",52,-129,92,46,UP,PANEL,false);
    else item(LV_SYMBOL_HOME,52,-129,92,46,REFRESH,PANEL,false);
    if(system_mode){char path[PATH_MAX+8];snprintf(path,sizeof path,"RO /%s",relative_to(list.dir,SYSTEM_ROOT));title(path,-92);}
    else title(!strcmp(list.dir,ROOT)?"TF card":leaf(list.dir),-92);
    begin_list(8,44,&first,&list.count,paint_files);
    for(int i=0;i<5;i++){
        lv_obj_t *l=names[i]=item("",-24,0,234,42,ROW+i,PANEL,false);
        attach_row(lv_obj_get_parent(l),i,0,-29);
        lv_obj_set_width(l,184);lv_obj_align(l,LV_ALIGN_LEFT_MID,39,0);
        lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
        lv_obj_t *icon=symbols[i]=lv_label_create(lv_obj_get_parent(l));
        lv_obj_set_style_text_font(icon,&names20,0);
        lv_obj_align(icon,LV_ALIGN_LEFT_MID,10,0);
        lv_obj_t *more=item("...",120,0,52,42,MORE+i,0x28435a,false);
        attach_row(lv_obj_get_parent(more),i,1,120);
    }
    if(!list.count)title("Empty folder",0);
    range_label=item("",0,103,234,0,0,WHITE,true);
    paint_files();
    if(system_mode)item("TF card",0,141,150,44,ROOT_BTN,MINT,false);
    else if(*clip)item(clipop==MOVE?"Move here":clipop==SYSTEM_COPY?"Paste copy":"Paste",0,141,166,44,PASTE,MINT,false);
    else item("+ Folder",0,141,144,44,MKDIR,MINT,false);
}
static void editor(void){
    const char *labels[]={"Create","Rename","Paste","Move","Done","Paste"};
    item("Back",-56,-129,76,42,BACK,PANEL,false);
    item(labels[op],45,-129,110,42,SAVE,MINT,false);
    field=lv_textarea_create(lv_scr_act());lv_textarea_set_one_line(field,true);
    lv_obj_set_style_text_font(field,&names20,0);
    lv_obj_set_style_pad_all(field,6,0);
    lv_obj_set_size(field,260,41);lv_obj_align(field,LV_ALIGN_CENTER,0,-81);
    lv_textarea_set_max_length(field,255);
    lv_textarea_set_placeholder_text(field,op==WRITE_TAGS?tag_names[tag_index]:"Name");
    lv_textarea_set_text(field,namebuf);lv_textarea_set_cursor_pos(field,LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_state(field,LV_STATE_FOCUSED);
    const char *p=layouts[layout];
    if(op==WRITE_TAGS&&layout==2)p="1234567890-_.,()[]+!/@%&=:'?";
    for(int i=0;*p&&i<28;i++){
        char key[3]={0};key[0]=*p++;
        if((unsigned char)key[0]>=192)key[1]=*p++;
        item(key,(i%7-3)*40,-37+38*(i/7),37,35,KEY+i,PANEL,false);
    }
    const char *mode[]={"ABC","123","אבג","abc"};
    item(mode[layout],-93,114,59,36,MODE,GOLD,true);
    item("Space",-21,114,78,36,SPACE,PANEL,true);
    item(LV_SYMBOL_BACKSPACE,55,114,62,36,ERASE,PANEL,false);
    item("Clear",0,151,92,31,CLEAR,PANEL,true);
}
static void tag_editor(void){
    bool changed=tags_changed(&tags);
    item(changed?"Cancel":"Back",-53,-129,95,42,BACK,PANEL,false);
    if(changed)item("Save",53,-129,95,42,SAVE_TAGS,MINT,false);
    else item("MP3 tags",53,-129,95,0,0,MINT,true);
    title(leaf(source),-91);
    for(int row=0;row<4;row++){
        int i=4*tag_page+row;
        TagField *f=&tags.fields[i];
        const char *value=f->locked?"Read-only":*f->value?f->value:"Tap to add";
        lv_obj_t *l=item(value,0,-52+45*row,276,41,TAG_ROW+i,PANEL,true);
        lv_obj_set_width(l,151);lv_obj_align(l,LV_ALIGN_RIGHT_MID,-10,0);
        lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
        lv_obj_t *name=lv_label_create(lv_obj_get_parent(l));
        lv_obj_set_style_text_font(name,&names14,0);
        lv_obj_set_style_text_color(name,lv_color_hex(tag_changed(f)?GOLD:MINT),0);
        lv_label_set_text(name,tag_names[i]);lv_obj_align(name,LV_ALIGN_LEFT_MID,11,0);
    }
    char page[32];snprintf(page,sizeof page,"ID3v2.%d  %d/2",tags.version,tag_page+1);
    pages(tag_page>0,tag_page==0,125,page);
}
static void reader(void){
    back();title(leaf(source),-91);
    char buf[CHUNK+5],number[64];bool more=false;
    int err=text_chunk(buf,CHUNK,position,&more);
    lv_obj_t *panel=lv_obj_create(lv_scr_act());
    lv_obj_set_size(panel,269,180);lv_obj_align(panel,LV_ALIGN_CENTER,0,15);
    lv_obj_set_style_pad_all(panel,10,0);
    lv_obj_set_style_border_width(panel,0,0);
    lv_obj_set_style_bg_color(panel,lv_color_hex(PANEL),0);
    lv_obj_set_scroll_dir(panel,LV_DIR_VER);
    lv_obj_t *l=lv_label_create(panel);
    lv_obj_set_style_text_font(l,&names14,0);
    lv_obj_set_style_text_color(l,lv_color_hex(WHITE),0);
    lv_obj_set_style_base_dir(l,LV_BASE_DIR_AUTO,0);
    lv_obj_set_width(l,240);lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);
    lv_label_set_text(l,err?"Cannot display as UTF-8 text.":buf);
    snprintf(number,sizeof number,"Part %u",(unsigned)(position/CHUNK+1));
    pages(position>0,!err&&more,132,number);
}
static void draw(void){
    dirty=false;lv_obj_clean(lv_scr_act());
    char info[128];
    switch(screen){
    case HOME:home();break;
    case TOOLS:{
        back();title(system_mode?"System files (RO)":"Folder tools",-86);
        struct statvfs v;
        if(!system_mode&&!statvfs(list.dir,&v)){
            snprintf(info,sizeof info,"%u items   %llu MiB free",(unsigned)list.count,
                (unsigned long long)v.f_bavail*v.f_frsize/1048576);
            item(info,0,-55,275,0,0,WHITE,true);
        }else item(system_mode?"Read-only": "Choose storage",0,-55,248,0,0,GOLD,true);
        item("TF card",-65,-9,126,48,ROOT_BTN,MINT,false);
        item("System /",65,-9,126,48,SYSTEM_BTN,PANEL,false);
        item("/usr/data",-65,45,126,48,DATA_BTN,PANEL,false);
        item("Refresh",65,45,126,48,REFRESH,PANEL,false);
        if(!system_mode)item("+ New folder",0,99,204,46,MKDIR,PANEL,false);
        else if(system_copyable(list.dir))item("Copy folder",0,99,204,46,COPY_CURRENT,MINT,false);
        if(*clip)item("Clear clipboard",0,144,166,36,CLEAR_CLIP,PANEL,true);
        break;}
    case ACTIONS:{
        Entry e=list.entries[selected];
        back();title(leaf(e.path),-85);
        struct stat st;
        if(!(system_mode&&S_ISLNK(e.mode))&&!lstat(e.path,&st)){
            struct tm when;localtime_r(&st.st_mtime,&when);
            char date[32];strftime(date,sizeof date,"%Y-%m-%d  %H:%M",&when);
            if(e.folder)snprintf(info,sizeof info,"Folder   %s",date);
            else snprintf(info,sizeof info,"%lld bytes   %s",(long long)st.st_size,date);
            item(info,0,-54,288,0,0,WHITE,true);
        }
        if(system_mode){
            if(S_ISLNK(e.mode)){
                char link[PATH_MAX];
                if(link_description(e.path,link,sizeof link))strcpy(link,"Link target unavailable");
                item("Symbolic link (RO)",0,-53,270,0,0,GOLD,true);
                item(link,0,-14,280,0,0,WHITE,true);
                item("Locate target",0,47,236,54,LINK_TARGET,PANEL,false);
            }else if(!e.folder&&!regular_entry(e)){
                item("Special entry (RO)",0,-12,272,0,0,GOLD,false);
                item("Metadata only",0,34,246,0,0,WHITE,true);
            }else{
                if(e.folder)item("Open folder",0,-9,242,54,ENTER,PANEL,false);
                else if(!kernel_path(e.path))item(image_file(leaf(e.path))?"View image":"View text",0,-9,242,54,
                    image_file(leaf(e.path))?VIEW_IMAGE:READ,PANEL,false);
                if(system_copyable(e.path))item("Copy to TF",0,59,244,56,COPY_BTN,MINT,false);
                else item("Copy not available",0,59,252,0,0,GOLD,true);
            }
            item("Read-only system files",0,118,225,0,0,GOLD,true);
            break;
        }
        if(!e.folder&&image_file(leaf(e.path)))
            item("View image",0,-9,242,54,VIEW_IMAGE,MINT,false);
        else if(!e.folder&&mp3_file(leaf(e.path)))
            item("Edit MP3 tags",0,-9,242,54,EDIT_TAGS,MINT,false);
        else item(e.folder?"Open folder":"View text",0,-9,242,54,e.folder?ENTER:READ,MINT,false);
        item("Copy",-64,47,124,53,COPY_BTN,PANEL,false);
        item("Move",64,47,124,53,MOVE_BTN,PANEL,false);
        item("Rename",-65,106,124,53,RENAME_BTN,PANEL,false);
        item("Delete",65,106,124,53,DELETE_BTN,RED,false);
        break;}
    case CONFIRM_DELETE:{
        Entry e=list.entries[selected];
        title(e.folder?"Delete folder?":"Delete file?",-99);
        item(leaf(e.path),0,-54,296,0,0,WHITE,false);
        item("This cannot be undone.",0,-15,284,0,0,GOLD,true);
        // A repeated tap in the same place as Delete on the menu cancels.
        item("Delete",0,35,188,56,DELETE_OK,RED,false);
        item("Cancel",0,101,194,56,BACK,MINT,false);
        break;}
    case EDIT:editor();break;
    case TAGS:tag_editor();break;
    case READER:reader();break;
    case LOADING:
        title("Opening image...",-24);
        item(leaf(source),0,20,284,0,0,WHITE,false);
        break;
    case VIEWER:{
        back();title(leaf(source),-92);
        lv_obj_t *image=lv_img_create(lv_scr_act());
        lv_img_set_src(image,&preview);
        lv_obj_align(image,LV_ALIGN_CENTER,0,24);
        item(dimensions,0,145,180,0,0,WHITE,true);
        break;}
    case BUSY:
        title(copy_operation()?"Copying...":op==WRITE_TAGS?"Saving tags...":"Saving...",-60);
        item(op==WRITE_TAGS?leaf(source):namebuf,0,-15,288,0,0,WHITE,false);
        if(copy_operation()||op==WRITE_TAGS){
            progress=item("0 MiB",0,28,240,0,0,GOLD,false);
            item("Cancel",0,89,160,48,CANCEL,PANEL,false);
        }
        break;
    case ALERT:{
        lv_obj_t *l=item(message,0,-18,277,0,0,GOLD,false);
        lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);
        item("OK",0,81,126,46,DISMISS,PANEL,false);break;}
    }
}
static void build_ui(void){
    names14=lv_font_montserrat_14;names14.fallback=&hebrew_14;
    names20=lv_font_montserrat_20;names20.fallback=&hebrew_20;
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(INK),0);
    lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
    strcpy(list.dir,ROOT);reload_mode(ROOT,NULL,false);draw();
}
static void check_exit_swipe(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    static ExitSwipe g;
    if(exit_swipe_feed(&g,driver,data,!running&&(screen==HOME||screen==TOOLS||screen==ACTIONS||screen==READER||screen==VIEWER)))done=1;
}
int main(void){
    signal(SIGTERM,quit);
    signal(SIGINT,quit);
    const char *touch_path=NULL;
    int result = -1;
    struct fb_var_screeninfo original;
    int framebuffer = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (framebuffer < 0) {
        perror("open /dev/fb0");
        return -1;
    }
    if (ioctl(framebuffer, FBIOGET_VSCREENINFO, &original) < 0) {
        perror("FBIOGET_VSCREENINFO");
        close(framebuffer);
        return -1;
    }
    if (original.xres != SCREEN_SIZE || original.yres != SCREEN_SIZE ||
        original.bits_per_pixel != 32 || original.yres_virtual < 2 * SCREEN_SIZE) {
        fprintf(stderr, "Expected a 360x360 32-bit framebuffer with two pages\n");
        close(framebuffer);
        return -1;
    }
    if (!open_touch(touch_path)) {
        fprintf(stderr, "Cannot open touch device: %s\n", touch_path ? touch_path : TOUCH_NAME);
        close(framebuffer);
        return -1;
    }

    lv_init();
    fbdev_init();
    if (!fbdev_is_ready()) {
        fprintf(stderr, "Framebuffer page flipping is unavailable\n");
        goto cleanup;
    }

    lv_disp_draw_buf_t buffer;
    lv_disp_draw_buf_init(&buffer, pixels, NULL, SCREEN_SIZE * SCREEN_SIZE);
    lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.draw_buf = &buffer;
    display.flush_cb = fbdev_flush;
    display.hor_res = SCREEN_SIZE;
    display.ver_res = SCREEN_SIZE;
    display.rotated = LV_DISP_ROT_180;
    display.sw_rotate = 1;
    if (!lv_disp_drv_register(&display))
        goto cleanup;

    lv_indev_drv_t touch;
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = read_touch;
    if (!lv_indev_drv_register(&touch))
        goto cleanup;

    build_ui();
    uint32_t previous=monotonic_ms();
    while(!done && fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);previous=now;
        poll_job();
        if(dirty)draw();
        lv_timer_handler();usleep(5000);
    }
    result=0;
cleanup:
    if(running){atomic_store(&cancel_copy,true);pthread_join(task,NULL);}
    release(&list);
    evdev_close();fbdev_exit();
    ioctl(framebuffer,FBIOPAN_DISPLAY,&original);
    close(framebuffer);return result;
}
