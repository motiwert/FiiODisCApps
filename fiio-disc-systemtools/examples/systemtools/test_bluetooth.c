#include "bluetooth.h"
#include "capture.h"
#include "bt_prefs.h"
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>

#define ADDRESS "12:34:56:78:9A:BC"
#define RX_SOURCE "/org/bluealsa/hci0/dev_12_34_56_78_9A_BC/a2dpsnk/source"
#define SOURCE "/org/bluealsa/hci0/dev_12_34_56_78_9A_BC/hfpag/source"
static void idle(Bluetooth *b){
    for(unsigned i=0;i<3000&&b->busy;i++){bt_poll(b);usleep(1000);}
    assert(!b->busy);
}
int main(void){
    char root[]="bt-root-XXXXXX";assert(mkdtemp(root));
    char path[128];snprintf(path,sizeof path,"%s/apps",root);assert(!mkdir(path,0700));
    FILE *f=fopen("mock-radio.sh","w");assert(f);
    fputs("#!/bin/sh\n"
          "trap 'exit 0' TERM\n"
          "printf 'READY\\t\\n'\n"
          "while read -r op addr rest; do\n"
          "case $op in\n"
          "resume) if [ -f delay ]; then sleep 1; fi; if [ -f fail ]; then printf 'STATUS\\tReconnect failed\\n'; else printf 'LINK\\t" ADDRESS "\\nPROFILE\\tHandsfree (test)\\nROW\\t" ADDRESS "\\tpaired\\tTest headset\\nSTATUS\\tConnected\\n'; fi;;\n"
          "scan) printf 'ROW\\t" ADDRESS "\\tpaired\\tTest headset\\nSTATUS\\tSelect a device\\n';;\n"
          "connect) printf 'LINK\\t" ADDRESS "\\nPROFILE\\tHandsfree (test)\\nSTATUS\\tConnected\\n';;\n"
          "mic) if [ -f nomic ]; then printf 'MIC_ERROR\\tNo compatible headset mic\\n'; else printf 'MIC\\t" SOURCE "\\t16000\\n'; fi;;\n"
          "disconnect) printf 'LINK\\t\\nSTATUS\\tDisconnected\\n';;\n"
          "esac; printf 'DONE\\t\\n'; done\n",f);
    fclose(f);
    Bluetooth b;bt_init(&b,root,"./mock-radio.sh");
    assert(bt_start(&b));idle(&b);assert(b.count==1&&!b.connected[0]);
    bt_connect(&b,0);idle(&b);assert(!strcmp(b.connected,ADDRESS)&&strstr(b.profiles,"Handsfree"));
    assert(bt_mic(&b));idle(&b);assert(b.mic_ready&&b.rate==16000&&!strcmp(b.pcm,SOURCE));
    Capture cap;capture_init_bt(&cap,b.pcm,b.rate,root,true);capture_run_bt(&cap);
    assert(atomic_load(&cap.done)&&atomic_load(&cap.frames)==160000&&atomic_load(&cap.rate)==16000);
    assert(atomic_load(&cap.channels)==1&&atomic_load(&cap.max_peak)>0&&cap.filename[0]);
    snprintf(path,sizeof path,"%s/System Tools/%s",root,cap.filename);
    f=fopen(path,"rb");assert(f);unsigned char h[44];assert(fread(h,1,44,f)==44);
    assert(!memcmp(h,"RIFF",4)&&h[22]==1&&h[24]==0x80&&h[25]==0x3e&&h[34]==16);
    assert(!fseek(f,0,SEEK_END)&&ftell(f)==320044);fclose(f);
    f=fopen("nomic","w");assert(f);fclose(f);
    assert(bt_mic(&b));idle(&b);assert(!b.rate&&strstr(b.mic_error,"No compatible"));unlink("nomic");
    bt_close(&b);
    char address[18];int volume;assert(bt_pref_load(root,address,&volume)&&!strcmp(address,ADDRESS));
    assert(bt_start(&b)&&b.reconnecting);idle(&b);assert(!strcmp(b.connected,ADDRESS));bt_close(&b);
    f=fopen("fail","w");assert(f);fclose(f);
    assert(bt_start(&b)&&b.reconnecting);idle(&b);assert(!b.connected[0]&&b.count==1);bt_close(&b);unlink("fail");
    assert(bt_start(&b)&&b.reconnecting);bt_cancel(&b);idle(&b);assert(!b.connected[0]&&b.count==1);
    bt_connect(&b,0);idle(&b);bt_disconnect(&b);idle(&b);assert(!b.connected[0]&&!bt_pref_load(root,address,&volume));
    bt_close(&b);
    f=fopen("mock-receiver.sh","w");assert(f);
    fputs("#!/bin/sh\n"
          "trap 'exit 0' TERM\n"
          "while read -r op addr rest; do\n"
          "case $op in\n"
          "LISTEN) printf 'DIAG\\tLocal Audio Sink UUID registered\\nSTATUS\\tAudio sink ready; pair from PC\\n'; if [ -f rx-wait ]; then sleep 30; fi; printf 'RECEIVER\\t" ADDRESS "\\t" RX_SOURCE "\\t44100\\tS16_LE\\tSBC\\tTest sender\\n';;\n"
          "CHECK) if [ -f rx-fail ]; then printf 'ERROR\\tBluetooth source not ready\\n'; else printf 'RECEIVER\\t" ADDRESS "\\t" RX_SOURCE "\\t48000\\tS24_LE\\tAAC\\tTest sender\\n'; fi;;\n"
          "esac; done\n",f);
    fclose(f);
    Bluetooth r;bt_init(&r,root,"./mock-receiver.sh");
    assert(rx_start(&r));idle(&r);assert(!strcmp(r.connected,ADDRESS)&&r.rate==44100&&!strcmp(r.codec,"SBC")&&strstr(r.diagnostics,"Local Audio Sink UUID registered"));
    assert(rx_check(&r));idle(&r);assert(r.mic_ready&&r.rate==48000&&!strcmp(r.format,"S24_LE"));
    capture_init_rx(&cap,r.pcm,r.rate,r.format,r.codec,root,true);capture_run_bt(&cap);
    assert(atomic_load(&cap.done)&&atomic_load(&cap.frames)==480000&&atomic_load(&cap.channels)==2&&atomic_load(&cap.bits)==24);
    assert(atomic_load(&cap.max_l)>0&&atomic_load(&cap.max_r)>atomic_load(&cap.max_l));
    snprintf(path,sizeof path,"%s/System Tools/%s",root,cap.filename);
    f=fopen(path,"rb");assert(f);assert(fread(h,1,44,f)==44&&h[22]==2&&h[34]==24);
    unsigned char sample[6];assert(fread(sample,1,6,f)==6&&!memcmp(sample,"123567",6));
    assert(!fseek(f,0,SEEK_END)&&ftell(f)==2880044);fclose(f);
    const char *formats[]={"S16_LE","S24_3LE","S32_LE"};const unsigned bits[]={16,24,32};
    for(unsigned i=0;i<3;i++){
        capture_init_rx(&cap,RX_SOURCE,44100,formats[i],"SBC",root,false);capture_run_bt(&cap);
        assert(atomic_load(&cap.frames)==661500&&atomic_load(&cap.bits)==bits[i]&&atomic_load(&cap.channels)==2);
    }
    f=fopen("rx-fail","w");assert(f);fclose(f);
    assert(rx_check(&r));idle(&r);assert(r.mic_ready&&!r.connected[0]&&strstr(r.mic_error,"not ready"));unlink("rx-fail");
    bt_close(&r);assert(!bt_pref_load(root,address,&volume));
    f=fopen("rx-wait","w");assert(f);fclose(f);
    assert(rx_start(&r));bt_close(&r);assert(!r.pid);unlink("rx-wait");
    puts("System Tools receiver: negotiation, recheck, native stereo formats, WAV packing, cancellation and sender errors passed");
    puts("System Tools Bluetooth: discovery, reconnect, cancel, fallback, microphone errors, native WAV and shared preferences passed");
}
