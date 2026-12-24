/* Exercise the real radio protocol without Bluetooth hardware. */
#include <assert.h>
#include "radio_ui.c"
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
void audio_out_set_bluetooth(const char *address){(void)address;}
void audio_out_bt_level(unsigned x){(void)x;}
static lv_color_t pixels[360*360];
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p){lv_disp_flush_ready(d);}
static unsigned callbacks;
static char result_path[128],result_error[128];
static unsigned result_rate;
static void result(const char *path,unsigned rate,const char *error,void *context){
    assert(context==&callbacks);++callbacks;
    snprintf(result_path,sizeof result_path,"%s",path?path:"");
    snprintf(result_error,sizeof result_error,"%s",error?error:"");result_rate=rate;
}
static void receive(int peer,const char *s){assert(send(peer,s,strlen(s),0)==(ssize_t)strlen(s));read_channel();}
static void request(int peer){
    assert(radio_ui_request_mic(result,&callbacks));assert(busy);
    char data[128];ssize_t n=recv(peer,data,sizeof(data)-1,0);assert(n>0);
    data[n]=0;assert(!strcmp(data,"mic\t12:34:56:78:90:AB\t\t\n"));
}
int main(void){
    lv_init();lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t drv;lv_disp_drv_init(&drv);drv.draw_buf=&buf;drv.hor_res=drv.ver_res=360;drv.flush_cb=flush;
    lv_disp_t *disp=lv_disp_drv_register(&drv);assert(disp);make_screens();
    assert(!radio_ui_connected_address()&&!radio_ui_request_mic(result,&callbacks));
    int pair[2];assert(!socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,pair));channel=pair[0];
    child_pid=123;child_bluetooth=bluetooth_mode=true;strcpy(connected,"12:34:56:78:90:AB");
    request(pair[1]);assert(!radio_ui_request_mic(result,&callbacks));
    receive(pair[1],"MIC\t/org/bluealsa/hci0/dev_12_34_56_");assert(!callbacks);
    receive(pair[1],"78_90_AB/hfpag/source\t8000\nDONE\t\n");
    assert(callbacks==1&&result_rate==8000&&!result_error[0]&&strstr(result_path,"/hfpag/source")&&!busy);
    assert(radio_ui_connected_address());
    request(pair[1]);radio_ui_cancel_mic();
    receive(pair[1],"MIC\t/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/source\t8000\nDONE\t\n");
    assert(callbacks==1&&!busy&&radio_ui_connected_address());
    request(pair[1]);receive(pair[1],"DONE\t\n");assert(callbacks==2&&strstr(result_error,"No microphone response"));
    request(pair[1]);receive(pair[1],"LINK\t\nMIC_ERROR\tBluetooth not connected\nDONE\t\n");
    assert(callbacks==3&&!strcmp(result_error,"Bluetooth not connected")&&!radio_ui_connected_address()&&!busy);
    assert(!radio_ui_request_mic(result,&callbacks));
    child_pid=0;close(pair[0]);close(pair[1]);channel=-1;
    lv_disp_remove(disp);lv_mem_free(drv.draw_ctx);
    puts("Toolbox radio: connected MAC only, fragmented microphone response, cancelled request, link loss and no-discovery command passed");
}
