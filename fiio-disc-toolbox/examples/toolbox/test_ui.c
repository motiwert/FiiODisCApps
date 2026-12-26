// Headless LVGL test, actual application callbacks and screen geometry.
#define main device_main
#include "main.c"
#undef main
#include <assert.h>
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){(void)a;(void)b;(void)c;return true;}
static atomic_bool wireless;
static atomic_int dac_opens,remote_opens;
int disc_hw_audio_open(disc_hw_audio **a,unsigned int rate){(void)rate;assert(!atomic_load(&wireless));++dac_opens;*a=(void*)1;return 0;}
int disc_hw_audio_set_attenuation(disc_hw_audio *a,unsigned int l,unsigned int r){(void)a;(void)l;(void)r;return 0;}
void disc_hw_audio_close(disc_hw_audio *a){(void)a;}
audio_out *audio_out_open(unsigned int r,bool b){(void)r;assert(b==atomic_load(&wireless));if(b)++remote_opens;return (void*)1;}
bool audio_out_bluetooth_active(void){return atomic_load(&wireless);}
void audio_out_bt_level(unsigned l){assert(l<=10);}
unsigned int audio_out_route_version(void){return 0;}
bool radio_restore(int *level){(void)level;return false;}
void radio_ui_open(lv_obj_t *p,const lv_font_t *f,bool bt){(void)p;(void)f;assert(bt);atomic_store(&wireless,true);rebuild=true;}
static radio_mic_result pending_callback;
static void *pending_context;
static unsigned mic_requests;
const char *radio_ui_connected_address(void){return atomic_load(&wireless)?"12:34:56:78:90:AB":NULL;}
bool radio_ui_request_mic(radio_mic_result cb,void *ctx){assert(atomic_load(&wireless));++mic_requests;pending_callback=cb;pending_context=ctx;return true;}
void radio_ui_cancel_mic(void){pending_callback=NULL;pending_context=NULL;}
void radio_ui_poll(void){}
void radio_ui_close(void){atomic_store(&wireless,false);radio_ui_cancel_mic();}
int audio_out_write(audio_out *a,const int32_t *p,unsigned int n){(void)a;(void)p;(void)n;usleep(1000);return 0;}
void audio_out_close(audio_out *a){(void)a;}
static int pressed,px,py;
static lv_color_t captured[360*360];
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p){
    for(int y=r->y1;y<=r->y2;++y)for(int x=r->x1;x<=r->x2;++x)captured[y*360+x]=*p++;
    lv_disp_flush_ready(d);
}
static void input(lv_indev_drv_t *d,lv_indev_data_t *data){
    (void)d;data->point=(lv_point_t){px,py};data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;check_exit_swipe(d,data);
}
static void step(int down,int x,int y){
    px=x;py=y;pressed=down;
    for(int i=0;i<8;++i){if(rebuild)build_ui();lv_tick_inc(10);lv_timer_handler();}
}
static void tap(int x,int y){step(1,x,y);step(0,x,y);}
static void swipe(bool up,unsigned target){
    step(1,180,up?280:80);
    for(int i=1;i<=5;++i)step(1,180,up?280-40*i:80+40*i);
    step(0,180,up?80:280);
    for(int i=0;i<10;++i)step(0,180,180);
    assert(swipe_position(deck)==target);
}
static void snap(const char *name){
    FILE *f=fopen(name,"wb");assert(f);
    fputs("P6\n360 360\n255\n",f);
    for(int i=0;i<360*360;++i){uint32_t c=lv_color_to32(captured[i]);fputc(c>>16&255,f);fputc(c>>8&255,f);fputc(c&255,f);}
    fclose(f);
}
int main(void){
    mic_init(&mic);reference_init();lv_init();
    lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t d;lv_disp_drv_init(&d);d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;
    lv_disp_t *display=lv_disp_drv_register(&d);assert(display);
    lv_indev_drv_t driver;lv_indev_drv_init(&driver);driver.read_cb=input;driver.type=LV_INDEV_TYPE_POINTER;
    lv_indev_t *indev=lv_indev_drv_register(&driver);assert(indev);
    build_ui();step(0,0,0);snap("toolbox-home.ppm");
    swipe(true,1);assert(page==HOME);snap("toolbox-more.ppm");swipe(false,0);
    tap(180,98);assert(page==METRONOME);tap(291,151);assert(bpm==101);
    tap(180,284);assert(playing);tap(180,284);assert(!playing);
    snap("toolbox-metronome.ppm");
    swipe(true,1);tap(291,283);assert(volume==3);assert(swipe_position(deck)==1);
    tap(69,283);assert(volume==2);snap("toolbox-rhythm.ppm");tap(180,49);assert(page==HOME);
    tap(180,157);assert(page==WHISTLE);tap(180,153);assert(instrument==1);
    swipe(true,1);tap(245,153);assert(selected_note==1);
    tap(115,220);assert(selected_note==2);tap(245,220);assert(selected_note==3);
    snap("toolbox-whistle.ppm");
    swipe(false,0);tap(278,153);assert(instrument==2);
    swipe(true,1);tap(285,208);assert(chromatic_note%12==7);
    snap("toolbox-chromatic.ppm");swipe(true,2);
    int old=chromatic_note;tap(291,151);assert(chromatic_note==old+12);
    tap(180,283);assert(page==WHISTLE_SETTINGS);
    tap(291,153);assert(a4==441);tap(180,49);assert(page==WHISTLE);
    tap(82,153);assert(instrument==0);swipe(true,1);tap(275,220);assert(selected_note==5);
    snap("toolbox-guitar-tuning.ppm");tap(180,49);assert(page==HOME);
    tap(180,216);assert(page==SCALES);snap("toolbox-scale.ppm");
    swipe(true,1);snap("toolbox-scale-diagram.ppm");tap(180,49);
    tap(180,275);assert(page==CHORDS);tap(291,154);assert(root==1);
    swipe(true,1);snap("toolbox-keys.ppm");tap(180,283);assert(view==1&&shape_count>0);
    snap("toolbox-guitar.ppm");swipe(true,2);tap(180,282);assert(page==FINDER);
    tap(69,210);assert(selected_mask&1);snap("toolbox-finder.ppm");
    tap(180,49);assert(page==CHORDS);tap(180,49);assert(page==HOME);
    swipe(true,1);tap(180,98);assert(page==FIFTHS);tap(236,96);assert(circle==1);
    snap("toolbox-fifths.ppm");tap(180,45);assert(page==HOME);
    swipe(true,1);tap(180,220);assert(audio_out_bluetooth_active());swipe(false,0);
    tap(180,98);assert(page==METRONOME);int wired=dac_opens;
    swipe(true,1);tap(291,283);assert(bt_volume==3&&volume==2);swipe(false,0);
    tap(180,284);for(int i=0;i<100&&!remote_opens;++i)usleep(1000);
    assert(remote_opens&&dac_opens==wired);tap(180,49);assert(page==HOME&&!playing);
    swipe(true,1);tap(180,159);assert(page==TUNER&&audio_out_bluetooth_active()&&mic.state==MIC_CONNECTING&&mic_requests==1);
    assert(pending_callback&&pending_context==&mic);tap(180,49);assert(page==HOME&&!pending_callback&&audio_out_bluetooth_active());
    swipe(true,1);tap(180,159);assert(page==TUNER&&mic_requests==2&&mic.state==MIC_CONNECTING);
    snap("toolbox-tuner-opening.ppm");swipe(true,1);tap(69,180);assert(a4==440);swipe(false,0);
    mic.state=MIC_LISTENING;mic.rate=8000;mic.pitch=(TunerPitch){.hz=440,.confidence=.98,.rms=1000};rebuild=true;step(0,0,0);
    assert(!strcmp(lv_label_get_text(tune_note),"A4"));snap("toolbox-tuner-live.ppm");
    tap(180,137);assert(mic_mode==1);tap(180,137);assert(mic_mode==2);
    mic.pitch.hz=443;refresh_tuner();assert(strstr(lv_label_get_text(tune_status),"Sharp"));
    step(0,0,0);snap("toolbox-tuner-sharp.ppm");tap(180,292);assert(mic.state==MIC_READY);
    tap(180,49);assert(page==HOME&&mic.state==MIC_OFF&&audio_out_bluetooth_active());
    tap(180,98);assert(page==METRONOME);
    int remote=remote_opens;tap(180,284);for(int i=0;i<100&&remote_opens==remote;++i)usleep(1000);
    assert(remote_opens>remote&&dac_opens==wired);tap(180,49);
    atomic_store(&wireless,false);swipe(true,1);tap(180,159);
    assert(page==TUNER&&mic.state==MIC_ERROR&&!strcmp(mic.message,"Bluetooth not connected")&&mic_requests==2);
    snap("toolbox-bt-tuner.ppm");tap(180,273);assert(page==HOME&&audio_out_bluetooth_active());
    step(1,75,180);step(1,125,180);assert(!done&&lv_obj_get_x(lv_scr_act())==50);
    step(0,125,180);assert(!done);for(int i=0;i<3;i++)step(0,125,180);
    assert(!done&&lv_obj_get_x(lv_scr_act())==0);
    step(1,75,180);step(1,125,180);step(1,185,180);step(1,255,180);step(0,255,180);
    assert(!done);for(int i=0;i<3;i++)step(0,255,180);
    assert(done&&page==HOME&&lv_obj_get_x(lv_scr_act())==360);
    stop_sound();lv_indev_delete(indev);lv_disp_remove(display);lv_mem_free(d.draw_ctx);
    puts("Toolbox touch navigation, controls and keyboard selection passed");
}
