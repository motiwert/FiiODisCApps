#include "music.h"
#include "radio_ui.h"
#include "audio_out.h"
#include "disc_hw.h"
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
#include "browser.h"
#include "drag.h"
#include "swipe_deck.h"
static Listing files,browse;
static size_t offset,index_now;
static bool all;
static lv_obj_t *panel_parent,*visual_deck;
static lv_obj_t *player,*picker,*rows[5],*folder,*page_label,*filter;
static int volume=4;
static disc_hw_audio *dac;
static lv_obj_t *track,*state,*play,*vol;
static const char *error;
static int bt_volume=4;
static bool auto_next,track_pending;
static lv_obj_t *auto_label;
enum { AUTO_NEXT, BT, PREV, NEXT, PLAY, QUIETER, LOUDER, MODE_PICK, MODE_PLASMA, MODE_SPECTROGRAM, MODE_SPECTRUM, MODE_SCOPE, MODE_BACK, HIDE, OPEN, CANCEL, PARENT, FILTER, LEFT, RIGHT, ROW };

static lv_obj_t *buttons[ROW+5],*icons[5];
static void enable(int id,bool active){
    if(active) lv_obj_clear_state(buttons[id],LV_STATE_DISABLED);
    else lv_obj_add_state(buttons[id],LV_STATE_DISABLED);
}
#include "plasma.h"
#include "visualizer.h"
static Globe globe;
static Visualizer visualizer;
static VisSnapshot snapshot;
static enum VisualMode visual_mode=PLASMA_MODE;
static lv_obj_t *mode_screen,*mode_button,*mode_title,*mode_hint;
static bool visual_redraw=true;
static music_status last_visual_status=MUSIC_STOPPED;
static lv_obj_t *surface;
static bool held,dragged,visible=true;
static lv_point_t point,origin;
static uint32_t start_touch,activity,last_frame;
static void controls(bool show){
    visible=show;
    if(show&&visual_deck)swipe_go(visual_deck,0);
    activity=lv_tick_get();
    for(unsigned i=0;i<lv_obj_get_child_cnt(player);i++){
        lv_obj_t *obj=lv_obj_get_child(player,i);
        if(obj==surface) continue;
        if(show) lv_obj_clear_flag(obj,LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(obj,LV_OBJ_FLAG_HIDDEN);
    }
    if(!show&&visual_mode!=PLASMA_MODE){lv_obj_clear_flag(mode_title,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(mode_hint,LV_OBJ_FLAG_HIDDEN);}
    else {lv_obj_add_flag(mode_title,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(mode_hint,LV_OBJ_FLAG_HIDDEN);}
}
static void interact(lv_event_t *ev){
    lv_event_code_t code=lv_event_get_code(ev);
    if(code==LV_EVENT_PRESSED){
        held=true; dragged=false;
        start_touch=lv_tick_get();
        lv_indev_get_point(lv_indev_get_act(),&origin);
        point=origin;
    }else if(code==LV_EVENT_PRESSING){
        lv_indev_get_point(lv_indev_get_act(),&point);
        if(abs(point.x-origin.x)+abs(point.y-origin.y)>10 || lv_tick_elaps(start_touch)>220){
            if(!dragged) controls(false);
            dragged=true;
        }
    }else if(code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST){
        if(held && !dragged && code==LV_EVENT_RELEASED) controls(!visible);
        held=false;
    }
}
static void animate(music_status st){
    if(lv_scr_act()!=player)return;
    if(st==MUSIC_PLAYING && visible && !held && lv_tick_elaps(activity)>3400 &&
       lv_disp_get_inactive_time(NULL)>800)
        controls(false);
    if(lv_tick_elaps(last_frame)<40)return;
    last_frame=lv_tick_get();
    unsigned energy=music_energy();
    if(visual_mode==PLASMA_MODE){
        draw_globe(&globe,energy,held,point.x,point.y);
    }else{
        bool active=st==MUSIC_PLAYING;
        if(last_visual_status!=st){
            if(st==MUSIC_OPENING||st==MUSIC_STOPPED){vis_reset(&visualizer);snapshot.count=0;}
            visual_redraw=true;
        }
        if(active&&music_visual_snapshot(&snapshot)&&vis_analyze(&visualizer,&snapshot,visual_mode))visual_redraw=true;
        if(!visual_redraw){last_visual_status=st;return;}
        draw_visual(&visualizer,frame,&snapshot,visual_mode,active&&visualizer.have_frame);
        visual_redraw=false;
    }
    last_visual_status=st;
    lv_obj_invalidate(surface);
}

static size_t neighbor(int direction){
    if(!files.count||index_now>=files.count)return SIZE_MAX;
    if(direction>0){
        for(size_t i=index_now+1;i<files.count;i++)
            if(!files.entries[i].folder&&common_audio(files.entries[i].path))return i;
    }else{
        for(size_t i=index_now;i>files.first;){
            --i;if(!files.entries[i].folder&&common_audio(files.entries[i].path))return i;
        }
    }
    return SIZE_MAX;
}
static void refresh(void){
    lv_label_set_text(auto_label,auto_next?"Auto next: ON":"Auto next: OFF");
    lv_obj_set_style_bg_color(buttons[AUTO_NEXT],lv_color_hex(auto_next?0x14635d:0x233147),0);
    enable(PLAY,files.count>0);
    lv_obj_set_style_bg_color(buttons[OPEN],lv_color_hex(files.count?0x1e2b3e:0x65efca),0);
    lv_obj_set_style_text_color(lv_obj_get_child(buttons[OPEN],0),lv_color_hex(files.count?0x76f4d1:0x081721),0);
    bool wireless=audio_out_bluetooth_active();
    int level=wireless?bt_volume:volume;
    lv_obj_set_style_bg_color(buttons[BT],lv_color_hex(wireless?0x126bc9:0x233147),0);
    enable(QUIETER,level>0); enable(LOUDER,level<10);
    enable(PREV,files.count>0); enable(NEXT,neighbor(1)!=SIZE_MAX);
    static const char *states[]={"Ready","Opening","Drag for light  /  Tap for controls","Finished","Decoder unavailable","Unsupported or unreadable","Output error","Paused"};
    music_status st=music_get_status();
    lv_label_set_text(state,error ? error : !files.count ? "Open music to start" :
        st==MUSIC_PLAYING&&visual_mode!=PLASMA_MODE ? "Tap view to hide controls" : states[st]);
    lv_label_set_text(play,st==MUSIC_PLAYING||st==MUSIC_OPENING?LV_SYMBOL_PAUSE " Pause":LV_SYMBOL_PLAY "  Play");
    lv_label_set_text_fmt(vol,wireless?LV_SYMBOL_BLUETOOTH " %d":LV_SYMBOL_VOLUME_MID "  %d",level);
    if(files.count && strcmp(lv_label_get_text(track),leaf(files.entries[index_now].path)))
        lv_label_set_text(track,leaf(files.entries[index_now].path));
}

static void stop_track(void){track_pending=false;music_stop();}
static void start_track(void){
    track_pending=false;error=NULL;
    if(!files.count||index_now>=files.count)return;
    if(audio_out_bluetooth_active()){
        if(music_play(NULL,files.entries[index_now].path))error="BT start failed";
        else track_pending=true;
    }else if(!dac&&disc_hw_audio_open(&dac,44100)!=0){
        dac=NULL;error="DAC unavailable";
    }else if(music_play(dac,files.entries[index_now].path))error="Start failed";
    else track_pending=true;
}
// A completion latch is armed only by a successful playback request. Even
// a track that finishes between two UI ticks is handled once; Stop, errors
// and exports never trigger the next track.
static bool advance_on_finish(void){
    if(!track_pending)return false;
    music_status st=music_get_status();
    if(st==MUSIC_OPENING||st==MUSIC_PLAYING||st==MUSIC_PAUSED)return false;
    track_pending=false;
    if(st!=MUSIC_FINISHED||!auto_next)return false;
    size_t next=neighbor(1);
    if(next!=SIZE_MAX){
        index_now=next;
        start_track();
        refresh();
        return true;
    }
    return false;
}

static void show_page(void){
    if(offset>(size_t)limit())offset=limit();
    place_rows();
    lv_label_set_text(folder,!browse.dir[0] || !strcmp(browse.dir,ROOT)?"TF card":leaf(browse.dir));
    enable(LEFT,offset>0); enable(RIGHT,offset+4<browse.count);
    enable(PARENT,strlen(browse.dir)>strlen(ROOT));
    lv_label_set_text(filter,all?"Audio only":"Show all");
    lv_label_set_text_fmt(page_label,"%d-%d / %d",(int)offset+1,(int)(offset+4<browse.count?offset+4:browse.count),(int)browse.count);
    for(int i=0;i<5;i++){
        lv_obj_t *button=lv_obj_get_parent(rows[i]);
        if(offset+i>=browse.count){
            lv_obj_add_flag(button,LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        Entry e=browse.entries[offset+i];
        lv_obj_clear_flag(button,LV_OBJ_FLAG_HIDDEN);
        bool selected=files.count && !strcmp(e.path,files.entries[index_now].path);
        lv_label_set_text(icons[i],e.folder?LV_SYMBOL_DIRECTORY:selected?LV_SYMBOL_OK:LV_SYMBOL_AUDIO);
        lv_obj_set_style_text_color(icons[i],lv_color_hex(e.folder?0xffc276:0x62efcf),0);
        lv_obj_set_style_bg_color(button,lv_color_hex(selected?0x12463f:0x1b283a),0);
        lv_label_set_text(rows[i],leaf(e.path));
    }
    if(!browse.count) lv_label_set_text(page_label,"Empty");
}
static void navigate(const char *dir,bool mode){
    if(!scan(&browse,dir,mode)){
        lv_label_set_text(folder,"Cannot read folder");
        return;
    }
    all=mode;
    offset=0;
    if(files.count && !strcmp(browse.dir,files.dir)){
        for(size_t n=browse.first;n<browse.count;n++)
            if(!strcmp(browse.entries[n].path,files.entries[index_now].path)) { offset=n/4*4; break; }
    }
    show_page();
}
static bool choose(int id){
    if(id==OPEN){
        lv_scr_load(picker);
        navigate(browse.dir[0]?browse.dir:files.dir[0]?files.dir:ROOT,all);
    }else if(id==CANCEL) lv_scr_load(player);
    else if(id==PARENT){
        if(strlen(browse.dir)>strlen(ROOT)){
            char path[PATH_MAX];
            strcpy(path,browse.dir);
            *strrchr(path,'/')=0;
            navigate(path,all);
        }
    }else if(id==FILTER) navigate(browse.dir[0]?browse.dir:ROOT,!all);
    else if(id==LEFT || id==RIGHT){
        if(id==LEFT) offset=offset>4?offset-4:0;
        if(id==RIGHT && offset+4<browse.count) offset+=4;
        show_page();
    }else{
        size_t n=offset+id-ROW;
        if(n>=browse.count) return false;
        Entry e=browse.entries[n];
        if(e.folder) navigate(e.path,all);
        else{
            stop_track();
            release(&files);
            files=browse;
            browse=(Listing){0};
            index_now=n;
            lv_scr_load(player);
            return true;
        }
    }
    return false;
}

static void clicked(lv_event_t *ev){
    activity=lv_tick_get();
    int id=(intptr_t)lv_event_get_user_data(ev);
    static const unsigned levels[]={255,100,92,84,76,68,60,52,44,36,28};
    if(id>=ROW && dragging)return;
    if(id==PLAY && !files.count) return;
    if(id>=OPEN){
        if(!choose(id)) return;
        id=PLAY;
    }
    switch(id){
    case MODE_PICK:
        for(int m=0;m<VIS_MODE_COUNT;++m)
            lv_obj_set_style_bg_color(buttons[MODE_PLASMA+m],lv_color_hex(m==(int)visual_mode?0x14635d:0x233147),0);
        lv_scr_load(mode_screen);return;
    case HIDE: controls(false);return;
    case MODE_BACK:
        lv_scr_load(player);controls(true);return;
    case MODE_PLASMA: case MODE_SPECTROGRAM: case MODE_SPECTRUM: case MODE_SCOPE:
        visual_mode=(enum VisualMode)(id-MODE_PLASMA);
        vis_reset(&visualizer);visual_redraw=true;
        lv_label_set_text_fmt(mode_button,"%s  " LV_SYMBOL_DOWN,mode_name[visual_mode]);
        lv_label_set_text(mode_title,mode_name[visual_mode]);
        lv_scr_load(player);controls(false);refresh();animate(music_get_status());return;
    case BT:
        stop_track();
        error=NULL;
        radio_ui_open(player,&names20,true);
        break;
    case AUTO_NEXT: auto_next=!auto_next;break;
    case PREV: case NEXT: {
        if(!files.count)break;
        music_status st=music_get_status();
        bool running=st==MUSIC_OPENING||st==MUSIC_PLAYING;
        size_t target=index_now;
        if(id==NEXT){
            target=neighbor(1);
            if(target==SIZE_MAX)break;
        }else if(music_at_beginning()){
            size_t previous=neighbor(-1);
            if(previous!=SIZE_MAX)target=previous;
        }
        stop_track();
        error=NULL;index_now=target;
        if(running)start_track();
        break;
    }
    case PLAY:
        if(!files.count)break;
        if(music_get_status()==MUSIC_PLAYING||music_get_status()==MUSIC_OPENING)music_pause(true);
        else if(music_get_status()==MUSIC_PAUSED)music_pause(false);
        else start_track();
        break;
    case QUIETER: case LOUDER:
        if(music_get_status()==MUSIC_OPENING) break;
        if(audio_out_bluetooth_active()){
            if(id==QUIETER && bt_volume>0) bt_volume--;
            if(id==LOUDER && bt_volume<10) bt_volume++;
            audio_out_bt_level(bt_volume);
            break;
        }
        if(id==QUIETER && volume>0) volume--;
        if(id==LOUDER && volume<10) volume++;
        music_set_attenuation(levels[volume]);
        if(dac && disc_hw_audio_set_attenuation(dac,levels[volume],levels[volume]))
            error="Volume error";
        break;
    }
    refresh();
}

static lv_obj_t *item(const char *caption,int x,int y,int w,int h,int id){
    lv_obj_t *parent=panel_parent?panel_parent:lv_scr_act();
    if(id>=0){
        parent=lv_btn_create(parent);
        buttons[id]=parent;
        lv_obj_set_size(parent,w,h);
        lv_obj_align(parent,LV_ALIGN_CENTER,x,y);
        unsigned bg=id==PLAY?0x65efca:0x201c3e;
        lv_obj_set_style_radius(parent,id>=ROW?14:h/2,0);
        lv_obj_set_style_bg_color(parent,lv_color_hex(bg),0);
        lv_obj_set_style_bg_color(parent,lv_color_hex(0x46627a),LV_STATE_PRESSED);
        lv_obj_set_style_opa(parent,LV_OPA_60,LV_STATE_DISABLED);
        lv_obj_set_style_shadow_width(parent,0,0);
        lv_obj_set_style_pad_all(parent,0,0);
        lv_obj_add_event_cb(parent,clicked,LV_EVENT_CLICKED,(void *)(intptr_t)id);
    }
    lv_obj_t *l=lv_label_create(parent);
    lv_label_set_text(l,caption);
    lv_obj_set_style_text_font(l,h==14||id==FILTER?&lv_font_montserrat_14:&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(l,lv_color_hex(id==PLAY?0x081721:0xf9f5ff),0);
    if(id<0 && (parent==player||panel_parent)){
        lv_obj_set_style_bg_color(l,lv_color_hex(0x090424),0);
        lv_obj_set_style_bg_opa(l,LV_OPA_90,0);
        lv_obj_set_style_radius(l,12,0);
        lv_obj_set_style_pad_hor(l,8,0);
        lv_obj_set_style_pad_ver(l,3,0);
    }
    lv_obj_align(l,LV_ALIGN_CENTER,id>=0?0:x,id>=0?0:y);
    return l;
}

static void build_ui(void){
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(0x0b1220),0);
    lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
    player=lv_scr_act();
    init_globe();vis_init(&visualizer);vis_reset(&visualizer);
    surface=lv_canvas_create(player);
    lv_canvas_set_buffer(surface,frame,W,W,LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(surface);
    lv_obj_add_flag(surface,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_flag(surface,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(surface,interact,LV_EVENT_ALL,NULL);
    draw_globe(&globe,0,0,0,0);
    mode_title=lv_label_create(surface);
    lv_obj_set_style_text_font(mode_title,&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(mode_title,lv_color_hex(0x5de5d0),0);
    lv_obj_align(mode_title,LV_ALIGN_TOP_MID,0,35);
    lv_label_set_text(mode_title,mode_name[visual_mode]);
    lv_obj_add_flag(mode_title,LV_OBJ_FLAG_HIDDEN);
    mode_hint=lv_label_create(surface);
    lv_obj_set_style_text_font(mode_hint,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(mode_hint,lv_color_hex(0xa4b5ca),0);
    lv_label_set_text(mode_hint,"Tap for controls");
    lv_obj_align(mode_hint,LV_ALIGN_BOTTOM_MID,0,-26);
    lv_obj_add_flag(mode_hint,LV_OBJ_FLAG_HIDDEN);
    visual_deck=swipe_deck(player);
    lv_obj_set_style_bg_color(visual_deck,lv_color_hex(0x090f1c),0);
    lv_obj_set_style_bg_opa(visual_deck,LV_OPA_90,0);
    panel_parent=swipe_panel(visual_deck,0);
    track=item("Visualizations",0,-128,0,20,-1);
    names14=lv_font_montserrat_14; names14.fallback=&hebrew_14;
    names20=lv_font_montserrat_20; names20.fallback=&hebrew_20;
    filename_style(track,&names20);lv_obj_set_width(track,248);
    lv_label_set_long_mode(track,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(track,LV_TEXT_ALIGN_CENTER,0);
    item("Open music",0,-78,224,58,OPEN);
    mode_button=item("Plasma  " LV_SYMBOL_DOWN,0,-12,256,57,MODE_PICK);
    item(LV_SYMBOL_PREV,-105,54,66,60,PREV);
    play=item("Play",0,54,132,60,PLAY);
    item(LV_SYMBOL_NEXT,105,54,66,60,NEXT);
    item("Show visual",0,106,174,48,HIDE);
    swipe_hint(panel_parent,"Up: audio / Right: exit",0xa4b5ca);
    panel_parent=swipe_panel(visual_deck,1);
    item("Audio output",0,-128,0,20,-1);
    item("Bluetooth",0,-67,222,58,BT);
    item(LV_SYMBOL_MINUS,-105,2,66,62,QUIETER);
    vol=item("",0,2,0,20,-1);
    item(LV_SYMBOL_PLUS,105,2,66,62,LOUDER);
    auto_label=item("Auto next: OFF",0,72,224,55,AUTO_NEXT);
    state=item("",0,113,0,14,-1);
    swipe_hint(panel_parent,"Down: play / Right: exit",0xa4b5ca);
    panel_parent=NULL;
    swipe_go(visual_deck,0);
    picker=lv_obj_create(NULL);
    lv_scr_load(picker);
    lv_obj_clear_flag(picker,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(picker,lv_color_hex(0x0b1220),0);
    item(LV_SYMBOL_LEFT " Back",-46,-132,100,44,CANCEL);
    item(LV_SYMBOL_UP " Up",54,-132,84,44,PARENT);
    folder=item("TF card",0,-96,0,14,-1);
    filename_style(folder,&names14);
    lv_obj_set_width(folder,250);
    lv_label_set_long_mode(folder,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(folder,LV_TEXT_ALIGN_CENTER,0);
    begin_list(6,46,&offset,&browse.count,show_page);
    for(int i=0;i<5;i++){
        rows[i]=item("",0,-62+45*i,292,44,ROW+i);
        attach_row(buttons[ROW+i],i,0,0);
        icons[i]=lv_label_create(buttons[ROW+i]);
        lv_obj_set_style_text_font(icons[i],&lv_font_montserrat_20,0);
        lv_obj_align(icons[i],LV_ALIGN_LEFT_MID,13,0);
        lv_obj_align(rows[i],LV_ALIGN_LEFT_MID,46,0);
        filename_style(rows[i],&names20);
        lv_obj_set_width(rows[i],234);
        lv_label_set_long_mode(rows[i],LV_LABEL_LONG_SCROLL_CIRCULAR);
    }
    item(LV_SYMBOL_LEFT,-88,119,54,44,LEFT);
    item(LV_SYMBOL_RIGHT,88,119,54,44,RIGHT);
    page_label=item("",0,105,0,14,-1);
    filter=item("Show all",0,139,114,42,FILTER);
    show_page();
    mode_screen=lv_obj_create(NULL);
    lv_scr_load(mode_screen);
    lv_obj_clear_flag(mode_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(mode_screen,lv_color_hex(0x090f1c),0);
    item("Back",0,-132,116,45,MODE_BACK);
    lv_obj_t *heading=item("Visualizations",0,-91,0,20,-1);
    lv_obj_set_style_text_color(heading,lv_color_hex(0x65efca),0);
    for(int m=0;m<VIS_MODE_COUNT;++m)item(mode_name[m],0,-43+m*55,246,51,MODE_PLASMA+m);
    lv_scr_load(player);
    refresh();
}

static void check_exit_swipe(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    static ExitSwipe g;
    if(exit_swipe_feed(&g,driver,data,player&&((lv_scr_act()==player&&visible)||lv_scr_act()==picker||lv_scr_act()==mode_screen)))done=1;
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

    music_set_attenuation(76);
    build_ui();
    radio_restore(&bt_volume);
    unsigned route=audio_out_route_version();
    music_status last=MUSIC_STOPPED;
    uint32_t previous=monotonic_ms();
    while(!done && fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);
        previous=now;
        radio_ui_poll();
        unsigned current=audio_out_route_version();
        if(current!=route){
            route=current;
            stop_track();
            refresh();
        }
        advance_on_finish();
        music_status st=music_get_status();
        if(last!=st){last=st;if(st!=MUSIC_OPENING&&st!=MUSIC_PLAYING)controls(true);refresh();}
        animate(st);
        lv_timer_handler();
        usleep(5000);
    }
    result=0;
cleanup:
    stop_track();
    radio_ui_close();
    if(dac) disc_hw_audio_close(dac);
    release(&files); release(&browse);
    evdev_close();
    fbdev_exit();
    ioctl(framebuffer,FBIOPAN_DISPLAY,&original);
    close(framebuffer);
    return result;
}
