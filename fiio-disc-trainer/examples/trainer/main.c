#include "music.h"
#include "trainer_limits.h"
#include "export_hq.h"
#include "key_detect.h"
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
static lv_obj_t *panel_parent,*trainer_deck;
static lv_obj_t *player,*picker,*seek_screen,*seek_slider,*seek_track,*seek_time,*seek_state,*seek_play,*export_screen,*export_name,*export_detail,*export_progress_label,*export_start_label,*export_back_label,*rows[5],*folder,*page_label,*filter;
static int speed=100, pitch, fine, volume=4;
static disc_hw_audio *dac;
static lv_obj_t *track,*value,*tempo_label,*state,*play,*vol,*key_label,*pitch_key_label,*fine_key_label,*fine_label;
static const char *error;
static int bt_volume=4;
static bool auto_next,track_pending;
static lv_obj_t *auto_label;
static bool exporting_started,seek_dragging;
static unsigned seek_preview,seek_last_position=UINT_MAX,seek_last_duration=UINT_MAX;
static int shown_export_status=-1,shown_export_stage=-1;
static unsigned shown_export_value;
static char export_path[PATH_MAX];
enum { AUTO_NEXT, BT, PREV, NEXT, DOWN, RESET, UP, PLAY, QUIETER, LOUDER, SLOW, NORMAL, FAST, FINE_DOWN, FINE_RESET, FINE_UP, SAVE, EXPORT_START, EXPORT_BACK, SEEK_BACK, SEEK_PLAY, SEEK_MINUS, SEEK_PLUS, OPEN, CANCEL, PARENT, FILTER, LEFT, RIGHT, ROW };

static lv_obj_t *buttons[ROW+5],*icons[5];
static void enable(int id,bool active){
    if(active) lv_obj_clear_state(buttons[id],LV_STATE_DISABLED);
    else lv_obj_add_state(buttons[id],LV_STATE_DISABLED);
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
static void format_time(char *out,size_t n,unsigned ms){
    unsigned sec=ms/1000;
    if(sec>=3600)snprintf(out,n,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);
    else snprintf(out,n,"%u:%02u",sec/60,sec%60);
}
static void refresh_seek(void){
    if(lv_scr_act()!=seek_screen)return;
    unsigned duration=music_duration_ms(),position=seek_dragging?seek_preview:music_position_ms();
    bool available=music_seek_available();
    if(duration&&position>duration)position=duration;
    if(!seek_dragging){
        /* 0..10000 avoids integer overflow in LVGL slider pixel arithmetic
         * even for multi-hour audio, while displaying time in milliseconds. */
        unsigned fraction=duration?(unsigned)((uint64_t)position*10000/duration):0;
        if(lv_slider_get_value(seek_slider)!=(int)fraction)lv_slider_set_value(seek_slider,fraction,LV_ANIM_OFF);
    }
    if(position/1000!=seek_last_position||duration!=seek_last_duration){
        char a[24],b[24];
        format_time(a,sizeof a,position);
        if(duration)format_time(b,sizeof b,duration);else strcpy(b,"--:--");
        lv_label_set_text_fmt(seek_time,"%s / %s",a,b);
        seek_last_position=position/1000;seek_last_duration=duration;
    }
    if(available)lv_obj_clear_state(seek_slider,LV_STATE_DISABLED);
    else lv_obj_add_state(seek_slider,LV_STATE_DISABLED);
    enable(SEEK_MINUS,available);enable(SEEK_PLUS,available);
    music_status st=music_get_status();
    enable(SEEK_PLAY,files.count>0);
    const char *message=music_seek_failed()?"Seek failed for this file":st==MUSIC_OPENING?"Opening track...":
        !available?(duration?"Seeking unavailable":"Duration unavailable"):
        st==MUSIC_PAUSED?"Paused":"Drag to seek";
    if(strcmp(lv_label_get_text(seek_state),message))lv_label_set_text(seek_state,message);
    const char *button=st==MUSIC_PLAYING||st==MUSIC_OPENING?LV_SYMBOL_PAUSE " Pause":LV_SYMBOL_PLAY " Play";
    if(strcmp(lv_label_get_text(seek_play),button))lv_label_set_text(seek_play,button);
    if(files.count&&strcmp(lv_label_get_text(seek_track),leaf(files.entries[index_now].path)))
        lv_label_set_text(seek_track,leaf(files.entries[index_now].path));
}
static void change_position(lv_event_t *ev){
    lv_event_code_t code=lv_event_get_code(ev);
    if(code==LV_EVENT_PRESSED){seek_dragging=music_seek_available();seek_preview=music_position_ms();}
    if(code==LV_EVENT_VALUE_CHANGED&&seek_dragging){
        seek_preview=(unsigned)((uint64_t)lv_slider_get_value(seek_slider)*music_duration_ms()/10000);
        refresh_seek();
    }
    if(code==LV_EVENT_RELEASED&&seek_dragging){
        unsigned position=(unsigned)((uint64_t)lv_slider_get_value(seek_slider)*music_duration_ms()/10000);
        seek_dragging=false;music_seek_ms(position);refresh_seek();
    }
    if(code==LV_EVENT_PRESS_LOST){seek_dragging=false;refresh_seek();}
}
static void close_seek(void){
    seek_dragging=false;lv_scr_load(player);refresh_seek();
}
static void open_seek(void){
    seek_dragging=false;seek_last_position=seek_last_duration=UINT_MAX;
    lv_scr_load(seek_screen);refresh_seek();
}
static void refresh(void){
    lv_label_set_text(auto_label,auto_next?"Auto next: ON":"Auto next: OFF");
    lv_obj_set_style_bg_color(buttons[AUTO_NEXT],lv_color_hex(auto_next?0x14635d:0x233147),0);
    enable(PLAY,files.count>0);
    enable(SAVE,files.count>0&&(pitch||fine||speed!=100));
    lv_obj_set_style_bg_color(buttons[OPEN],lv_color_hex(files.count?0x1e2b3e:0x65efca),0);
    lv_obj_set_style_text_color(lv_obj_get_child(buttons[OPEN],0),lv_color_hex(files.count?0x76f4d1:0x081721),0);
    enable(DOWN,pitch>TRAINER_PITCH_MIN); enable(UP,pitch<TRAINER_PITCH_MAX);
    enable(SLOW,speed>TRAINER_SPEED_MIN); enable(FAST,speed<TRAINER_SPEED_MAX);
    enable(FINE_DOWN,fine>TRAINER_FINE_MIN); enable(FINE_UP,fine<TRAINER_FINE_MAX);
    bool wireless=audio_out_bluetooth_active();
    int level=wireless?bt_volume:volume;
    lv_obj_set_style_bg_color(buttons[BT],lv_color_hex(wireless?0x126bc9:0x233147),0);
    enable(QUIETER,level>0); enable(LOUDER,level<10);
    enable(PREV,files.count>0); enable(NEXT,neighbor(1)!=SIZE_MAX);
    static const char *states[]={"Ready","Opening","Playing","Finished","Decoder unavailable","Unsupported or unreadable","Output error","Exporting","Saved","Export failed","Export cancelled","Paused"};
    music_status st=music_get_status();
    lv_label_set_text(state,error ? error : !files.count ? "Tap Open to choose a track" : states[st]);
    lv_label_set_text(play,st==MUSIC_PLAYING||st==MUSIC_OPENING?LV_SYMBOL_PAUSE " Pause":LV_SYMBOL_PLAY "  Play");
    static const char *names[]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
    int original=music_get_key();
    int current=key_transpose(original,pitch);
    char key_text[64];
    if(original>=0 && current>=0)
        snprintf(key_text,sizeof key_text,"Key: %s%s  >  %s%s",names[original%12],original>=12?"m":"",names[current%12],current>=12?"m":"");
    else snprintf(key_text,sizeof key_text,"%s",st==MUSIC_PLAYING?"Key: estimating...":"Key: --");
    if(original>=0&&fine){size_t len=strlen(key_text);snprintf(key_text+len,sizeof key_text-len," %+dc",fine);}
    lv_label_set_text(key_label,key_text);
    lv_label_set_text(pitch_key_label,key_text);
    lv_label_set_text(fine_key_label,key_text);
    lv_label_set_text_fmt(fine_label,fine>0?"+%d c":"%d c",fine);
    lv_label_set_text_fmt(value,pitch>0?" +%d":" %d",pitch);
    lv_label_set_text_fmt(tempo_label,"%d%%",speed);
    lv_label_set_text_fmt(vol,wireless?LV_SYMBOL_BLUETOOTH " %d":LV_SYMBOL_VOLUME_MID "  %d",level);
    if(files.count && strcmp(lv_label_get_text(track),leaf(files.entries[index_now].path)))
        lv_label_set_text(track,leaf(files.entries[index_now].path));
    refresh_seek();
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
    if(st!=MUSIC_FINISHED||!auto_next||lv_scr_act()==export_screen)return false;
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
            music_clear_key();
            files=browse;
            browse=(Listing){0};
            index_now=n;
            lv_scr_load(player);
            return true;
        }
    }
    return false;
}

static void refresh_export(void){
    if(lv_scr_act()!=export_screen)return;
    music_status st=music_get_status();
    if(!exporting_started){
        lv_label_set_text(export_progress_label,"High quality MP3");
        lv_label_set_text(export_start_label,"Save");
        lv_label_set_text(export_back_label,"Back");
        enable(EXPORT_START,true);
        shown_export_status=shown_export_stage=-1;
        return;
    }
    int stage;unsigned value;music_export_progress(&stage,&value);
    if(shown_export_status==(int)st&&shown_export_stage==stage&&shown_export_value==value)return;
    shown_export_status=st;shown_export_stage=stage;shown_export_value=value;
    if(st==MUSIC_EXPORTING){
        if(stage==HQ_ENCODE)lv_label_set_text_fmt(export_progress_label,"Encoding: %u%%",value);
        else lv_label_set_text_fmt(export_progress_label,"Rendering: %u:%02u",value/60,value%60);
        lv_label_set_text(export_start_label,"Working...");
        if(strcmp(lv_label_get_text(export_back_label),"Cancelling..."))lv_label_set_text(export_back_label,"Cancel");
    }else{
        static const char *errs[]={"Saved","Cancelled","File already exists","Card write failed","Decoder failed","Unsupported sample rate","MP3 encoder unavailable","Not enough memory","Invalid settings","HQ engine unavailable"};
        int code=music_export_result();
        lv_label_set_text(export_progress_label,st==MUSIC_EXPORTED?"Saved successfully":st==MUSIC_EXPORT_CANCELLED?"Cancelled - original kept":code>=0&&code<10?errs[code]:"Export failed");
        lv_label_set_text(export_start_label,st==MUSIC_EXPORTED?"Saved":"Finished");
        lv_label_set_text(export_back_label,"Done");
    }
    enable(EXPORT_START,false);
}
static void clicked(lv_event_t *ev){
    int id=(intptr_t)lv_event_get_user_data(ev);
    static const unsigned levels[]={255,100,92,84,76,68,60,52,44,36,28};
    if(id>=ROW && dragging)return;
    if(id==PLAY && !files.count) return;
    if(id==SAVE){
        if(!files.count||(!pitch&&!fine&&speed==100))return;
        if(hq_export_path(files.entries[index_now].path,pitch*100+fine,speed,export_path,sizeof export_path)!=HQ_OK){error="Name too long";refresh();return;}
        exporting_started=false;
        const char *basename=strrchr(export_path,'/');lv_label_set_text(export_name,basename?basename+1:export_path);
        lv_label_set_text_fmt(export_detail,"Pitch %+d st %+d c | %d%%",pitch,fine,speed);
        lv_scr_load(export_screen);refresh_export();return;
    }
    if(id==EXPORT_START){
        if(!exporting_started&&files.count){
            exporting_started=true;error=NULL;track_pending=false;
            if(music_export(files.entries[index_now].path,pitch*100+fine,speed))error="Export start failed";
            refresh_export();
        }
        return;
    }
    if(id==EXPORT_BACK){
        if(exporting_started&&music_get_status()==MUSIC_EXPORTING){music_cancel_export();lv_label_set_text(export_back_label,"Cancelling...");return;}
        lv_scr_load(player);refresh();return;
    }
    if(id==SEEK_BACK){close_seek();refresh();return;}
    if(id==SEEK_MINUS||id==SEEK_PLUS){
        unsigned pos=music_position_ms();
        unsigned target=id==SEEK_MINUS?(pos>=10000?pos-10000:0):pos+10000;
        music_seek_ms(target);refresh_seek();return;
    }
    if(id==SEEK_PLAY)id=PLAY;
    if(id>=OPEN){
        if(!choose(id)) return;
        id=PLAY;
    }
    switch(id){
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
        if(target!=index_now)music_clear_key();
        error=NULL;index_now=target;
        if(running)start_track();
        break;
    }
    case DOWN: case RESET: case UP:
        if(id==RESET) pitch=0;
        if(id==DOWN && pitch>TRAINER_PITCH_MIN) pitch--;
        if(id==UP && pitch<TRAINER_PITCH_MAX) pitch++;
        set_pitch(pitch);
        break;
    case FINE_DOWN: case FINE_RESET: case FINE_UP:
        if(id==FINE_RESET)fine=0;
        if(id==FINE_DOWN&&fine>TRAINER_FINE_MIN)fine--;
        if(id==FINE_UP&&fine<TRAINER_FINE_MAX)fine++;
        set_fine_pitch(fine);
        break;
    case SLOW: case NORMAL: case FAST:
        if(id==NORMAL) speed=100;
        if(id==SLOW && speed>TRAINER_SPEED_MIN) speed-=TRAINER_SPEED_STEP;
        if(id==FAST && speed<TRAINER_SPEED_MAX) speed+=TRAINER_SPEED_STEP;
        set_speed(speed);
        break;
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
        bool pitch_row=id==DOWN||id==UP||id==RESET||id==FINE_DOWN||id==FINE_UP||id==FINE_RESET;
        bool speed_row=id==SLOW||id==FAST||id==NORMAL;
        unsigned bg=id==PLAY?0x65efca:pitch_row?0x133c3b:speed_row?0x352e50:0x1e2b3e;
        lv_obj_set_style_radius(parent,id>=ROW?14:h/2,0);
        lv_obj_set_style_bg_color(parent,lv_color_hex(bg),0);
        lv_obj_set_style_bg_color(parent,lv_color_hex(0x46627a),LV_STATE_PRESSED);
        lv_obj_set_style_opa(parent,LV_OPA_60,LV_STATE_DISABLED);
        lv_obj_set_style_shadow_width(parent,0,0);
        lv_obj_set_style_pad_all(parent,0,0);
        bool repeat=id==DOWN||id==UP||id==FAST||id==SLOW||id==FINE_DOWN||id==FINE_UP;
        lv_obj_add_event_cb(parent,clicked,LV_EVENT_CLICKED,(void *)(intptr_t)id);
        if(repeat) lv_obj_add_event_cb(parent,clicked,LV_EVENT_LONG_PRESSED_REPEAT,(void *)(intptr_t)id);
    }
    lv_obj_t *l=lv_label_create(parent);
    lv_label_set_text(l,caption);
    bool center=id==RESET||id==NORMAL||id==FINE_RESET;
    lv_obj_set_style_text_font(l,center?&lv_font_montserrat_24:h==14||id==FILTER?&lv_font_montserrat_14:&lv_font_montserrat_20,0);
    unsigned fg=id==PLAY?0x081721:id==RESET||id==DOWN||id==UP||id==FINE_RESET||id==FINE_DOWN||id==FINE_UP||id==OPEN?0x76f4d1:
        id==NORMAL||id==SLOW||id==FAST?0xd2baff:h==14?0xaac2dc:0xf5f8ff;
    lv_obj_set_style_text_color(l,lv_color_hex(fg),0);
    if(center){
        lv_obj_t *title=lv_label_create(parent);
        lv_label_set_text(title,id==RESET?"PITCH":id==FINE_RESET?"FINE TUNE":"SPEED");
        lv_obj_set_style_text_font(title,&lv_font_montserrat_14,0);
        lv_obj_set_style_text_color(title,lv_color_hex(fg),0);
        lv_obj_align(title,LV_ALIGN_CENTER,0,-15);
        lv_obj_align(l,LV_ALIGN_CENTER,0,11);
        return l;
    }
    lv_obj_align(l,LV_ALIGN_CENTER,id>=0?0:x,id>=0?0:y);
    return l;
}

static void build_ui(void){
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(0x0b1220),0);
    lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
    player=lv_scr_act();trainer_deck=swipe_deck(player);
    panel_parent=swipe_panel(trainer_deck,0);
    item("Trainer",0,-132,0,20,-1);
    track=item("Choose a track",0,-96,0,20,-1);
    names14=lv_font_montserrat_14; names14.fallback=&hebrew_14;
    names20=lv_font_montserrat_20; names20.fallback=&hebrew_20;
    filename_style(track,&names20);lv_obj_set_width(track,250);
    lv_label_set_long_mode(track,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(track,LV_TEXT_ALIGN_CENTER,0);
    key_label=item("Key: --",0,-66,0,14,-1);
    lv_obj_set_style_text_color(key_label,lv_color_hex(0xffc276),0);
    item("Open",-63,-20,116,60,OPEN);
    item(LV_SYMBOL_BLUETOOTH "  BT",63,-20,116,60,BT);
    item(LV_SYMBOL_PREV,-105,55,68,60,PREV);
    play=item("Play",0,55,130,60,PLAY);
    item(LV_SYMBOL_NEXT,105,55,68,60,NEXT);
    state=item("",0,103,0,14,-1);
    swipe_hint(panel_parent,"Left: time / Right: exit",0xaac2dc);
    item("Swipe up: pitch & tempo",0,-150,0,14,-1);
    panel_parent=swipe_panel(trainer_deck,1);
    item("Pitch & tempo",0,-137,0,20,-1);
    pitch_key_label=item("Key: --",0,-106,0,20,-1);
    lv_obj_set_style_text_color(pitch_key_label,lv_color_hex(0xffc276),0);
    item(LV_SYMBOL_MINUS,-109,-55,64,65,DOWN);
    value=item("0",0,-55,142,65,RESET);
    item(LV_SYMBOL_PLUS,109,-55,64,65,UP);
    item(LV_SYMBOL_MINUS,-109,18,64,65,SLOW);
    tempo_label=item("100%",0,18,142,65,NORMAL);
    item(LV_SYMBOL_PLUS,109,18,64,65,FAST);
    auto_label=item("Auto next: OFF",0,91,224,58,AUTO_NEXT);
    swipe_hint(panel_parent,"Up: fine tune / Down: play",0xaac2dc);
    panel_parent=swipe_panel(trainer_deck,2);
    item("Fine tuning & save",0,-137,0,20,-1);
    fine_key_label=item("Key: --",0,-106,0,20,-1);
    lv_obj_set_style_text_color(fine_key_label,lv_color_hex(0xffc276),0);
    item(LV_SYMBOL_MINUS,-109,-55,64,65,FINE_DOWN);
    fine_label=item("0 c",0,-55,142,65,FINE_RESET);
    item(LV_SYMBOL_PLUS,109,-55,64,65,FINE_UP);
    item(LV_SYMBOL_MINUS,-109,18,64,65,QUIETER);
    vol=item("",0,18,0,20,-1);
    item(LV_SYMBOL_PLUS,109,18,64,65,LOUDER);
    item("Save MP3",0,91,210,59,SAVE);
    swipe_hint(panel_parent,"Down: pitch / Right: exit",0xaac2dc);
    panel_parent=NULL;
    swipe_go(trainer_deck,0);
    seek_screen=lv_obj_create(NULL);
    lv_scr_load(seek_screen);
    lv_obj_clear_flag(seek_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(seek_screen,lv_color_hex(0x0b1220),0);
    item("Track position",0,-132,0,20,-1);
    seek_track=item("",0,-95,0,20,-1);
    filename_style(seek_track,&names20);lv_obj_set_width(seek_track,250);
    lv_label_set_long_mode(seek_track,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(seek_track,LV_TEXT_ALIGN_CENTER,0);
    seek_time=item("0:00 / --:--",0,-55,0,20,-1);
    lv_obj_set_style_text_color(seek_time,lv_color_hex(0xffc276),0);
    seek_slider=lv_slider_create(seek_screen);
    lv_slider_set_range(seek_slider,0,10000);
    lv_obj_set_size(seek_slider,244,22);lv_obj_align(seek_slider,LV_ALIGN_CENTER,0,-14);
    lv_obj_set_style_bg_color(seek_slider,lv_color_hex(0x233147),LV_PART_MAIN);
    lv_obj_set_style_bg_color(seek_slider,lv_color_hex(0x65efca),LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(seek_slider,lv_color_hex(0xf5f8ff),LV_PART_KNOB);
    lv_obj_set_style_pad_all(seek_slider,6,LV_PART_KNOB);
    lv_obj_set_ext_click_area(seek_slider,12);
    lv_obj_add_flag(seek_slider,LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(seek_slider,change_position,LV_EVENT_ALL,NULL);
    item("-10s",-105,53,72,60,SEEK_MINUS);
    seek_play=item(LV_SYMBOL_PLAY " Play",0,53,130,60,SEEK_PLAY);
    item("+10s",105,53,72,60,SEEK_PLUS);
    lv_obj_set_style_bg_color(buttons[SEEK_PLAY],lv_color_hex(0x14635d),0);
    seek_state=item("Drag to seek",0,99,0,14,-1);
    item(LV_SYMBOL_LEFT " Back",0,132,146,45,SEEK_BACK);
    export_screen=lv_obj_create(NULL);
    lv_scr_load(export_screen);
    lv_obj_clear_flag(export_screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(export_screen,lv_color_hex(0x0b1220),0);
    item("Save transposed MP3",0,-99,0,20,-1);
    export_name=item("",0,-53,0,20,-1);
    filename_style(export_name,&names20);
    lv_obj_set_width(export_name,260);
    lv_label_set_long_mode(export_name,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(export_name,LV_TEXT_ALIGN_CENTER,0);
    export_detail=item("",0,-10,0,14,-1);
    export_progress_label=item("",0,35,0,14,-1);
    export_start_label=item("Save",0,67,190,58,EXPORT_START);
    export_back_label=item("Back",0,128,164,49,EXPORT_BACK);
    picker=lv_obj_create(NULL);
    lv_scr_load(picker);
    lv_obj_clear_flag(picker,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(picker,lv_color_hex(0x0b1220),0);
    item(LV_SYMBOL_LEFT " Back",-52,-132,100,46,CANCEL);
    item(LV_SYMBOL_UP " Up",52,-132,94,46,PARENT);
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
    lv_scr_load(player);
    refresh();
}

static void check_exit_swipe(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    static ExitSwipe g;
    lv_obj_t *current=lv_scr_act();
    bool on_seek=current==seek_screen;
    bool slider_touch=false;
    if(on_seek){
        /* Do not steal a gesture that began in the scrubber hit area. */
        lv_point_t p=swipe_logical_point(driver,data);
        lv_area_t a;lv_obj_get_coords(seek_slider,&a);
        slider_touch=seek_dragging||(!g.down&&!g.settling&&p.x>=a.x1-16&&p.x<=a.x2+16&&p.y>=a.y1-18&&p.y<=a.y2+18);
        /* Preserve the decision for the whole original touch. */
        if(g.down&&!g.eligible&&!g.owned)slider_touch=true;
    }
    music_status st=music_get_status();
    SwipeResult result=horizontal_swipe_feed(&g,driver,data,
        player&&(current==player||current==picker||(on_seek&&!slider_touch)),
        current==player&&files.count&&(st==MUSIC_PLAYING||st==MUSIC_PAUSED));
    if(result==SWIPE_LEFT){exit_swipe_restore(&g);open_seek();}
    else if(result==SWIPE_EXIT){
        if(on_seek){exit_swipe_restore(&g);close_seek();refresh();}
        else done=1;
    }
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
    int last_key=KEY_UNKNOWN;
    uint32_t previous=monotonic_ms();
    while(!done && fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);
        previous=now;
        radio_ui_poll();
        unsigned current=audio_out_route_version();
        if(current!=route){
            route=current;
            if(music_get_status()!=MUSIC_EXPORTING)stop_track();
            refresh();
        }
        advance_on_finish();
        music_status st=music_get_status();
        int key=music_get_key();
        if(last!=st||last_key!=key){last=st;last_key=key;refresh();}
        if(lv_scr_act()==export_screen)refresh_export();
        if(lv_scr_act()==seek_screen)refresh_seek();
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
