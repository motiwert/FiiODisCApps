#include "radio_ui.h"
#include "swipe_deck.h"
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
#include "synth.h"
LV_FONT_DECLARE(hebrew_20);
static lv_font_t radio_font;
static volatile sig_atomic_t done;
static void quit(int sig){(void)sig;done=1;}
static atomic_uint command;
static atomic_bool stopping;
enum { STARTING,READY,FAILED };
static atomic_int status;
static pthread_t worker;
static bool running,attempted;
static int bt_volume=6;
static unsigned route;
static int octave,sound,xpos=180,ypos=180;
static bool held,pad_pressed;
static void publish(void){atomic_store(&command,control(xpos,ypos,octave,sound,held));}
static void *stream(void *arg){
    bool bt=(intptr_t)arg;
    disc_hw_audio *dac=NULL;
    audio_out *out=NULL;
    if(!bt){
        if(disc_hw_audio_open(&dac,RATE))goto failed;
        if(disc_hw_audio_set_attenuation(dac,72,72))goto failed;
    }
    out=audio_out_open(RATE,bt);
    if(!out)goto failed;
    Voice v={0};
    int32_t samples[BLOCK*2];
    atomic_store(&status,READY);
    while(!atomic_load(&stopping)){
        render(&v,atomic_load(&command),samples);
        if(audio_out_write(out,samples,BLOCK))goto failed;
    }
    for(int i=0;i<40&&v.gain>0;i++){
        render(&v,atomic_load(&command)&~(1u<<22),samples);
        if(audio_out_write(out,samples,BLOCK))break;
    }
    if(!bt)audio_out_drain(out);
    goto cleanup;
failed:
    atomic_store(&status,FAILED);
cleanup:
    audio_out_close(out);
    if(dac)disc_hw_audio_close(dac);
    return NULL;
}
static void silence(void){
    pad_pressed=held=false;publish();
    if(running){
        atomic_store(&stopping,true);
        pthread_join(worker,NULL);
    }
    running=attempted=false;
    atomic_store(&status,STARTING);
}
static void audio_tick(void){
    unsigned next=audio_out_route_version();
    if(route!=next){silence();route=next;}
    if(attempted)return;
    attempted=true;atomic_store(&stopping,false);
    running=pthread_create(&worker,NULL,stream,(void*)(intptr_t)audio_out_bluetooth_active())==0;
    if(!running)atomic_store(&status,FAILED);
}
enum { EXIT, BLUETOOTH, LOWER, MODE, HIGHER, SETTINGS, PAD };
static lv_obj_t *settings_screen,*settings_deck,*control_parent;
static lv_obj_t *player,*canvas,*readout,*detail,*timbre,*range,*btkey,*minus,*plus;
static const char *voices[]={"Classic","Pure","Reed"};
static const char *names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static uint32_t base[360*360],image[360*360];
static void background(void){
    for(int y=0;y<360;y++)for(int x=0;x<360;x++){
        int r=(int)hypot(x-180,y-180);
        int d=abs(y-176),glow=1600/(70+d);
        uint32_t col=0xff090f20u+glow*0x00010303u;
        if(y>97&&y<254&&x>=60&&x<=300){
            if((x-60)%10==0)col=(x%60==0)?0xff305164:0xff1b2d42;
            else if((y-176)%38==0)col=0xff23374a;
            if(x==180)col=0xff467d85;
        }
        if(r==175||r==176)col=0xff2d4a60;
        base[y*360+x]=col;
    }
}
static void dot(int x,int y,int amount){
    if((unsigned)x>=360||(unsigned)y>=360)return;
    uint32_t *p=image+y*360+x;
    int r=((*p>>16)&255)+amount/2,g=((*p>>8)&255)+amount,b=(*p&255)+amount;
    *p=0xff000000u|((r>255?255:r)<<16)|((g>255?255:g)<<8)|(b>255?255:b);
}
static void paint(unsigned ms){
    memcpy(image,base,sizeof image);
    float cycles=held?2.f*hz(xpos,octave)/440.f:2.f;
    float amp=held?5+52*sqrtf(loudness(ypos)):20;
    for(int k=3;k>=0;k--){
        int prev=177;
        for(int x=12;x<348;x++){
            float t=(x-12)/336.f;
            float a=cycles*t-ms*.00055f+k*.035f;
            int index=(int)((a-floorf(a))*TABLE)&(TABLE-1);
            int y=176+amp*tone[sound][index]*sinf(t*M_PI);
            if(x==12)prev=y;
            int n=abs(y-prev);
            for(int i=0;i<=n;i++){
                int py=prev+(y>prev?i:-i);
                dot(x,py,k?34:205);
                for(int j=1;j<=5;j++){
                    dot(x,py-j,(k?11:65)/j);dot(x,py+j,(k?11:65)/j);
                }
            }
            prev=y;
        }
    }
    if(held){
        for(int y=93;y<=259;y++)if(y%5<3)dot(xpos,y,110);
        for(int x=28;x<332;x++)if(x%5<3)dot(x,ypos,85);
        for(int y=-24;y<=24;y++)for(int x=-24;x<=24;x++){
            int d=x*x+y*y;
            if(d<25||(d>=169&&d<222)){
                int a=xpos+x,b=ypos+y;
                if((unsigned)a<360&&(unsigned)b<360)image[b*360+a]=0xffffbd62;
            }else dot(xpos+x,ypos+y,1800/(18+d));
        }
    }
    lv_obj_invalidate(canvas);
}
static void refresh(void){
    char line[80];
    int status_now=atomic_load(&status);
    if(held&&status_now==READY){
        float note=midi_note(xpos,octave);int near=lroundf(note);
        snprintf(line,sizeof line,"%s%d   %.1f Hz",names[near%12],near/12-1,hz(xpos,octave));
        lv_label_set_text(readout,line);
        snprintf(line,sizeof line,"%+d cents    Vol %d%%",(int)lroundf(100*(note-near)),(int)lroundf(loudness(ypos)*100));
        lv_label_set_text(detail,line);
    }else{
        lv_label_set_text(readout,status_now==FAILED?"Audio error":"Theremin");
        lv_label_set_text(detail,status_now==FAILED?"Tap pad to retry":status_now==STARTING?"Starting audio...":LV_SYMBOL_UP " Louder");
    }
    lv_label_set_text(timbre,voices[sound]);
    snprintf(line,sizeof line,"A%d   " LV_SYMBOL_RIGHT "   A%d",3+octave,5+octave);
    lv_label_set_text(range,line);
    lv_obj_set_style_bg_color(btkey,lv_color_hex(audio_out_bluetooth_active()?0x1768bf:0x20334b),0);
    if(octave==-1)lv_obj_add_state(minus,LV_STATE_DISABLED);else lv_obj_clear_state(minus,LV_STATE_DISABLED);
    if(octave==1)lv_obj_add_state(plus,LV_STATE_DISABLED);else lv_obj_clear_state(plus,LV_STATE_DISABLED);
}
static void play_pad(lv_event_t *ev){
    lv_event_code_t code=lv_event_get_code(ev);
    if(code==LV_EVENT_PRESSED||code==LV_EVENT_PRESSING){
        if(atomic_load(&status)==FAILED&&code==LV_EVENT_PRESSED){silence();return;}
        if(code==LV_EVENT_PRESSED)pad_pressed=true;
        // A route change or failure cancels the gesture, including repeats.
        if(!pad_pressed || atomic_load(&status)!=READY)return;
        lv_point_t p;lv_indev_get_point(lv_indev_get_act(),&p);
        if(held&&p.x==xpos&&p.y==ypos)return;
        held=true;xpos=p.x;ypos=p.y;
    }else if(code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST)pad_pressed=held=false;
    else return;
    publish();refresh();
}
static void button_event(lv_event_t *ev){
    int id=(intptr_t)lv_event_get_user_data(ev);
    switch(id){
        case EXIT:done=1;return;
        case BLUETOOTH:silence();radio_ui_open(settings_screen,&radio_font,true);return;
        case SETTINGS:silence();refresh();swipe_go(settings_deck,0);lv_scr_load(settings_screen);return;
        case PAD:lv_scr_load(player);refresh();return;
        case LOWER:if(octave>-1)octave--;break;
        case HIGHER:if(octave<1)octave++;break;
        case MODE:sound=(sound+1)%3;break;
    }
    publish();refresh();
}
static lv_obj_t *label(lv_obj_t *p,const char *s,int x,int y,int size,int color){
    lv_obj_t *l=lv_label_create(p);
    lv_obj_clear_flag(l,LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_text(l,s);
    lv_obj_set_style_text_font(l,size==24?&lv_font_montserrat_24:size==20?&lv_font_montserrat_20:&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_obj_align(l,LV_ALIGN_CENTER,x,y);return l;
}
static lv_obj_t *button(const char *s,int x,int y,int w,int id){
    lv_obj_t *b=lv_btn_create(control_parent?control_parent:player);
    lv_obj_set_size(b,w,id==SETTINGS?50:60);lv_obj_align(b,LV_ALIGN_CENTER,x,y);
    lv_obj_set_style_radius(b,23,0);lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(id==MODE?0x69f0d3:0x20334b),0);
    lv_obj_set_style_opa(b,LV_OPA_40,LV_STATE_DISABLED);
    lv_obj_add_event_cb(b,button_event,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    return label(b,s,0,0,20,id==MODE?0x0b1a28:0xf0ffff);
}
static void build_ui(void){
    player=lv_scr_act();lv_obj_clear_flag(player,LV_OBJ_FLAG_SCROLLABLE);
    radio_font=lv_font_montserrat_20;radio_font.fallback=&hebrew_20;
    canvas=lv_canvas_create(player);lv_canvas_set_buffer(canvas,image,360,360,LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(canvas);lv_obj_clear_flag(canvas,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(canvas,play_pad,LV_EVENT_ALL,NULL);
    button("Settings",0,-130,154,SETTINGS);
    readout=label(player,"Theremin",0,-89,24,0xffffff);
    detail=label(player,"",0,-62,14,0x8bf3df);
    for(int x=60;x<=300;x+=10){
        int note=(x-60)/10;
        if(note%12==0||note%12==3||note%12==7)
            label(player,names[(note+9)%12],x-180,46,14,note%12?0xc0deee:0xffc277);
    }
    label(player,LV_SYMBOL_LEFT "  Pitch  " LV_SYMBOL_RIGHT,0,69,14,0xaac4d9);
    settings_screen=lv_obj_create(NULL);
    lv_obj_set_style_bg_color(settings_screen,lv_color_hex(0x0d1727),0);
    settings_deck=swipe_deck(settings_screen);
    control_parent=swipe_panel(settings_deck,0);
    label(control_parent,"Theremin settings",0,-130,20,0x69f0d3);
    label(control_parent,"Octave / pitch range",0,-84,14,0xb3cadb);
    minus=lv_obj_get_parent(button(LV_SYMBOL_MINUS,-107,-35,65,LOWER));
    range=label(control_parent,"",0,-35,20,0xb3cadb);
    plus=lv_obj_get_parent(button(LV_SYMBOL_PLUS,107,-35,65,HIGHER));
    timbre=button("Classic",0,38,230,MODE);
    button("Play pad",0,92,166,PAD);
    swipe_hint(control_parent,"Up: audio / Left: exit",0xb3cadb);
    control_parent=swipe_panel(settings_deck,1);
    label(control_parent,"Audio settings",0,-130,20,0x69f0d3);
    btkey=lv_obj_get_parent(button("Bluetooth",0,-66,230,BLUETOOTH));
    label(control_parent,"Swipe left to exit",0,5,20,0xb3cadb);
    button("Play pad",0,79,180,PAD);
    swipe_hint(control_parent,"Swipe down: sound",0xb3cadb);
    control_parent=NULL;
    background();publish();paint(0);refresh();
}
static void check_exit_swipe(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    static ExitSwipe g;
    if(exit_swipe_feed(&g,driver,data,settings_screen&&lv_scr_act()==settings_screen))done=1;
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
    waves();build_ui();
    audio_out_bt_level(bt_volume);
    if(radio_restore(&bt_volume))radio_ui_open(player,&radio_font,true);
    uint32_t previous=monotonic_ms(),last=previous;
    int state=-1;
    while(!done&&fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);previous=now;
        radio_ui_poll();
        if(lv_scr_act()==player){
            audio_tick();
            int current=atomic_load(&status);
            if(state!=current){state=current;refresh();}
            if(now-last>=(held?32u:72u)){paint(now%20000);last=now;}
        }else state=-1;
        lv_timer_handler();usleep(3000);
    }
    result=0;
cleanup:
    silence();radio_ui_close();evdev_close();fbdev_exit();
    ioctl(framebuffer,FBIOPAN_DISPLAY,&original);close(framebuffer);return result;
}
