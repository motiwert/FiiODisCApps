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
#ifdef PLASMA
static music_status simulated_status=MUSIC_STOPPED;
static unsigned played,stopped;
static VisSnapshot simulated_pcm;

music_status music_get_status(void){return simulated_status;}
void music_stop(void){++stopped;simulated_status=MUSIC_STOPPED;}
bool music_visual_snapshot(VisSnapshot *s){*s=simulated_pcm;return true;}
#else
music_status music_get_status(void){return MUSIC_STOPPED;}
void music_stop(void){}
#endif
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
int music_play(disc_hw_audio *a,const char *p){
#ifdef PLASMA
    ++played;simulated_status=MUSIC_PLAYING;
#endif
    return 0;
}
int disc_hw_audio_open(disc_hw_audio **a,unsigned b){return 0;}
int disc_hw_audio_set_attenuation(disc_hw_audio *a,unsigned b,unsigned c){return 0;}
unsigned music_energy(void){return 0;}
#endif

static int pressed,px,py;
static lv_color_t screen_copy[360*360];
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p){
    for(int y=r->y1;y<=r->y2;++y)for(int x=r->x1;x<=r->x2;++x)screen_copy[y*360+x]=*p++;
    lv_disp_flush_ready(d);
}
static void snap(const char *name){
    FILE *f=fopen(name,"wb");assert(f);fputs("P6\n360 360\n255\n",f);
    for(unsigned n=0;n<360*360;++n){uint32_t c=lv_color_to32(screen_copy[n]);fputc(c>>16&255,f);fputc(c>>8&255,f);fputc(c&255,f);}
    fclose(f);
}
static void input(lv_indev_drv_t *d,lv_indev_data_t *data){
    data->point=(lv_point_t){px,py};
    data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void step(int down,int x,int y){
    px=x;py=y;pressed=down;
    for(int i=0;i<10;i++){lv_tick_inc(10);lv_timer_handler();}
}
#ifdef TRAINER
static void swipe_trainer(bool up){
    step(1,180,up?280:80);
    for(int y=1;y<=5;++y)step(1,180,up?280-40*y:80+40*y);
    step(0,180,up?80:280);
    for(int i=0;i<8;++i)step(0,180,180);
}
#endif
static void exercise(void){
#ifdef THEREMIN
    waves();atomic_store(&status,READY);build_ui();step(0,0,0);snap("theremin-pad.ppm");
    step(1,180,180);assert(held && xpos==180);
    step(1,249,116);assert(held && xpos==249 && ypos==116);paint(721);
    // A route change mutes a held note. Require a fresh press to resume.
    silence();atomic_store(&status,READY);
    step(1,220,110);assert(!held && !(atomic_load(&command)&(1u<<22)));
    step(0,220,110);
    step(1,100,150);assert(held);
    step(0,100,150);assert(!held);
    step(1,180,50);step(0,180,50);assert(lv_scr_act()==settings_screen&&!held);snap("theremin-settings.ppm");
    step(1,180,218);step(0,180,218);assert(sound==PURE&&!held);
    step(1,287,145);step(0,287,145);assert(octave==1);
    step(1,180,280);for(int i=1;i<=5;++i)step(1,180,280-40*i);
    step(0,180,80);for(int i=0;i<8;++i)step(0,180,180);
    assert(swipe_position(settings_deck)==1&&!held);snap("theremin-audio.ppm");
    step(1,180,259);step(0,180,259);assert(lv_scr_act()==player&&!held);
    puts("Theremin touch, route change, release and buttons passed");
#else
    build_ui();
#ifdef TRAINER
    assert(!strcmp(lv_label_get_text(key_label),"Key: Am  >  Am"));
    step(0,180,180);snap("trainer-playback.ppm");
    swipe_trainer(true);assert(swipe_position(trainer_deck)==1&&pitch==0);
    step(1,289,113);step(0,289,113);
    step(1,289,113);step(0,289,113);
    assert(pitch==2&&!strcmp(lv_label_get_text(key_label),"Key: Am  >  Bm"));
    snap("trainer-pitch.ppm");
    step(1,180,113);step(0,180,113);
    assert(pitch==0);
    swipe_trainer(true);assert(swipe_position(trainer_deck)==2);
    snap("trainer-output.ppm");swipe_trainer(false);assert(swipe_position(trainer_deck)==1);
    swipe_trainer(false);assert(swipe_position(trainer_deck)==0&&!done);
#endif
#ifdef PLASMA
    step(1,180,291);step(0,180,291);assert(!visible);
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
#ifdef PLASMA
    assert(played==1&&music_get_status()==MUSIC_PLAYING);
    unsigned stops_before=stopped;
    simulated_pcm.rate=48000;simulated_pcm.count=VIS_FFT;simulated_pcm.generation=1;
    for(unsigned i=0;i<VIS_FFT;++i){
        simulated_pcm.left[i]=(int16_t)(22000*sin(2*VIS_PI*440*i/48000));
        simulated_pcm.right[i]=(int16_t)(16000*sin(2*VIS_PI*880*i/48000));
    }
    controls(true);step(0,180,180);snap("visual-controls.ppm");
    step(1,180,280);for(int i=1;i<=5;++i)step(1,180,280-40*i);
    step(0,180,80);for(int i=0;i<8;++i)step(0,180,180);
    assert(swipe_position(visual_deck)==1&&visible&&!done);snap("visual-audio.ppm");
    controls(true);step(0,180,180);
    for(unsigned m=1;m<VIS_MODE_COUNT;++m){
        step(1,180,168);step(0,180,168);assert(lv_scr_act()==mode_screen);
        if(m==1)snap("visual-menu.ppm");
        step(1,180,137+55*m);step(0,180,137+55*m);
        assert(lv_scr_act()==player&&visual_mode==m&&!visible);
        for(unsigned i=0;i<(m==SPECTROGRAM_MODE?VW:2);++i){
            simulated_pcm.serial+=1920;lv_tick_inc(40);animate(MUSIC_PLAYING);
        }
        step(0,180,180);
        snap(m==1?"visual-spectrogram.ppm":m==2?"visual-spectrum.ppm":"visual-scope.ppm");
        assert(played==1&&stopped==stops_before&&music_get_status()==MUSIC_PLAYING);
        step(1,180,180);step(0,180,180);assert(visible);
    }
    step(1,180,168);step(0,180,168);assert(lv_scr_act()==mode_screen);
    step(1,180,137);step(0,180,137);assert(visual_mode==PLASMA_MODE&&lv_scr_act()==player&&!visible);
    assert(played==1&&stopped==stops_before);
    lv_tick_inc(40);animate(MUSIC_PLAYING);step(0,180,180);snap("visual-plasma.ppm");
    puts("Visualization selector switches all four modes without restarting music");
#endif
#ifdef TRAINER
    swipe_trainer(true);assert(swipe_position(trainer_deck)==1);
    step(1,289,113);step(0,289,113);step(1,289,113);step(0,289,113);
    step(1,180,271);step(0,180,271);assert(lv_scr_act()==export_screen);
    assert(!strcmp(lv_label_get_text(export_name),"Tune+2x100%.mp3"));
    step(1,180,247);step(0,180,247);assert(export_calls==1);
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
