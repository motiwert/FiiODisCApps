// LVGL input simulation for the three audio apps. Keep the actual callbacks.
#define main device_main
#include "main.c"
#undef main
#include <assert.h>
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
bool audio_out_bluetooth_active(void){return false;}
void audio_out_bt_level(unsigned v){}
void radio_ui_open(lv_obj_t *p,const lv_font_t *f,bool bt){}
#ifndef THEREMIN
music_status music_get_status(void){return MUSIC_STOPPED;}
void music_stop(void){}
void set_pitch(int n){}
#ifdef TRAINER
int music_get_key(void){return 21;}
void music_clear_key(void){}
static int export_calls;
int music_export(const char *p,int sh,int t){(void)p;assert(sh==2&&t==100);++export_calls;return 0;}
void music_cancel_export(void){}
void music_export_progress(int *stage,unsigned *value){*stage=HQ_RENDER;*value=0;}
int music_export_result(void){return HQ_OK;}
int hq_export_path(const char *source,int p,int t,char *dest,size_t n){(void)source;return snprintf(dest,n,"Tune%+dx%d%%.mp3",p,t)<(int)n?HQ_OK:HQ_INVALID;}
#endif
void set_speed(int n){}
void music_set_attenuation(unsigned v){}
int music_play(disc_hw_audio *a,const char *p){return 0;}
int disc_hw_audio_open(disc_hw_audio **a,unsigned b){return 0;}
int disc_hw_audio_set_attenuation(disc_hw_audio *a,unsigned b,unsigned c){return 0;}
unsigned music_energy(void){return 0;}
#endif

static int pressed,px,py;
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p){lv_disp_flush_ready(d);}
static void input(lv_indev_drv_t *d,lv_indev_data_t *data){
    data->point=(lv_point_t){px,py};
    data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void step(int down,int x,int y){
    px=x;py=y;pressed=down;
    for(int i=0;i<10;i++){lv_tick_inc(10);lv_timer_handler();}
}
static void exercise(void){
#ifdef THEREMIN
    waves();atomic_store(&status,READY);build_ui();
    step(1,180,180);assert(held && xpos==180);
    step(1,249,116);assert(held && xpos==249 && ypos==116);paint(721);
    // A route change mutes a held note. Require a fresh press to resume.
    silence();atomic_store(&status,READY);
    step(1,220,110);assert(!held && !(atomic_load(&command)&(1u<<22)));
    step(0,220,110);
    step(1,100,150);assert(held);
    step(0,100,150);assert(!held);
    step(1,180,285);step(0,180,285);assert(sound==PURE && !held);
    step(1,270,285);step(0,270,285);assert(octave==1);
    puts("Theremin touch, route change, release and buttons passed");
#else
    build_ui();
#ifdef TRAINER
    assert(!strcmp(lv_label_get_text(key_label),"Key: Am  >  Am"));
    step(1,299,141);step(0,299,141);
    step(1,299,141);step(0,299,141);
    assert(pitch==2&&!strcmp(lv_label_get_text(key_label),"Key: Am  >  Bm"));
    step(1,180,141);step(0,180,141);
    assert(pitch==0);
#endif
#ifdef PLASMA
    step(1,180,180);step(1,213,175);assert(held && dragged && !visible);
    step(0,213,175);assert(!held && !visible);
    step(1,180,180);step(0,180,180);assert(visible);
#endif
    static Entry items[16];
    for(int i=0;i<16;i++)
        items[i]=(Entry){i%2?"/Music/01 - שלום עולם.mp3":"/Music/02 - Tune.flac",false};
    browse=(Listing){.entries=items,.count=16,.dir="/tmp/sdcard/Music"};
    lv_scr_load(picker);show_page();
    step(1,150,228);step(1,150,185);step(1,150,129);step(0,150,129);
    assert(offset==2 && lv_scr_act()==picker);
    step(1,150,128);step(1,150,174);step(1,150,220);step(0,150,220);
    assert(offset==0 && lv_scr_act()==picker);
    for(int i=0;i<5;i++){
        step(1,150,228);step(1,150,10);step(0,150,10);
    }
    assert(offset==12 && lv_scr_act()==picker);
    // Tapping after the drag must select the currently displayed row.
    step(1,150,130);step(0,150,130);
    assert(lv_scr_act()==player && index_now==12);
#ifdef TRAINER
    step(1,299,141);step(0,299,141);step(1,299,141);step(0,299,141);
    step(1,258,50);step(0,258,50);assert(lv_scr_act()==export_screen);
    assert(!strcmp(lv_label_get_text(export_name),"Tune+2x100%.mp3"));
    step(1,180,259);step(0,180,259);assert(export_calls==1);
    step(1,180,309);step(0,180,309);assert(lv_scr_act()==player);
#endif
    puts("Player touch, drag bounds and song selection passed");
#endif
}
int main(void){
    lv_init();
    lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t d;lv_disp_drv_init(&d);
    d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;
    lv_disp_t *display=lv_disp_drv_register(&d);assert(display);
    lv_indev_drv_t driver;lv_indev_drv_init(&driver);
    driver.read_cb=input;driver.type=LV_INDEV_TYPE_POINTER;
    lv_indev_t *indev=lv_indev_drv_register(&driver);assert(indev);
    exercise();
    lv_indev_delete(indev);
    lv_disp_remove(display);
    lv_mem_free(d.draw_ctx);
}
