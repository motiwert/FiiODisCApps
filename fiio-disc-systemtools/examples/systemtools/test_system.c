#include "diagnostics.h"
#include "capture.h"
#include "usb_role.h"
#include "usb_diag.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

static void dir(const char *p){assert(mkdir(p,0700)==0);}
static void file(const char *p,const char *s){FILE *f=fopen(p,"w");assert(f);assert(fputs(s,f)>=0);assert(!fclose(f));}
static void ev(TouchState *s,unsigned type,unsigned code,int value)
{
    struct input_event e={.type=type,.code=code,.value=value};touch_event(s,&e);
}
static uint32_t le32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(void)
{
    char root[]="test-root-XXXXXX";assert(mkdtemp(root));assert(!chdir(root));
    dir("proc");dir("proc/asound");dir("proc/asound/card2");dir("proc/asound/card2/pcm1c");
    dir("sys");dir("sys/bus");dir("sys/bus/usb");dir("sys/bus/usb/devices");dir("sys/bus/usb/drivers");
    dir("sys/bus/usb/devices/1-1");dir("sys/bus/usb/devices/1-1:1.0");
    dir("sys/bus/usb/drivers/snd-usb-audio");
    file("sys/bus/usb/devices/1-1/idVendor","1234\n");file("sys/bus/usb/devices/1-1/idProduct","abcd\n");
    file("sys/bus/usb/devices/1-1/product","Mock USB audio\n");
    file("sys/bus/usb/devices/1-1:1.0/bInterfaceClass","01\n");
    file("sys/bus/usb/devices/1-1:1.0/bInterfaceSubClass","02\n");
    file("proc/asound/cards","2 [Test] : USB Audio\n");
    file("proc/asound/pcm","02-01: Mock mic : capture 1\n");
    file("proc/asound/card2/pcm1c/info","name: Mock mic\n");file("proc/asound/card2/usbid","1234:abcd\n");
    dir("boot");struct utsname u;assert(!uname(&u));char config[300];snprintf(config,sizeof config,"boot/config-%s",u.release);
    file(config,"CONFIG_USB=y\nCONFIG_SND_USB_AUDIO=m\n");
    dir("dev");dir("dev/snd");file("dev/snd/pcmC0D3p","");file("dev/snd/pcmC2D1c","");file("dev/snd/pcmC4D0cbad","");
    file("dev/snd/controlC2","");dir("card");dir("card2");
    Scan s;scan_system(&s,".",NULL);
    assert(s.usb_devices==1&&s.usb_audio==1&&s.usb_driver&&s.audio_config&&s.config_known);
    assert(s.captures==1&&s.usb_captures==1&&s.devices[0].usb&&s.playback==1&&s.devices[0].card==2&&s.devices[0].device==1);
    assert(!strcmp(s.devices[0].name,"Mock mic")&&strstr(s.text,"1234:abcd")&&strstr(s.text,"CONFIG_SND_USB_AUDIO=m"));
    char name[80];assert(!save_report(&s,"card",name,sizeof name)&&!strcmp(name,"system-report-0001.txt"));
    assert(!save_report(&s,"card",name,sizeof name)&&!strcmp(name,"system-report-0002.txt"));
    assert(!symlink("../card/System Tools","card2/System Tools"));
    assert(save_report(&s,"card2",name,sizeof name)!=0);
    assert(!unlink("dev/snd/pcmC2D1c"));scan_system(&s,".",NULL);assert(!s.captures&&s.playback==1);
    dir("sys/class");dir("sys/class/usb_role");dir("sys/class/usb_role/test");
    dir("sys/class/udc");dir("sys/class/udc/test");
    const char *rolepath="sys/class/usb_role/test/role",*statepath="sys/class/udc/test/state";
    file(rolepath,"device\n");file(statepath,"configured\n");
    UsbRole usb={0};usb_role_probe(&usb,".");assert(!strcmp(usb.role,"device")&&!usb.unattached);
    assert(!usb_role_host(&usb,".")&&!usb.changed);
    file(statepath,"powered\n");
    assert(!usb_role_host(&usb,".")&&!usb.changed&&!strcmp(usb.udc_state,"powered"));
    dir("sys/class/typec");dir("sys/class/typec/port0");
    file("sys/class/typec/port0/data_role","[device] host\n");
    dir("sys/class/extcon");dir("sys/class/extcon/extcon0");
    file("sys/class/extcon/extcon0/state","USB=0\nUSB-HOST=0\n");
    dir("sys/class/power_supply");dir("sys/class/power_supply/usb");
    file("sys/class/power_supply/usb/online","0\n");
    dir("sys/class/regulator");dir("sys/class/regulator/regulator0");
    file("sys/class/regulator/regulator0/name","usb-vbus\n");
    file("sys/class/regulator/regulator0/state","disabled\n");
    file("proc/interrupts","17: 3 dwc_otg\n18: 1 unrelated\n");
    file("proc/modules","snd_usb_audio 999 0 - Live 0000\nprivate-module 1 1 - Live 0000\n");
    FILE *kernel=fopen("test-usb-kernel-log.txt","w");assert(kernel);
    fputs("usb oldest record\n",kernel);
    for(unsigned i=0;i<70;i++)fprintf(kernel,"[ %u.0 ] dwc_otg state %u\n",i,i);
    fputs("usb serial number PRIVATE-USB-ID\nnot relevant PRIVATE-UNRELATED\n[ 99 ] vbus unavailable\n",kernel);
    fclose(kernel);
    scan_system(&s,".",NULL);usb_diag_append(&s,".");
    assert(strstr(s.text,"Advanced USB diagnostics"));
    assert(strstr(s.text,"/state: powered")&&strstr(s.text,"data_role: [device] host")&&strstr(s.text,"USB-HOST=0"));
    assert(strstr(s.text,"/usb/online: 0")&&strstr(s.text,"usb-vbus")&&strstr(s.text,"state: disabled"));
    assert(strstr(s.text,"17: 3 dwc_otg")&&strstr(s.text,"snd_usb_audio")&&strstr(s.text,"[ 99 ] vbus unavailable"));
    assert(!strstr(s.text,"PRIVATE-USB-ID")&&!strstr(s.text,"PRIVATE-UNRELATED")&&!strstr(s.text,"usb oldest record")&&!strstr(s.text,"private-module"));
    usb_role_probe(&usb,".");assert(!strcmp(usb.role,"device")&&!strcmp(usb.udc_state,"powered")&&!usb.unattached);
    file(statepath,"not attached\n");assert(usb_role_host(&usb,".")&&usb.changed&&!strcmp(usb.role,"host"));
    assert(usb_role_restore(&usb)&&!usb.changed&&!strcmp(usb.role,"device"));
    file(rolepath,"host\n");assert(usb_role_host(&usb,".")&&!usb.changed&&usb_role_restore(&usb));
    /* Type B multi-touch tracking. */
    TouchState t;touch_reset(&t,2,true);
    ev(&t,EV_ABS,ABS_MT_SLOT,0);ev(&t,EV_ABS,ABS_MT_TRACKING_ID,4);
    ev(&t,EV_ABS,ABS_MT_SLOT,1);ev(&t,EV_ABS,ABS_MT_TRACKING_ID,9);ev(&t,EV_SYN,SYN_REPORT,0);
    assert(t.contacts==2&&t.peak==2);
    ev(&t,EV_ABS,ABS_MT_TRACKING_ID,-1);ev(&t,EV_SYN,SYN_REPORT,0);assert(t.contacts==1&&t.peak==2);
    ev(&t,EV_SYN,SYN_DROPPED,0);ev(&t,EV_ABS,ABS_MT_TRACKING_ID,5);ev(&t,EV_SYN,SYN_REPORT,0);assert(t.contacts==0&&t.peak==2);
    /* Type A per-contact frames and single touch. */
    touch_reset(&t,0,true);
    for(unsigned i=0;i<2;i++){ev(&t,EV_ABS,ABS_MT_POSITION_X,100+i);ev(&t,EV_SYN,SYN_MT_REPORT,0);}
    ev(&t,EV_SYN,SYN_REPORT,0);assert(t.contacts==2&&t.peak==2);
    ev(&t,EV_SYN,SYN_REPORT,0);assert(!t.contacts);
    touch_reset(&t,0,false);ev(&t,EV_KEY,BTN_TOUCH,1);ev(&t,EV_SYN,SYN_REPORT,0);assert(t.contacts==1);
    ev(&t,EV_KEY,BTN_TOUCH,0);ev(&t,EV_SYN,SYN_REPORT,0);assert(!t.contacts&&t.peak==1);
    /* Live and WAV capture via simulated ALSA, partial reads and recovery. */
    Capture c;CaptureDevice dev={.card=2,.device=1,.name="Mock mic"};
    capture_init(&c,dev,"card",true);capture_run(&c);
    assert(atomic_load(&c.done)&&atomic_load(&c.rate)==44100&&atomic_load(&c.channels)==1&&atomic_load(&c.bits)==16);
    assert(atomic_load(&c.frames)==441000&&atomic_load(&c.max_peak)==500&&atomic_load(&c.overruns)==1);
    assert(!strcmp(c.status,"Capture completed")&&!strcmp(c.filename,"capture-test-0001.wav"));
    FILE *f=fopen("card/System Tools/capture-test-0001.wav","rb");assert(f);
    unsigned char h[44];assert(fread(h,1,44,f)==44&&!memcmp(h,"RIFF",4)&&!memcmp(h+8,"WAVEfmt ",8));
    assert(le32(h+24)==44100&&le32(h+40)==882000&&le32(h+4)==882036);
    assert(!fseek(f,0,SEEK_END)&&ftell(f)==882044);fclose(f);
    capture_init(&c,dev,"card",false);capture_run(&c);
    assert(!c.filename[0]&&atomic_load(&c.frames)==661500&&atomic_load(&c.max_peak)==500);
    capture_init(&c,dev,"card",true);atomic_store(&c.cancel,true);capture_run(&c);assert(!strcmp(c.status,"Canceled")&&!c.filename[0]);
    dev.card=dev.device=9;capture_init(&c,dev,"card",true);capture_run(&c);assert(strstr(c.status,"Cannot open")&&!c.filename[0]);
    int32_t stereo[]={INT32_MIN,INT32_MAX/2,0,0};
    measure_frames(&c,stereo,2,2,32);assert(atomic_load(&c.peak_l)==1000&&atomic_load(&c.peak_r)==499);
    puts("System Tools: USB/ALSA scan, secure unique reports, touch A/B/single, ALSA capture, WAV, errors and cancellation passed");
}
