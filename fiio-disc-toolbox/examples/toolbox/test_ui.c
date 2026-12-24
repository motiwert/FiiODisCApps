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
    (void)d;data->point=(lv_point_t){px,py};data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void step(int down,int x,int y){
    px=x;py=y;pressed=down;
    for(int i=0;i<8;++i){if(rebuild)build_ui();lv_tick_inc(10);lv_timer_handler();}
}
static void tap(int x,int y){step(1,x,y);step(0,x,y);}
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
    tap(180,92);assert(page==METRONOME);tap(294,131);assert(bpm==101);tap(180,301);assert(playing);
    tap(180,301);assert(!playing);snap("toolbox-metronome.ppm");
    tap(127,48);assert(page==HOME);
    tap(180,131);assert(page==WHISTLE);tap(180,125);assert(instrument==1);
    tap(233,175);assert(selected_note==1);
    tap(127,218);assert(selected_note==2);
    tap(233,218);assert(selected_note==3);
    tap(259,48);assert(volume==3);tap(177,48);assert(volume==2);
    snap("toolbox-whistle.ppm");
    tap(274,125);assert(instrument==2);
    tap(285,204);assert(chromatic_note%12==7); /* G */
    int old=chromatic_note;tap(294,279);assert(chromatic_note==old+12);
    snap("toolbox-chromatic.ppm");
    tap(86,125);assert(instrument==0);tap(264,218);assert(selected_note==5);
    snap("toolbox-guitar-tuning.ppm");tap(129,314);assert(page==WHISTLE_SETTINGS);
    tap(294,156);assert(a4==441);tap(127,48);assert(page==WHISTLE);
    tap(127,48);
    tap(180,170);assert(page==SCALES);tap(280,241); /* outside controls; no change */
    snap("toolbox-scale.ppm");tap(127,48);
    tap(180,209);assert(page==CHORDS);tap(294,119);assert(root==1);
    snap("toolbox-keys.ppm");tap(80,290);assert(view==1&&shape_count>0);
    snap("toolbox-guitar.ppm");tap(233,324);assert(page==FINDER);
    tap(69,200);assert(selected_mask&1);snap("toolbox-finder.ppm");
    tap(127,48);assert(page==CHORDS);tap(127,48);assert(page==HOME);
    tap(180,248);assert(page==FIFTHS);tap(235,88);assert(circle==1);
    snap("toolbox-fifths.ppm");tap(180,38);assert(page==HOME);
    /* Select BT playback and verify the audio worker opens a remote stream
       without opening/attenuating the wired DAC. */
    tap(115,289);assert(audio_out_bluetooth_active());
    tap(180,92);assert(page==METRONOME);int wired=dac_opens;
    tap(259,48);assert(bt_volume==3&&volume==2);
    tap(180,301);for(int i=0;i<100&&!remote_opens;++i)usleep(1000);
    assert(remote_opens&&dac_opens==wired);
    tap(127,48);assert(page==HOME&&!playing);
    /* Tuner reuses the paired link, and Back cancels a pending microphone request. */
    tap(245,289);assert(page==TUNER&&audio_out_bluetooth_active()&&mic.state==MIC_CONNECTING&&mic_requests==1);
    assert(pending_callback&&pending_context==&mic);
    tap(127,48);assert(page==HOME&&!pending_callback&&audio_out_bluetooth_active());
    tap(245,289);assert(page==TUNER&&mic_requests==2&&mic.state==MIC_CONNECTING);
    snap("toolbox-tuner-opening.ppm");
    tap(177,48);assert(a4==440);
    mic.state=MIC_LISTENING;mic.rate=8000;mic.pitch=(TunerPitch){.hz=440,.confidence=.98,.rms=1000};rebuild=true;step(0,0,0);
    assert(!strcmp(lv_label_get_text(tune_note),"A4"));snap("toolbox-tuner-live.ppm");
    tap(180,126);assert(mic_mode==1);tap(180,126);assert(mic_mode==2);
    mic.pitch.hz=443;refresh_tuner();assert(strstr(lv_label_get_text(tune_status),"Sharp"));
    step(0,0,0);snap("toolbox-tuner-sharp.ppm");tap(133,323);assert(mic.state==MIC_READY);
    tap(127,48);assert(page==HOME&&mic.state==MIC_OFF&&audio_out_bluetooth_active());
    tap(180,92);assert(page==METRONOME);
    int remote=remote_opens;tap(180,301);for(int i=0;i<100&&remote_opens==remote;++i)usleep(1000);
    assert(remote_opens>remote&&dac_opens==wired);tap(127,48);
    atomic_store(&wireless,false);tap(245,289);
    assert(page==TUNER&&mic.state==MIC_ERROR&&!strcmp(mic.message,"Bluetooth not connected")&&mic_requests==2);
    snap("toolbox-bt-tuner.ppm");
    tap(180,284);assert(page==HOME&&audio_out_bluetooth_active()); /* Bluetooth menu shortcut */
    stop_sound();lv_indev_delete(indev);lv_disp_remove(display);lv_mem_free(d.draw_ctx);
    puts("Toolbox touch navigation, controls and keyboard selection passed");
}
