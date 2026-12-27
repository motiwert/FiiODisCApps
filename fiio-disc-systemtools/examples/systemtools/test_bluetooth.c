#include "bluetooth.h"
#include "capture.h"
#include "bt_prefs.h"
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>

#define ADDRESS "12:34:56:78:9A:BC"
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
    puts("System Tools Bluetooth: discovery, reconnect, cancel, fallback, microphone errors, native WAV and shared preferences passed");
}
