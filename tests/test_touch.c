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
static music_status simulated_status=MUSIC_STOPPED;
static unsigned played,stopped;
static const char *played_path;
static bool fail_play, simulated_beginning=true;
music_status music_get_status(void){return simulated_status;}
void music_stop(void){++stopped;simulated_status=MUSIC_STOPPED;simulated_beginning=true;}
bool music_at_beginning(void){return simulated_beginning&&simulated_status!=MUSIC_FINISHED;}
void music_pause(bool pause){simulated_status=pause?MUSIC_PAUSED:MUSIC_PLAYING;}
#ifdef PLASMA
static VisSnapshot simulated_pcm;
bool music_visual_snapshot(VisSnapshot *s){*s=simulated_pcm;return true;}
#endif
void set_pitch(int n){}
#ifdef TRAINER
void set_fine_pitch(int n){}
static unsigned simulated_position=60000,simulated_duration=240000,seek_calls;
unsigned music_position_ms(void){return simulated_position;}
unsigned music_duration_ms(void){return simulated_duration;}
bool music_seek_available(void){return simulated_status==MUSIC_PLAYING||simulated_status==MUSIC_PAUSED;}
bool music_seek_ms(unsigned pos){assert(pos<=simulated_duration);simulated_position=pos;seek_calls++;return true;}
bool music_seek_failed(void){return false;}
static int simulated_key=21;
int music_get_key(void){return simulated_key;}
void music_clear_key(void){simulated_key=KEY_UNKNOWN;}
static int export_calls;
int music_export(const char *p,int sh,int t){(void)p;assert(sh==201&&t==100);++export_calls;simulated_status=MUSIC_EXPORTED;return 0;}
void music_cancel_export(void){}
void music_export_progress(int *stage,unsigned *value){*stage=HQ_RENDER;*value=0;}
int music_export_result(void){return HQ_OK;}
int hq_export_path(const char *source,int p,int t,char *dest,size_t n){(void)source;return snprintf(dest,n,"Tune%+.2fx%d%%.mp3",p/100.,t)<(int)n?HQ_OK:HQ_INVALID;}
#endif
void set_speed(int n){}
void music_set_attenuation(unsigned v){}
int music_play(disc_hw_audio *a,const char *p){
    if(fail_play){simulated_status=MUSIC_STOPPED;return -1;}
    ++played;played_path=p;simulated_status=MUSIC_PLAYING;simulated_beginning=true;
#ifdef TRAINER
    music_clear_key();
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
    if(lv_disp_get_rotation(d->disp)==LV_DISP_ROT_180)data->point=(lv_point_t){359-px,359-py};
    data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
    check_exit_swipe(d,data);
}
static void step(int down,int x,int y){
    px=x;py=y;pressed=down;
    for(int i=0;i<10;i++){lv_tick_inc(10);lv_timer_handler();}
}
static void swipe_right(void){
    step(1,75,180);step(1,125,180);step(1,185,180);step(1,255,180);step(0,255,180);
    for(int i=0;i<3;i++)step(0,255,180);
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
    atomic_store(&status,READY);
    swipe_right();assert(!done&&!held); /* the playing pad is not an exit control */
    step(1,180,50);step(0,180,50);assert(lv_scr_act()==settings_screen);
    step(1,75,180);step(1,125,180);assert(lv_obj_get_x(lv_scr_act())==50&&!done);
    step(0,125,180);assert(!done&&lv_obj_get_x(lv_scr_act())>0);
    step(0,125,180);step(0,125,180);assert(!done&&lv_obj_get_x(lv_scr_act())==0);
    swipe_right();assert(done&&lv_obj_get_x(lv_scr_act())==360);
    puts("Theremin touch, protected playing pad, settings exit and buttons passed");
#else
    build_ui();
#ifdef TRAINER
    assert(!strcmp(lv_label_get_text(key_label),"Key: Am  >  Am"));
    step(0,180,180);snap("trainer-playback.ppm");
    swipe_trainer(true);assert(swipe_position(trainer_deck)==1&&pitch==0);
    step(1,289,125);step(0,289,125);
    step(1,289,125);step(0,289,125);
    assert(pitch==2&&!strcmp(lv_label_get_text(key_label),"Key: Am  >  Bm"));
    assert(!strcmp(lv_label_get_text(pitch_key_label),"Key: Am  >  Bm"));
    lv_area_t key_area;lv_obj_get_coords(pitch_key_label,&key_area);
    assert(key_area.y1>=0&&key_area.y2<360); /* visible on the pitch page */
    simulated_key=0;refresh();assert(!strcmp(lv_label_get_text(pitch_key_label),"Key: C  >  D"));
    simulated_key=21;refresh();
    snap("trainer-pitch.ppm");
    step(1,180,125);step(0,180,125);
    assert(pitch==0);
    for(int i=0;i<13;i++){step(1,289,125);step(0,289,125);}
    assert(pitch==12&&lv_obj_has_state(buttons[UP],LV_STATE_DISABLED));
    assert(!strcmp(lv_label_get_text(pitch_key_label),"Key: Am  >  Am"));
    for(int i=0;i<25;i++){step(1,71,125);step(0,71,125);}
    assert(pitch==-12&&lv_obj_has_state(buttons[DOWN],LV_STATE_DISABLED));
    assert(!strcmp(lv_label_get_text(pitch_key_label),"Key: Am  >  Am"));
    for(int i=0;i<61;i++){step(1,289,198);step(0,289,198);}
    assert(speed==400&&lv_obj_has_state(buttons[FAST],LV_STATE_DISABLED));
    assert(!strcmp(lv_label_get_text(tempo_label),"400%"));
    snap("trainer-extreme.ppm");
    for(int i=0;i<76;i++){step(1,71,198);step(0,71,198);}
    assert(speed==25&&lv_obj_has_state(buttons[SLOW],LV_STATE_DISABLED));
    assert(!strcmp(lv_label_get_text(tempo_label),"25%"));
    step(1,180,125);step(0,180,125);
    step(1,180,198);step(0,180,198);
    assert(pitch==0&&speed==100);
    step(1,180,271);step(0,180,271);assert(auto_next);
    step(1,180,271);step(0,180,271);assert(!auto_next);
    swipe_trainer(true);assert(swipe_position(trainer_deck)==2);
    step(1,289,125);step(0,289,125);assert(fine==1);
    assert(!strcmp(lv_label_get_text(fine_key_label),"Key: Am  >  Am +1c"));
    for(int i=0;i<51;i++){step(1,289,125);step(0,289,125);}
    assert(fine==50&&lv_obj_has_state(buttons[FINE_UP],LV_STATE_DISABLED));
    for(int i=0;i<101;i++){step(1,71,125);step(0,71,125);}
    assert(fine==-50&&lv_obj_has_state(buttons[FINE_DOWN],LV_STATE_DISABLED));
    step(1,180,125);step(0,180,125);assert(!fine);
    snap("trainer-output.ppm");swipe_trainer(false);assert(swipe_position(trainer_deck)==1);
    swipe_trainer(false);assert(swipe_position(trainer_deck)==0&&!done);
#endif
#ifdef PLASMA
    step(1,180,291);step(0,180,291);assert(!visible);
    step(1,180,180);step(1,213,175);assert(held && dragged && !visible);
    step(0,213,175);assert(!held && !visible);
    swipe_right();assert(!held&&!done&&!visible);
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
    assert(swipe_position(visual_deck)==1&&visible&&!done);
    step(1,180,252);step(0,180,252);assert(auto_next);
    snap("visual-audio.ppm");step(1,180,252);step(0,180,252);assert(!auto_next);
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
    /* Left from playback opens a scrubber, right returns to the same page.
     * Slider drags are never mistaken for horizontal screen swipes. */
    step(1,285,200);step(1,235,200);assert(!done&&lv_obj_get_x(player)==-50);
    step(1,175,200);step(0,105,200);assert(lv_scr_act()==player);
    step(0,105,200);step(0,105,200);
    assert(lv_scr_act()==seek_screen&&lv_obj_get_x(player)==0&&!done);
    assert(lv_slider_get_value(seek_slider)==2500);
    assert(!strcmp(lv_label_get_text(seek_time),"1:00 / 4:00"));
    snap("trainer-seek.ppm");
    step(1,80,166);step(1,270,166);
    assert(seek_dragging&&seek_calls==0&&lv_obj_get_x(seek_screen)==0);
    step(0,270,166);
    assert(!seek_dragging&&seek_calls==1&&simulated_position>180000&&lv_scr_act()==seek_screen);
    unsigned was=simulated_position;
    step(1,75,233);step(0,75,233);assert(seek_calls==2&&simulated_position==was-10000);
    step(1,285,233);step(0,285,233);assert(seek_calls==3&&simulated_position==was);
    step(1,180,233);step(0,180,233);assert(simulated_status==MUSIC_PAUSED);
    step(1,180,233);step(0,180,233);assert(simulated_status==MUSIC_PLAYING);
    step(1,75,115);step(1,125,115);step(1,185,115);step(0,255,115);
    step(0,255,115);step(0,255,115);
    assert(lv_scr_act()==player&&!done&&lv_obj_get_x(seek_screen)==0);
    swipe_trainer(true);assert(swipe_position(trainer_deck)==1);
    step(1,289,125);step(0,289,125);step(1,289,125);step(0,289,125);
    swipe_trainer(true);assert(swipe_position(trainer_deck)==2);
    step(1,289,125);step(0,289,125);assert(fine==1);
    step(1,180,271);step(0,180,271);assert(lv_scr_act()==export_screen);
    assert(!strcmp(lv_label_get_text(export_name),"Tune+2.01x100%.mp3"));
    step(1,180,247);step(0,180,247);assert(export_calls==1);
    step(1,180,309);step(0,180,309);assert(lv_scr_act()==player);
#endif
    assert(!auto_next);
    index_now=12;start_track();
    unsigned started=played;
    lv_event_send(buttons[PLAY],LV_EVENT_CLICKED,NULL);
    assert(music_get_status()==MUSIC_PAUSED&&played==started&&!advance_on_finish());
    lv_event_send(buttons[PLAY],LV_EVENT_CLICKED,NULL);
    assert(music_get_status()==MUSIC_PLAYING&&played==started);
    simulated_beginning=false;
    lv_event_send(buttons[PREV],LV_EVENT_CLICKED,NULL);
    assert(index_now==12&&played==started+1&&music_get_status()==MUSIC_PLAYING);
    lv_event_send(buttons[PREV],LV_EVENT_CLICKED,NULL);
    assert(index_now==11&&played==started+2&&music_get_status()==MUSIC_PLAYING);
    lv_event_send(buttons[NEXT],LV_EVENT_CLICKED,NULL);
    assert(index_now==12&&played==started+3&&music_get_status()==MUSIC_PLAYING);
    items[13].path="/Music/Readme.txt";
    index_now=12;start_track();
    unsigned before=played;
    simulated_status=MUSIC_FINISHED;
    assert(!advance_on_finish()&&played==before&&index_now==12);
    auto_next=true;
    assert(!advance_on_finish()); /* not retroactive */
    start_track();before=played;
    simulated_status=MUSIC_FINISHED;
    assert(advance_on_finish()&&index_now==14&&played==before+1&&played_path==items[14].path);
    simulated_status=MUSIC_FINISHED;
    assert(advance_on_finish()&&index_now==15&&played==before+2);
    simulated_status=MUSIC_FINISHED;
    assert(!advance_on_finish()&&!advance_on_finish()&&index_now==15&&played==before+2);
    index_now=12;start_track();stop_track();simulated_status=MUSIC_FINISHED;
    assert(!advance_on_finish()&&index_now==12);
    start_track();simulated_status=MUSIC_OUTPUT_ERROR;
    assert(!advance_on_finish()&&index_now==12);
    start_track();simulated_status=MUSIC_FINISHED;fail_play=true;
    assert(advance_on_finish()&&index_now==14&&!track_pending);
    assert(!advance_on_finish());fail_play=false;
#ifdef TRAINER
    index_now=12;start_track();lv_scr_load(export_screen);
    simulated_status=MUSIC_FINISHED;
    assert(!advance_on_finish()&&index_now==12);
    swipe_right();assert(!done);lv_scr_load(player);
#else
    controls(true);
#endif
    /* Exercise 180-degree rotation used by firmware: the mock input supplies
       raw device coordinates, the recognizer and LVGL see logical right. */
    lv_disp_set_rotation(lv_disp_get_default(),LV_DISP_ROT_180);
    step(1,285,180);step(1,75,180);step(0,75,180);assert(!done); /* left */
    step(1,75,240);step(1,185,160);step(0,255,100);assert(!done); /* diagonal */
    /* A swipe over the entire Auto next button must not toggle it. */
#ifdef TRAINER
    swipe_go(trainer_deck,1);int exit_y=271;
#else
    swipe_go(visual_deck,1);int exit_y=252;
#endif
    bool was_auto=auto_next;
    step(1,75,exit_y);step(1,125,exit_y);
    assert(!done&&lv_obj_get_x(lv_scr_act())==50);
    assert(lv_color_to32(screen_copy[180*360+10])==lv_color_to32(lv_color_black()));
    step(0,125,exit_y);assert(!done&&lv_obj_get_x(lv_scr_act())>0);
    step(0,125,exit_y);step(0,125,exit_y);
    assert(!done&&lv_obj_get_x(lv_scr_act())==0&&auto_next==was_auto);
    step(1,75,exit_y);step(1,125,exit_y);step(1,185,exit_y);
    assert(!done&&lv_obj_get_x(lv_scr_act())==110);
    step(0,255,exit_y);assert(!done&&lv_obj_get_x(lv_scr_act())>180);
    step(0,255,exit_y);step(0,255,exit_y);
    assert(done&&lv_obj_get_x(lv_scr_act())==360&&auto_next==was_auto);
    puts("Player touch, drag, auto-next and rotated right-exit passed");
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
