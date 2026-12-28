/* The real System Tools page callbacks and LVGL button geometry on a host. */
static char root[]="ui-root-XXXXXX";
#define SCAN_ROOT root
#define CARD_ROOT root
#define main device_main
#include "main.c"
#undef main
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){(void)a;(void)b;(void)c;return true;}
static int px,py;
static bool pressed;
static uint32_t ticks;
static lv_color_t rendered[360*360];
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *p)
{
    for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)rendered[y*360+x]=*p++;
    lv_disp_flush_ready(d);
}
static void input(lv_indev_drv_t *d,lv_indev_data_t *data)
{
    static ExitSwipe g;
    data->point=(lv_point_t){px,py};data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
    if(exit_swipe_feed(&g,d,data,!running&&page!=TOUCH))done=1;
}
static void step(bool down,int x,int y)
{
    pressed=down;px=x;py=y;
    for(int i=0;i<8;i++){if(dirty)draw();lv_tick_inc(10);ticks+=10;lv_timer_handler();}
    poll_activity();if(dirty)draw();
}
static void tap(int x,int y){step(true,x,y);step(false,x,y);}
static void snap(const char *name)
{
    if(dirty)draw();lv_refr_now(NULL);
    FILE *f=fopen(name,"wb");assert(f);fputs("P6\n360 360\n255\n",f);
    for(int i=0;i<360*360;i++){
        uint32_t c=lv_color_to32(rendered[i]);fputc(c>>16&255,f);fputc(c>>8&255,f);fputc(c&255,f);
    }
    fclose(f);
}
int main(void)
{
    assert(mkdtemp(root));char p[128];snprintf(p,sizeof p,"%s/dev",root);assert(!mkdir(p,0700));
    snprintf(p,sizeof p,"%s/dev/snd",root);assert(!mkdir(p,0700));
    snprintf(touch_path,sizeof touch_path,"%s/touch",root);
    FILE *f=fopen(touch_path,"wb");assert(f);
    struct input_event events[]={
      {.type=EV_ABS,.code=ABS_MT_POSITION_X,.value=20},{.type=EV_SYN,.code=SYN_MT_REPORT},
      {.type=EV_ABS,.code=ABS_MT_POSITION_X,.value=40},{.type=EV_SYN,.code=SYN_MT_REPORT},
      {.type=EV_SYN,.code=SYN_REPORT}};
    assert(fwrite(events,sizeof events,1,f)==1);fclose(f);
    lv_init();lv_disp_draw_buf_t buffer;lv_disp_draw_buf_init(&buffer,pixels,NULL,360*360);
    lv_disp_drv_t d;lv_disp_drv_init(&d);d.draw_buf=&buffer;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;
    lv_disp_t *disp=lv_disp_drv_register(&d);assert(disp);
    lv_indev_drv_t driver;lv_indev_drv_init(&driver);driver.type=LV_INDEV_TYPE_POINTER;driver.read_cb=input;
    lv_indev_t *ind=lv_indev_drv_register(&driver);assert(ind);
    build_ui();step(false,0,0);snap("system-home.ppm");
    tap(180,119);assert(page==SCAN&&scanned&&!scan.captures);snap("system-scan.ppm");
    tap(180,270);assert(strstr(notice,"Saved system-report-0001.txt"));
    tap(180,48);assert(page==HOME);
    tap(180,173);assert(page==AUDIO_CHOICE);tap(180,168);assert(page==CAPTURE_LIST&&!scan.captures);snap("system-no-input.ppm");
    snprintf(p,sizeof p,"%s/dev/snd/pcmC2D1c",root);f=fopen(p,"w");assert(f);fclose(f);
    tap(180,240);assert(page==CAPTURE_LIST&&scan.captures==1);snap("system-device.ppm");
    tap(180,240);
    for(unsigned i=0;i<1000&&running;i++){usleep(1000);poll_activity();}
    if(dirty)draw();
    assert(page==CAPTURE_RESULT&&atomic_load(&capture.frames)==661500);snap("system-result.ppm");
    tap(180,247);assert(strstr(notice,"Saved system-report-0002.txt"));
    tap(180,48);assert(page==CAPTURE_LIST);
    tap(180,295);
    for(unsigned i=0;i<1000&&running;i++){usleep(1000);poll_activity();}
    if(dirty)draw();
    assert(page==CAPTURE_RESULT&&atomic_load(&capture.frames)==441000&&capture.filename[0]);
    snap("system-recorded.ppm");
    tap(180,48);assert(page==CAPTURE_LIST);tap(180,48);assert(page==AUDIO_CHOICE);tap(180,48);assert(page==HOME);
    tap(180,281);assert(page==TOUCH&&touch_fd>=0&&touch_state.peak==2);snap("system-touch.ppm");
    tap(180,306);assert(strstr(notice,"Saved system-report-0003.txt"));
    tap(180,48);assert(page==HOME&&touch_fd==-1);
    bt.script="./mock-radio.sh";
    tap(180,227);assert(page==BT_CHOICE);snap("system-bt-choice.ppm");tap(180,166);assert(page==BT_MENU);
    for(unsigned i=0;i<3000&&bt.busy;i++){usleep(1000);poll_activity();}
    assert(!bt.busy&&bt.count==1);snap("system-bt-devices.ppm");
    tap(180,176);
    for(unsigned i=0;i<3000&&bt.busy;i++){usleep(1000);poll_activity();}
    assert(bt.connected[0]);snap("system-bt-connected.ppm");
    tap(180,255);
    for(unsigned i=0;i<3000&&(bt.busy||running||page==BT_MENU);i++){usleep(1000);poll_activity();}
    assert(page==CAPTURE_RESULT&&capture.bluetooth&&atomic_load(&capture.frames)==160000);
    snap("system-bt-result.ppm");
    tap(180,247);assert(strstr(notice,"Saved system-report-0004.txt"));
    tap(180,48);assert(page==BT_MENU);tap(180,48);assert(page==BT_CHOICE);
    rx.script="./mock-receiver.sh";
    f=fopen("rx-wait","w");assert(f);fclose(f);
    tap(180,234);assert(page==RX_MENU);
    for(unsigned i=0;i<7000&&(start_rx_pending||!rx.diagnostics[0]);i++){usleep(1000);poll_activity();}
    assert(rx.busy&&strstr(rx.diagnostics,"Local Audio Sink UUID registered"));snap("system-rx-wait.ppm");
    tap(180,237);assert(strstr(notice,"Saved system-report-0005.txt"));
    tap(180,288);assert(page==BT_CHOICE);unlink("rx-wait");
    tap(180,234);assert(page==RX_MENU);
    for(unsigned i=0;i<7000&&(start_rx_pending||rx.busy);i++){usleep(1000);poll_activity();}
    assert(!bt.pid&&rx.pid&&rx.connected[0]);snap("system-rx-ready.ppm");
    tap(180,276);
    for(unsigned i=0;i<5000&&(rx.busy||running||page==RX_MENU);i++){usleep(1000);poll_activity();}
    assert(page==CAPTURE_RESULT&&capture.receiver&&atomic_load(&capture.frames)==480000);
    snap("system-rx-result.ppm");tap(180,247);assert(strstr(notice,"Saved system-report-0006.txt"));
    char reportpath[128];snprintf(reportpath,sizeof reportpath,"%s/System Tools/system-report-0006.txt",root);
    f=fopen(reportpath,"r");assert(f);char reporttext[REPORT_SIZE+1];
    size_t reportlen=fread(reporttext,1,REPORT_SIZE,f);reporttext[reportlen]=0;fclose(f);
    assert(strstr(reporttext,"Receiver service diagnostics")&&strstr(reporttext,"Local Audio Sink UUID registered"));
    tap(180,48);assert(page==RX_MENU);tap(180,48);assert(page==BT_CHOICE);
    bt_close(&rx);tap(180,48);assert(page==HOME);
        const char *dirs[]={"sys","sys/class","sys/class/usb_role","sys/class/usb_role/test","sys/class/udc","sys/class/udc/test","proc","proc/asound","proc/asound/card2"};
    for(unsigned i=0;i<sizeof dirs/sizeof *dirs;i++){snprintf(p,sizeof p,"%s/%s",root,dirs[i]);assert(!mkdir(p,0700));}
    snprintf(p,sizeof p,"%s/sys/class/usb_role/test/role",root);f=fopen(p,"w");assert(f);fputs("device\n",f);fclose(f);
    snprintf(p,sizeof p,"%s/sys/class/udc/test/state",root);f=fopen(p,"w");assert(f);fputs("powered\n",f);fclose(f);
    tap(180,173);assert(page==AUDIO_CHOICE);tap(180,239);assert(page==USB_MENU);snap("system-usb.ppm");
    tap(180,218);assert(page==USB_CONFIRM);snap("system-usb-confirm.ppm");tap(180,270);assert(page==USB_MENU&&!usb_role.changed&&strstr(usb_role.message,"port not confirmed idle"));
    snap("system-usb-blocked.ppm");tap(241,265);assert(strstr(notice,"Saved system-report-0007.txt"));
    snprintf(reportpath,sizeof reportpath,"%s/System Tools/system-report-0007.txt",root);
    f=fopen(reportpath,"r");assert(f);reportlen=fread(reporttext,1,REPORT_SIZE,f);reporttext[reportlen]=0;fclose(f);
    assert(strstr(reporttext,"UDC safety check: powered; confirmed idle: no")&&strstr(reporttext,"Advanced USB diagnostics"));
    snprintf(p,sizeof p,"%s/sys/class/udc/test/state",root);f=fopen(p,"w");assert(f);fputs("not attached\n",f);fclose(f);
    tap(111,265);tap(180,218);assert(page==USB_CONFIRM);tap(180,270);assert(page==USB_MENU&&usb_role.changed);snap("system-usb-host.ppm");
    tap(180,311);assert(page==CAPTURE_LIST&&usb_only&&!capture_count());snap("system-usb-no-input.ppm");
    tap(180,48);assert(page==USB_MENU);
    snprintf(p,sizeof p,"%s/proc/asound/card2/usbid",root);f=fopen(p,"w");assert(f);fputs("1234:abcd\n",f);fclose(f);
    tap(111,265);assert(scan.usb_captures==1);snap("system-usb-detected.ppm");
    tap(180,311);assert(page==CAPTURE_LIST&&usb_only&&capture_count()==1);tap(180,240);
    for(unsigned i=0;i<1000&&running;i++){usleep(1000);poll_activity();}
    assert(page==CAPTURE_RESULT&&capture.device.usb&&atomic_load(&capture.frames)==661500);
    if(dirty)draw();tap(180,247);assert(strstr(notice,"Saved system-report-0008.txt"));
    tap(180,48);assert(page==CAPTURE_LIST);tap(180,48);assert(page==USB_MENU);tap(180,218);assert(!usb_role.changed&&!strcmp(usb_role.role,"device"));
    tap(180,48);assert(page==AUDIO_CHOICE);tap(180,48);assert(page==HOME);
    step(true,75,180);step(true,125,180);step(true,185,180);step(true,255,180);
    step(false,255,180);for(int i=0;i<4;i++)step(false,255,180);
    assert(done&&lv_obj_get_x(lv_scr_act())==360);
    lv_indev_delete(ind);lv_disp_remove(disp);lv_mem_free(d.draw_ctx);
    puts("System Tools: simulated scan, report, hot-plug rescan, live capture, touch test and animated exit passed");
}
