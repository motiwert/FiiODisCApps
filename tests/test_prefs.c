#include <assert.h>
static char test_card[]="/tmp/disc-bt-prefs-XXXXXX";
#define BT_CARD_ROOT test_card
#include "radio_ui.c"
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
static unsigned volume,changes;
void audio_out_set_bluetooth(const char *address){if(address&&*address)assert(!strcmp(address,connected));changes++;}
void audio_out_bt_level(unsigned x){volume=x;}
static void write_file(const char *path,const char *data){
    FILE *f=fopen(path,"wb");assert(f);assert(fputs(data,f)>=0);assert(!fclose(f));
}
static lv_color_t pixels[360*360];
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p){lv_disp_flush_ready(d);}
static void until_idle(void){
    uint32_t start=now_ms();
    while((busy||reopen_pending)&&now_ms()-start<4000){radio_ui_poll();usleep(1000);}
    assert(!busy&&!reopen_pending);
}
static void until_resuming(void){
    uint32_t start=now_ms();
    while(strcmp(lv_label_get_text(status),"Waiting for test")&&now_ms()-start<4000){radio_ui_poll();usleep(1000);}
    assert(reconnecting&&busy&&!lv_obj_has_flag(cancel_reconnect,LV_OBJ_FLAG_HIDDEN));
}
static void helper_messages(int *level){
    int pair[2];assert(!socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,pair));
    channel=pair[0];unsigned count=changes;
    const char bad[]="LINK\t10:20:30:40:50:AAtrailing\n"
                     "LINK\t10:20:30:40:50:AA\0trailing\n"
                     "LINK\t10:20:30:";
    assert(send(pair[1],bad,sizeof bad-1,0)==sizeof bad-1);read_channel();
    assert(changes==count&&!radio_restore(level));
    const char rest[]="40:50:AA\n";
    assert(send(pair[1],rest,sizeof rest-1,0)==sizeof rest-1);read_channel();
    assert(changes==count+1&&!strcmp(connected,"10:20:30:40:50:AA"));
    assert(radio_restore(level)&&*level==10);
    assert(send(pair[1],"LINK\t\n",6,0)==6);read_channel();
    assert(!connected[0]&&radio_restore(level)); // transient loss retains preference
    forget_on_disconnect=true;
    assert(send(pair[1],"LINK\t\n",6,0)==6);read_channel();
    assert(!radio_restore(level)); // explicit disconnect persists off
    close(channel);close(pair[1]);channel=-1;
}
int main(void){
    assert(mkdtemp(test_card));
    char apps[PATH_MAX],path[PATH_MAX],legacy[PATH_MAX],legacy_dir[PATH_MAX],script[PATH_MAX],mode[PATH_MAX];
    snprintf(apps,sizeof apps,"%s/apps",test_card);assert(!mkdir(apps,0700));
    assert(bt_pref_path(path,sizeof path,test_card,".last-bt"));
    assert(bt_pref_path(legacy_dir,sizeof legacy_dir,test_card,"trainer"));assert(!mkdir(legacy_dir,0700));
    assert(bt_pref_path(legacy,sizeof legacy,test_card,"trainer/.last-bt"));
    int val=7;
    assert(!radio_restore(&val));
    write_file(legacy,"10:20:30:40:50:aa 7\n");
    assert(radio_restore(&val)&&val==7&&volume==7&&!strcmp(last_device,"10:20:30:40:50:AA"));
    assert(!access(path,F_OK)); // migrate old preference across apps
    remember(NULL);
    assert(!radio_restore(&val)); // never resurrect an old per-app file
    const char *bad[]={" 100\n"," 11\n"," -1\n"," 2bad"," 0\nextra","7\n"," 1 2\n"," "};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        FILE *f=fopen(path,"wb");assert(f);
        fprintf(f,"10:20:30:40:50:AA%s",bad[i]);assert(!fclose(f));
        assert(!radio_restore(&val)&&val==7&&volume==7);
    }
    for(int i=0;i<=10;i++){
        val=i;remember("10:20:30:40:50:AA");val=-1;
        assert(radio_restore(&val)&&val==i&&volume==(unsigned)i);
    }
    remember(NULL);helper_messages(&val);
    // Real UI + helper lifecycle with a simulated controller and no hardware.
    lv_init();lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t drv;lv_disp_drv_init(&drv);drv.draw_buf=&buf;drv.hor_res=drv.ver_res=360;drv.flush_cb=flush;
    lv_disp_t *disp=lv_disp_drv_register(&drv);assert(disp);
    ssize_t n=readlink("/proc/self/exe",script,sizeof script-1);assert(n>0);script[n]=0;
    char *slash=strrchr(script,'/');assert(slash);strcpy(slash+1,"disc-demo.sh");
    strcpy(mode,script);strcpy(strrchr(mode,'/')+1,"mock-bt-mode");
    struct stat existing;assert(lstat(script,&existing)<0&&errno==ENOENT);
    assert(lstat(mode,&existing)<0&&errno==ENOENT);
    write_file(script,
        "#!/bin/sh\nmode=$(cat \"$(dirname \"$0\")/mock-bt-mode\")\n"
        "trap 'exit 0' TERM HUP INT\nprintf 'READY\\t\\n'\n"
        "while IFS= read -r request; do\n"
        "case \"$request\" in\n"
        "resume*) case \"$mode\" in\n"
        "wait) printf 'STATUS\\tWaiting for test\\n'; read ignored ;;\n"
        "ok) printf 'LINK\\t10:20:30:40:50:AA\\nROW\\t10:20:30:40:50:AA\\tpaired\\tBuds\\nSTATUS\\tConnected\\nDONE\\t\\n' ;;\n"
        "*) printf 'STATUS\\tReconnect failed\\nDONE\\t\\n' ;; esac ;;\n"
        "scan*) printf 'ROW\\t12:34:56:78:90:AB\\tpaired\\tOther\\nSTATUS\\tSelect a device\\nDONE\\t\\n' ;;\n"
        "esac\ndone\n");
    lv_obj_t *parent=lv_scr_act();
    write_file(mode,"ok\n");
    assert(!radio_restore(&val)&&!child_pid); // startup never connects
    radio_ui_open(parent,&lv_font_montserrat_20,true);until_idle();
    assert(entry_count==1&&!connected[0]&&!strcmp(entries[0].name,"Other"));
    radio_ui_close();remember("10:20:30:40:50:AA");
    radio_ui_open(parent,&lv_font_montserrat_20,true);until_idle();
    assert(!strcmp(connected,"10:20:30:40:50:AA")&&!strcmp(entries[0].name,"Buds")&&!reconnecting);
    assert(lv_obj_has_flag(cancel_reconnect,LV_OBJ_FLAG_HIDDEN));
    radio_ui_close();write_file(mode,"fail\n");
    radio_ui_open(parent,&lv_font_montserrat_20,true);until_idle();
    assert(!connected[0]&&entry_count==1&&!strcmp(entries[0].name,"Other")&&radio_restore(&val));
    radio_ui_close();write_file(mode,"wait\n");
    radio_ui_open(parent,&lv_font_montserrat_20,true);until_resuming();
    lv_event_send(cancel_reconnect,LV_EVENT_CLICKED,NULL);
    until_idle();assert(!connected[0]&&entry_count==1&&!strcmp(entries[0].name,"Other"));
    assert(!reconnecting&&lv_obj_has_flag(cancel_reconnect,LV_OBJ_FLAG_HIDDEN)&&radio_restore(&val));
    radio_ui_close();
    unlink(script);unlink(mode);unlink(path);unlink(legacy);rmdir(legacy_dir);rmdir(apps);rmdir(test_card);
    lv_disp_remove(disp);lv_mem_free(drv.draw_ctx);
    puts("Shared BT preference migration, validation, volume, explicit off, tap-to-reconnect, failed/cancelled reconnect and discovery passed");
}
