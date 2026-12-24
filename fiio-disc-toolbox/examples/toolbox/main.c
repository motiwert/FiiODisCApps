#include "audio_out.h"
#include "radio_ui.h"
#include "mic_session.h"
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

static void read_touch(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    data->continue_reading = evdev_read(driver, data);
}

static uint32_t monotonic_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000);
}
#include "theory.h"
#include "reference.h"

static volatile sig_atomic_t done;
static void quit(int sig){(void)sig;done=1;}
static atomic_bool stop_audio;
static atomic_int audio_status;
enum { AUDIO_IDLE, AUDIO_STARTING, AUDIO_READY, AUDIO_ERROR };
static pthread_mutex_t command_lock=PTHREAD_MUTEX_INITIALIZER;
static Command command;
static pthread_t audio_worker;
static bool worker_started;
static unsigned serial;
static void *audio_loop(void *unused){
    (void)unused;
    disc_hw_audio *dac=NULL;
    audio_out *out=NULL;
    bool wireless=audio_out_bluetooth_active();
    if(!wireless&&(disc_hw_audio_open(&dac,RATE)||disc_hw_audio_set_attenuation(dac,100,100)))goto failure;
    out=audio_out_open(RATE,wireless);if(!out)goto failure;
    Voice v={0};
    int32_t samples[BLOCK*2];
    atomic_store(&audio_status,AUDIO_READY);
    int previous_volume=-1;
    while(!atomic_load(&stop_audio)){
        pthread_mutex_lock(&command_lock);Command c=command;pthread_mutex_unlock(&command_lock);
        if(c.volume!=previous_volume){
            unsigned level=reference_attenuation(c.volume);
            if(dac&&disc_hw_audio_set_attenuation(dac,level,level))goto failure;
            if(wireless)audio_out_bt_level((unsigned)c.volume);
            previous_volume=c.volume;
        }
        render_reference(&v,&c,samples);
        if(audio_out_write(out,samples,BLOCK))goto failure;
    }
    goto cleanup;
failure:
    atomic_store(&audio_status,AUDIO_ERROR);
cleanup:
    audio_out_close(out);
    if(dac)disc_hw_audio_close(dac);
    return NULL;
}
static void stop_sound(void){
    if(worker_started){atomic_store(&stop_audio,true);pthread_join(audio_worker,NULL);worker_started=false;}
    atomic_store(&audio_status,AUDIO_IDLE);
}
static void play_command(Command c){
    c.serial=++serial;
    pthread_mutex_lock(&command_lock);command=c;pthread_mutex_unlock(&command_lock);
    if(atomic_load(&audio_status)==AUDIO_ERROR)stop_sound();
    if(!worker_started){
        atomic_store(&stop_audio,false);atomic_store(&audio_status,AUDIO_STARTING);
        worker_started=pthread_create(&audio_worker,NULL,audio_loop,NULL)==0;
        if(!worker_started)atomic_store(&audio_status,AUDIO_ERROR);
    }
}
enum { HOME, METRONOME, WHISTLE, SCALES, CHORDS, FIFTHS, FINDER, WHISTLE_SETTINGS, TUNER };
enum { BACK=1, EXIT_APP, VOLUME_DOWN, VOLUME_UP, BPM_DOWN, BPM_UP, TAP, METER, SUBDIVISION, RAMP,
       PLAY_SOUND, INSTRUMENT, NOTE_DOWN, NOTE_UP, CAL_DOWN, CAL_UP,TIMBRE,
       ROOT_DOWN,ROOT_UP,TYPE_DOWN,TYPE_UP,VIEW,INVERSION,VOICING,DIRECTION,
       FIND, CLEAR, WHISTLE_OPTIONS, OCT_DOWN, OCT_UP, BT_OUTPUT, MIC_SCAN, MIC_PAUSE_RESUME, MIC_PREV, MIC_NEXT, MIC_MODE, PRESET_BASE=70, STRING_BASE=80, CHROMATIC_BASE=90, CIRCLE_BASE=110, NOTE_BASE=200, HOME_BASE=300, MIC_DEVICE_BASE=400 };
static const unsigned bg=0x0d1727, panel=0x20344b, mint=0x79ebd0, gold=0xffc27c, white=0xf0f6ff, muted=0xa1b9ce;
static lv_obj_t *screen,*toolbox_screen,*audio_label,*header_label,*tune_note,*tune_hz,*tune_cents,*tune_pointer,*tune_status;
static bool rebuild;
static int page=HOME,volume=2,bt_volume=2,bpm=100,beats=4,sub=1,ramp=0;
static MicSession mic={.radio={0,-1},.voice={0,-1}};
static unsigned mic_page,mic_mode,shown_mic_revision,shown_measurement;
static bool waiting_for_radio;
static int *active_volume(void){return audio_out_bluetooth_active()?&bt_volume:&volume;}
static uint32_t tap_time;
static int tap_count,tap_sum;
static int instrument=0,selected_note=0,chromatic_note=69,a4=440,timbre=0;
static int root=0,scale_type=0,chord_type=0,inversion=0,voicing=0,view=0,descending=0,circle=0;
static unsigned selected_mask;
static Shape shapes[SHAPES];static int shape_count;
static bool playing;
static int last_audio=-1;

static lv_obj_t *label_at(lv_obj_t *p,const char *s,int x,int y,int size,unsigned color){
    lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);
    lv_obj_set_style_text_font(o,size==24?&lv_font_montserrat_24:size==20?&lv_font_montserrat_20:&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_obj_align(o,LV_ALIGN_CENTER,x,y);
    return o;
}
static void on_click(lv_event_t *e);
static lv_obj_t *button_at(const char *s,int x,int y,int w,int h,int id,unsigned color,int size){
    lv_obj_t *o=lv_btn_create(screen);lv_obj_set_size(o,w,h);lv_obj_align(o,LV_ALIGN_CENTER,x,y);
    lv_obj_set_style_radius(o,h/2,0);lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
    lv_obj_set_style_bg_color(o,lv_color_hex(0x42627b),LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(o,0,0);lv_obj_set_style_pad_all(o,0,0);
    lv_obj_add_event_cb(o,on_click,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    label_at(o,s,0,0,size,color==mint||color==gold?bg:white);
    return o;
}
static void rect(int x,int y,int w,int h,unsigned color,int id){
    lv_obj_t *o=lv_obj_create(screen);lv_obj_remove_style_all(o);lv_obj_set_size(o,w,h);lv_obj_set_pos(o,x,y);
    lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    if(id>=0){lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(o,on_click,LV_EVENT_CLICKED,(void*)(intptr_t)id);}
}
static void dot_at(int x,int y,int radius,unsigned color){
    lv_obj_t *o=lv_obj_create(screen);lv_obj_remove_style_all(o);lv_obj_set_size(o,2*radius,2*radius);
    lv_obj_set_pos(o,x-radius,y-radius);lv_obj_set_style_radius(o,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
}
static void audio_update(void){
    if(!playing){stop_sound();return;}
    Command c={.mode=QUIET,.a4=a4,.volume=*active_volume(),.timbre=timbre};
    if(page==METRONOME){c.mode=METRO;c.bpm=bpm;c.beats=beats;c.sub=sub;c.ramp=ramp;}
    else if(page==WHISTLE||page==WHISTLE_SETTINGS){
        c.mode=TONE;c.count=1;
        c.midi[0]=instrument==0?guitar[selected_note]:instrument==1?violin[selected_note]:chromatic_note;
    }else if(page==SCALES){
        const Formula *f=&scales[scale_type];
        c.mode=SCALE;c.count=f->count+1;c.down=descending;
        for(int i=0;i<f->count;++i)c.midi[i]=60+root+f->semi[i];
        c.midi[f->count]=72+root;
    }else if(page==CHORDS){
        const Formula *f=&chords[chord_type];c.mode=CHORD;
        if(view){
            if(!shape_count){playing=false;stop_sound();return;}
            for(int i=0;i<6;++i)if(shapes[voicing].fret[i]>=0)c.midi[c.count++]=guitar[i]+shapes[voicing].fret[i];
        }else {c.count=f->count;keyboard_voicing(root,f,inversion,c.midi);}
    }
    if(c.mode==QUIET){playing=false;stop_sound();return;}
    play_command(c);
}
static void switch_page(int next){
    playing=false;stop_sound();
    if(page==TUNER&&next!=TUNER){mic_close(&mic);waiting_for_radio=false;}
    if(next==TUNER&&page!=TUNER){
        radio_ui_suspend();
        waiting_for_radio=radio_ui_running();
        mic_page=0;mic_mode=0;
    }
    page=next;tap_count=tap_sum=0;rebuild=true;
}
static void compute_shapes(void){
    shape_count=guitar_shapes(root,&chords[chord_type],inversion,shapes);
    if(voicing>=shape_count)voicing=0;
}
static void on_click(lv_event_t *e){
    int id=(intptr_t)lv_event_get_user_data(e);
    if(id>=MIC_DEVICE_BASE){mic_choose(&mic,(unsigned)(id-MIC_DEVICE_BASE),monotonic_ms());rebuild=true;return;}
    if(id>=HOME_BASE){switch_page(id-HOME_BASE);return;}
    if(id>=NOTE_BASE){selected_mask^=1u<<(id-NOTE_BASE);rebuild=true;return;}
    if(id>=CIRCLE_BASE){circle=id-CIRCLE_BASE;rebuild=true;return;}
    if(id>=CHROMATIC_BASE){chromatic_note=chromatic_note/12*12+id-CHROMATIC_BASE;audio_update();rebuild=true;return;}
    if(id>=STRING_BASE){selected_note=id-STRING_BASE;audio_update();rebuild=true;return;}
    if(id>=PRESET_BASE){instrument=id-PRESET_BASE;selected_note=0;audio_update();rebuild=true;return;}
    switch(id){
    case EXIT_APP:done=1;return;
    case BT_OUTPUT:
        playing=false;stop_sound();
        radio_ui_open(toolbox_screen,&lv_font_montserrat_20,true);return;
    case MIC_SCAN:
        if(!radio_ui_running()){mic_page=0;mic_scan(&mic,monotonic_ms());}
        rebuild=true;return;
    case MIC_PAUSE_RESUME:
        if(mic.state==MIC_LISTENING)mic_pause(&mic);
        else if(mic.state==MIC_READY)mic_listen(&mic,monotonic_ms());
        rebuild=true;return;
    case MIC_PREV:if(mic_page)--mic_page;rebuild=true;return;
    case MIC_NEXT:if((mic_page+1)*3<mic.total)++mic_page;rebuild=true;return;
    case MIC_MODE:mic_mode=(mic_mode+1)%3;rebuild=true;return;
    case BACK:if(page==WHISTLE_SETTINGS){page=WHISTLE;rebuild=true;return;}switch_page(page==FINDER?CHORDS:HOME);return;
    case WHISTLE_OPTIONS:page=WHISTLE_SETTINGS;rebuild=true;return;
    case FIND:selected_mask=0;switch_page(FINDER);return;
    case CLEAR:selected_mask=0;break;
    case VOLUME_DOWN:if(*active_volume()>0)--*active_volume();audio_out_bt_level((unsigned)bt_volume);break;
    case VOLUME_UP:if(*active_volume()<10)++*active_volume();audio_out_bt_level((unsigned)bt_volume);break;
    case OCT_DOWN:if(chromatic_note>=36)chromatic_note-=12;break;
    case OCT_UP:if(chromatic_note<96)chromatic_note+=12;break;
    case BPM_DOWN:if(bpm>20)--bpm;tap_count=tap_sum=0;break;
    case BPM_UP:if(bpm<300)++bpm;tap_count=tap_sum=0;break;
    case TAP:{
        uint32_t now=monotonic_ms(),delta=now-tap_time;
        if(tap_count&&delta>=200&&delta<=3000){
            if(tap_count>=8){tap_sum=0;tap_count=1;}
            tap_sum+=(int)delta;++tap_count;bpm=(60000*(tap_count-1)+tap_sum/2)/tap_sum;
        }else{tap_count=1;tap_sum=0;}
        tap_time=now;break;
    }
    case METER:beats=beats==12?1:beats+1;break;
    case SUBDIVISION:sub=sub==4?1:sub+1;break;
    case RAMP:ramp=ramp==0?2:ramp==2?5:0;break;
    case PLAY_SOUND:playing=!playing;break;
    case INSTRUMENT:instrument=(instrument+1)%3;selected_note=0;break;
    case NOTE_DOWN:case NOTE_UP:{
        int step=id==NOTE_UP?1:-1;
        if(instrument==2)chromatic_note=24+wrap(chromatic_note-24+step,73);
        else selected_note=wrap(selected_note+step,instrument==0?6:4);
        break;
    }
    case CAL_DOWN:if(a4>415)--a4;break;
    case CAL_UP:if(a4<466)++a4;break;
    case TIMBRE:timbre=1-timbre;break;
    case ROOT_DOWN:case ROOT_UP:root=wrap(root+(id==ROOT_UP?1:-1),12);inversion=voicing=0;break;
    case TYPE_DOWN:case TYPE_UP:{
        int step=id==TYPE_UP?1:-1;
        if(page==SCALES)scale_type=wrap(scale_type+step,ARRAY_COUNT(scales));
        else chord_type=wrap(chord_type+step,ARRAY_COUNT(chords));
        inversion=voicing=0;break;
    }
    case VIEW:view=1-view;voicing=0;break;
    case INVERSION:inversion=(inversion+1)%chords[chord_type].count;voicing=0;break;
    case VOICING:if(shape_count)voicing=(voicing+1)%shape_count;break;
    case DIRECTION:descending=1-descending;break;
    default:return;
    }
    if(page==CHORDS&&view)compute_shapes();
    audio_update();rebuild=true;
}
static void hdr(const char *title,bool audio){
    button_at("Back",-53,-132,64,39,BACK,panel,14);
    if(audio){
        char s[24];snprintf(s,sizeof s,"%s %d",audio_out_bluetooth_active()?"BT":"Vol",*active_volume());
        button_at("-", -3,-132,30,34,VOLUME_DOWN,panel,20);
        label_at(screen,s,37,-132,14,white);
        button_at("+",79,-132,32,34,VOLUME_UP,panel,20);
    }
    header_label=label_at(screen,title,0,-96,24,mint);
}
static void adjust(const char *s,int y,int minus,int plus){
    button_at("-", -114,y,40,40,minus,panel,20);
    label_at(screen,s,0,y,20,white);
    button_at("+",114,y,40,40,plus,panel,20);
}
static void audio_footer(void){
    audio_label=label_at(screen,"",0,147,14,muted);
    last_audio=-1;
}
static void show_keyboard(const int *notes,int n,unsigned mask,bool filter,bool reverse,int y){
    int start=reverse?60:48,end=start+24;
    if(n){start=(notes[0]/12)*12;end=start+24;if(notes[n-1]>=end)end+=12;}
    if(reverse)end=start+12;
    static const int is_black[]={0,1,0,1,0,0,1,0,1,0,1,0};
    int whites=0;
    for(int m=start;m<end;++m)if(!is_black[m%12])++whites;
    int width=reverse?37:252/whites, left=(360-width*whites)/2, wi=0;
    for(int pass=0;pass<2;++pass){
        wi=0;
        for(int m=start;m<end;++m){
            bool black=is_black[m%12];int x=left+wi*width;
            bool active=(mask&(1u<<(m%12)))!=0;
            if(filter){active=false;for(int j=0;j<n;++j)if(notes[j]==m)active=true;}
            if(!black){if(pass==0)rect(x,y,width-1,70,active?mint:0xe6edf2,reverse?NOTE_BASE+m%12:-1);++wi;}
            else if(pass==1)rect(x-width/4,y,width/2,43,active?gold:0x101827,reverse?NOTE_BASE+m%12:-1);
        }
    }
}
static void guitar_grid(unsigned mask){
    for(int i=0;i<6;++i){
        int y=184+i*11;
        rect(53,y,254,1,muted,-1);
        for(int f=0;f<=5;++f){
            int x=62+47*f;
            if(mask&(1u<<wrap(guitar[i]+f,12)))dot_at(x,y,6,wrap(guitar[i]+f,12)==root?gold:mint);
        }
    }
    for(int f=0;f<=5;++f)label_at(screen,f==0?"0":f==1?"1":f==2?"2":f==3?"3":f==4?"4":"5",-118+47*f,65,14,muted);
}
static void chord_grid(void){
    if(!shape_count){label_at(screen,"No complete fingering",0,17,20,gold);return;}
    const int *f=shapes[voicing].fret;
    int base=99;
    for(int i=0;i<6;++i)if(f[i]>0&&f[i]<base)base=f[i];
    if(base==99||base<3)base=1;
    char pos[20];snprintf(pos,sizeof pos,"%d fr",base);label_at(screen,pos,-105,27,14,muted);
    for(int i=0;i<6;++i){
        int x=115+26*i;
        rect(x,191,1,60,muted,-1);
        if(f[i]<=0)label_at(screen,f[i]==0?"O":"X",x-180,2,14,f[i]==0?mint:muted);
        else dot_at(x,191+(f[i]-base)*14+7,7,mint);
    }
    for(int i=0;i<=4;++i)rect(115,191+14*i,131,i==0&&base==1?3:1,muted,-1);
    for(int i=0;i<6;++i)if(f[i]>0)dot_at(115+26*i,191+(f[i]-base)*14+7,7,mint);
}
static int nearest_string(float hz){
    if(!mic_mode)return tuner_note(hz,a4);
    const int *notes=mic_mode==1?guitar:violin;
    int count=mic_mode==1?6:4,best=notes[0];
    float err=fabsf(tuner_cents(hz,best,a4));
    for(int i=1;i<count;++i){float next=fabsf(tuner_cents(hz,notes[i],a4));if(next<err){err=next;best=notes[i];}}
    return best;
}
static void refresh_tuner(void){
    if(page!=TUNER||!tune_note||lv_scr_act()!=toolbox_screen)return;
    char text[64];TunerPitch p=mic.pitch;
    if(mic.state!=MIC_LISTENING||p.hz<=0){
        lv_label_set_text(tune_note,"--");
        lv_label_set_text(tune_hz,"-- Hz");
        lv_label_set_text(tune_cents,"-- cents");
        lv_obj_add_flag(tune_pointer,LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(tune_status,mic.state==MIC_READY?"Microphone paused":p.rms<45?"Play one note":"No stable pitch");
        return;
    }
    int midi=nearest_string(p.hz);
    float cents=tuner_cents(p.hz,midi,a4);
    bool tuned=fabsf(cents)<=5;
    unsigned color=tuned?mint:gold;
    snprintf(text,sizeof text,"%s%d",note_names[wrap(midi,12)],midi/12-1);
    lv_label_set_text(tune_note,text);lv_obj_set_style_text_color(tune_note,lv_color_hex(color),0);
    snprintf(text,sizeof text,"%.1f Hz",p.hz);lv_label_set_text(tune_hz,text);
    snprintf(text,sizeof text,"%+.1f cents",cents);lv_label_set_text(tune_cents,text);
    lv_obj_set_style_text_color(tune_cents,lv_color_hex(color),0);
    float clamped=fmaxf(-50,fminf(50,cents));
    lv_obj_set_pos(tune_pointer,180+(int)lroundf(clamped*2)-5,253);
    lv_obj_set_style_bg_color(tune_pointer,lv_color_hex(color),0);
    lv_obj_clear_flag(tune_pointer,LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(tune_status,tuned?"In tune":cents<0?"Flat - raise pitch":"Sharp - lower pitch");
}
static void build_tuner(void){
    button_at("Back",-53,-132,64,39,BACK,panel,14);
    button_at("-", -3,-132,30,34,CAL_DOWN,panel,20);
    char s[48];snprintf(s,sizeof s,"A4 %d",a4);label_at(screen,s,37,-132,14,white);
    button_at("+",79,-132,32,34,CAL_UP,panel,20);
    label_at(screen,"BT tuner",0,-96,24,mint);
    if(waiting_for_radio){
        label_at(screen,"Switching Bluetooth mode",0,0,14,muted);
        return;
    }
    if(mic.state==MIC_LISTENING||mic.state==MIC_READY){
        const char *mode[]={"Chromatic","Guitar","Violin"};
        snprintf(s,sizeof s,"%s  >",mode[mic_mode]);button_at(s,0,-54,160,34,MIC_MODE,panel,14);
        tune_note=label_at(screen,"--",0,-11,24,mint);
        tune_hz=label_at(screen,"-- Hz",0,22,20,white);
        tune_cents=label_at(screen,"-- cents",0,48,14,muted);
        rect(80,261,200,5,panel,-1);rect(175,256,10,15,mint,-1);
        for(int x=80;x<=280;x+=50)rect(x-1,258,2,11,muted,-1);
        tune_pointer=lv_obj_create(screen);lv_obj_remove_style_all(tune_pointer);
        lv_obj_set_size(tune_pointer,10,21);lv_obj_set_style_radius(tune_pointer,4,0);
        lv_obj_set_style_bg_opa(tune_pointer,LV_OPA_COVER,0);
        lv_obj_clear_flag(tune_pointer,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
        label_at(screen,"-50", -100,96,14,muted);label_at(screen,"0",0,96,14,muted);label_at(screen,"+50",100,96,14,muted);
        tune_status=label_at(screen,"Play one note",0,117,14,muted);
        button_at(mic.state==MIC_LISTENING?"Pause":"Listen",-47,143,85,30,MIC_PAUSE_RESUME,mint,14);
        button_at("Headsets",47,143,91,30,MIC_SCAN,panel,14);
        refresh_tuner();return;
    }
    if(mic.state==MIC_DEVICES){
        for(unsigned i=0;i<3&&mic_page*3+i<mic.total;++i){
            unsigned n=mic_page*3+i;MicDevice *d=&mic.devices[n];
            lv_obj_t *b=button_at(d->name,0,-45+45*(int)i,248,40,MIC_DEVICE_BASE+(int)n,d->known?panel:0x30465e,14);
            lv_obj_t *l=lv_obj_get_child(b,0);
            lv_obj_set_width(l,232);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
        }
        snprintf(s,sizeof s,"%u / %u",mic_page+1,(mic.total+2)/3);
        button_at("<",-80,94,52,34,MIC_PREV,panel,20);label_at(screen,s,0,94,14,muted);
        button_at(">",80,94,52,34,MIC_NEXT,panel,20);
        button_at("Scan again",0,132,145,35,MIC_SCAN,mint,14);return;
    }
    if(mic.state==MIC_SCANNING||mic.state==MIC_CONNECTING){
        lv_obj_t *l=label_at(screen,mic.message,0,-5,20,white);
        lv_obj_set_width(l,250);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
        label_at(screen,"Put headset in pairing mode",0,55,14,muted);return;
    }
    if(mic.state==MIC_ERROR){
        lv_obj_t *l=label_at(screen,mic.message,0,-5,20,gold);
        lv_obj_set_width(l,250);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    }else{
        label_at(screen,"Headset microphone",0,-23,20,white);
        label_at(screen,"Play one note near the mic",0,19,14,muted);
        label_at(screen,"HFP / HSP - no recording",0,47,14,muted);
    }
    button_at(mic.state==MIC_ERROR?"Retry":"Find headset",0,104,190,43,MIC_SCAN,mint,20);
}
static void build_ui(void){
    screen=lv_scr_act();if(!toolbox_screen)toolbox_screen=screen;
    if(screen!=toolbox_screen)return;
    lv_obj_clean(screen);lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    tune_note=tune_hz=tune_cents=tune_pointer=tune_status=NULL;
    lv_obj_set_style_bg_color(screen,lv_color_hex(bg),0);audio_label=NULL;
    char s[128];
    if(page==HOME){
        label_at(screen,"Musician's Toolbox",0,-132,20,mint);
        const char *names[]={"Metronome","Tuning whistle","Scales","Chord dictionary","Circle of fifths"};
        for(int i=0;i<5;++i)button_at(names[i],0,-88+i*39,i==0||i==4?218:248,36,HOME_BASE+i+1,panel,20);
        button_at(audio_out_bluetooth_active()?"BT connected":"Bluetooth",-65,109,120,34,BT_OUTPUT,panel,14);
        button_at("BT tuner",65,109,120,34,HOME_BASE+TUNER,mint,14);
        button_at("Exit",0,149,80,30,EXIT_APP,panel,14);
    }else if(page==TUNER){
        build_tuner();
    }else if(page==METRONOME){
        hdr("Metronome",true);
        snprintf(s,sizeof s,"%d BPM",bpm);adjust(s,-49,BPM_DOWN,BPM_UP);
        button_at("Tap tempo",0,-3,158,36,TAP,panel,20);
        snprintf(s,sizeof s,"%d beats",beats);button_at(s,-70,42,126,38,METER,panel,14);
        snprintf(s,sizeof s,"Subdiv %d",sub);button_at(s,70,42,126,38,SUBDIVISION,panel,14);
        snprintf(s,sizeof s,ramp?"Ramp +%d / 4 bars":"Ramp off",ramp);button_at(s,0,83,190,35,RAMP,panel,14);
        button_at(playing?"Stop":"Start",0,121,125,37,PLAY_SOUND,mint,20);audio_footer();
    }else if(page==WHISTLE){
        hdr("Tuning whistle",true);
        const char *presets[]={"Guitar","Violin","Chromatic"};
        for(int i=0;i<3;++i)button_at(presets[i],-94+i*94,-55,90,38,PRESET_BASE+i,instrument==i?mint:panel,14);
        int midi=instrument==0?guitar[selected_note]:instrument==1?violin[selected_note]:chromatic_note;
        if(instrument==2){
            for(int i=0;i<12;++i)button_at(note_names[i],-105+(i%4)*70,-13+(i/4)*37,64,33,CHROMATIC_BASE+i,midi%12==i?mint:panel,20);
            snprintf(s,sizeof s,"%s%d  %.1f Hz",note_names[midi%12],midi/12-1,frequency(midi,a4));
            button_at("Oct -",-107,99,58,34,OCT_DOWN,panel,14);
            label_at(screen,s,0,99,20,white);
            button_at("Oct +",107,99,58,34,OCT_UP,panel,14);
        }else{
            const int *strings=instrument==0?guitar:violin;
            int count=instrument==0?6:4,cols=instrument==0?3:2;
            for(int i=0;i<count;++i){
                int note=strings[i];snprintf(s,sizeof s,"%s%d",note_names[note%12],note/12-1);
                button_at(s,cols==3?-84+(i%3)*84:-53+(i%2)*106,-5+(i/cols)*43,cols==3?77:100,39,STRING_BASE+i,selected_note==i?mint:panel,20);
            }
            snprintf(s,sizeof s,"%s%d  %.1f Hz",note_names[midi%12],midi/12-1,frequency(midi,a4));
            label_at(screen,s,0,84,20,white);
        }
        button_at("Options",-51,134,88,34,WHISTLE_OPTIONS,panel,14);
        button_at(playing?"Stop":"Sound",51,134,90,34,PLAY_SOUND,mint,14);
        audio_label=header_label;last_audio=-1;
    }else if(page==WHISTLE_SETTINGS){
        hdr("Reference options",true);
        snprintf(s,sizeof s,"A4 = %d Hz",a4);adjust(s,-24,CAL_DOWN,CAL_UP);
        button_at(timbre?"Reed":"Pure",0,35,148,42,TIMBRE,panel,20);
        button_at(playing?"Stop":"Sound",0,93,138,42,PLAY_SOUND,mint,20);audio_footer();
    }else if(page==SCALES||page==CHORDS){
        bool chord=page==CHORDS;const Formula *f=chord?&chords[chord_type]:&scales[scale_type];
        hdr(chord?"Chord dictionary":"Scales",true);
        snprintf(s,sizeof s,"%s",note_names[root]);adjust(s,-61,ROOT_DOWN,ROOT_UP);
        button_at("<",-132,-20,35,32,TYPE_DOWN,panel,14);
        button_at(f->name,0,-20,218,32,TYPE_UP,panel,14);
        button_at(">",132,-20,35,32,TYPE_UP,panel,14);
        /* Move diagram below selector row; actual diagram coordinates are absolute. */
        if(chord&&view){compute_shapes();chord_grid();}
        else if(!chord&&view){guitar_grid(notes_mask(root,f));}
        else{
            int notes[7];if(chord)keyboard_voicing(root,f,inversion,notes);
            show_keyboard(chord?notes:NULL,chord?f->count:0,notes_mask(root,f),chord,false,180);
        }
        formula_notes(root,f,s,sizeof s);label_at(screen,s,0,81,14,white);
        button_at(view?"Guitar":"Keys",-100,110,86,32,VIEW,panel,14);
        if(chord){
            snprintf(s,sizeof s,"Inv %d",inversion);button_at(s,0,110,83,32,INVERSION,panel,14);
            button_at(playing?"Stop":"Sound",100,110,85,32,PLAY_SOUND,mint,14);
            if(view){snprintf(s,sizeof s,"Shape %d/%d",shape_count?voicing+1:0,shape_count);button_at(s,-49,144,96,28,VOICING,panel,14);}
            button_at("Find",view?53:0,144,70,28,FIND,panel,14);
            audio_label=header_label;last_audio=-1;
        }else{
            button_at(descending?"Down":"Up",0,110,80,32,DIRECTION,panel,14);
            button_at(playing?"Stop":"Drill",100,110,85,32,PLAY_SOUND,mint,14);
            audio_footer();
        }
    }else if(page==FIFTHS){
        button_at("Back",0,-144,90,28,BACK,panel,14);
        static const int roots[]={0,7,2,9,4,11,6,1,8,3,10,5};
        static const char *major[]={"C","G","D","A","E","B","F#","Db","Ab","Eb","Bb","F"};
        static const char *minor[]={"Am","Em","Bm","F#m","C#m","G#m","D#m","Bbm","Fm","Cm","Gm","Dm"};
        for(int i=0;i<12;++i){
            double a=i*M_PI/6.;int x=(int)lround(111*sin(a)),y=4-(int)lround(111*cos(a));
            snprintf(s,sizeof s,"%s\n%s",major[i],minor[i]);
            button_at(s,x,y,54,42,CIRCLE_BASE+i,i==circle?mint:panel,14);
        }
        label_at(screen,major[circle],0,-45,24,mint);
        label_at(screen,minor[circle],0,-14,20,white);
        int signatures=circle<=6?circle:12-circle;
        snprintf(s,sizeof s,"%d %s",signatures,circle==0?"accidentals":circle<=6?(signatures==1?"sharp":"sharps"):(signatures==1?"flat":"flats"));label_at(screen,s,0,15,14,muted);
        int r=roots[circle];(void)r;snprintf(s,sizeof s,"IV %s   V %s",circle==7?"Gb":major[(circle+11)%12],circle==6?"C#":major[(circle+1)%12]);label_at(screen,s,0,41,14,gold);
    }else if(page==FINDER){
        hdr("Find chord",false);
        label_at(screen,"Tap the notes of a chord",0,-53,14,muted);
        show_keyboard(NULL,0,selected_mask,false,true,144);
        int roots[24],types[24];unsigned found=reverse_chords(selected_mask,roots,types);
        if(found){char result[90]="";for(unsigned i=0;i<found&&i<3;++i){
            char line[32];snprintf(line,sizeof line,"%s%s %s",i?" / ":"",note_names[roots[i]],chords[types[i]].name);
            strncat(result,line,sizeof result-strlen(result)-1);
        }lv_obj_t *l=label_at(screen,result,0,72,14,mint);lv_obj_set_width(l,250);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);}
        else label_at(screen,selected_mask?"No exact match":"Choose notes",0,70,20,white);
        button_at("Clear",0,117,100,39,CLEAR,panel,20);
    }
    rebuild=false;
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
    lv_indev_t *input=lv_indev_drv_register(&touch);
    if(!input)goto cleanup;
    lv_timer_set_period(input->driver->read_timer,10);
    reference_init();mic_init(&mic);radio_restore(&bt_volume);build_ui();
    unsigned route=audio_out_route_version();
    uint32_t previous=monotonic_ms();
    while(!done&&fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);previous=now;
        radio_ui_poll();
        unsigned new_route=audio_out_route_version();
        if(new_route!=route){route=new_route;playing=false;stop_sound();rebuild=true;}
        if(page==TUNER){
            if(waiting_for_radio&&!radio_ui_running()){waiting_for_radio=false;rebuild=true;}
            mic_poll(&mic,now);
            if(mic.revision!=shown_mic_revision){shown_mic_revision=mic.revision;rebuild=true;}
        }
        if(rebuild&&lv_scr_act()==toolbox_screen)build_ui();
        if(page==TUNER&&mic.measurement!=shown_measurement){shown_measurement=mic.measurement;refresh_tuner();}
        int current=atomic_load(&audio_status);
        if(audio_label&&current!=last_audio){
            last_audio=current;
            lv_label_set_text(audio_label,current==AUDIO_ERROR?"Audio error - retry":current==AUDIO_STARTING?"Opening audio...":page==CHORDS?"Chord dictionary":page==WHISTLE?"Tuning whistle":"");
        }
        lv_timer_handler();usleep(5000);
    }
    result=0;
cleanup:
    stop_sound();mic_close(&mic);radio_ui_close();evdev_close();fbdev_exit();
    ioctl(framebuffer,FBIOPAN_DISPLAY,&original);close(framebuffer);return result;
}
