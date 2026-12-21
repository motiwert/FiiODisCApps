#define main device_main
static char card[]="/tmp/disc-files-XXXXXX";
#define ROOT card
#include "main.c"
#undef main
#include <assert.h>
static void flush(lv_disp_drv_t*d,const lv_area_t*r,lv_color_t*p){lv_disp_flush_ready(d);}
static void snap(char*name){
 lv_obj_invalidate(lv_scr_act());lv_refr_now(NULL);
 FILE*f=fopen(name,"wb");fprintf(f,"P6\n360 360\n255\n");
 for(int i=0;i<360*360;i++){
 int x=i%360-180,y=i/360-180;
 lv_color_t c=x*x+y*y<32400?pixels[i]:lv_color_hex(0x000000);
 fputc(c.ch.red,f);fputc(c.ch.green,f);fputc(c.ch.blue,f);}
 fclose(f);
}
static void tap(int id){
 for(unsigned i=0;i<lv_obj_get_child_cnt(lv_scr_act());i++){
    lv_obj_t *o=lv_obj_get_child(lv_scr_act(),i);
    if(!lv_obj_check_type(o,&lv_btn_class))continue;
    if((intptr_t)lv_obj_get_event_user_data(o,event)==id){
        lv_event_send(o,LV_EVENT_CLICKED,NULL);
        if(dirty)draw();
        return;
    }
 }
 assert(0);
}
static int pressed,py;
static void touch_test(lv_indev_drv_t *driver,lv_indev_data_t *data){
 (void)driver;data->point=(lv_point_t){150,py};
 data->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void step(int down,int y){
 py=y;pressed=down;
 for(int i=0;i<10;i++){lv_tick_inc(10);lv_timer_handler();}
}
int main(){
 lv_init();lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
 lv_disp_drv_t d;lv_disp_drv_init(&d);d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;lv_disp_drv_register(&d);
 assert(mkdtemp(ROOT));
 char a[PATH_MAX],b[PATH_MAX],c[PATH_MAX],dest[PATH_MAX];
 assert(!apply(NEW_DIR,"",ROOT,"Albums",a));
 assert(!apply(NEW_DIR,"",ROOT,"שירים",b));
 assert(!apply(NEW_DIR,"",a,"Live",c));
 assert(!join(source,c,"Track.txt"));
 FILE *f=fopen(source,"w");assert(f);
 for(int i=0;i<55;i++)fputs("0123456789 - שלום עולם\n",f);
 fclose(f);
 char textbuf[CHUNK+5];bool more;
 assert(!text_chunk(textbuf,CHUNK,0,&more)&&more);
 assert(!text_chunk(textbuf,CHUNK,CHUNK,&more)&&!more);
 assert(apply(COPY,a,c,"nested",dest)==EINVAL);
 assert(apply(NEW_DIR,"",ROOT,"../escape",dest)==EINVAL);
 assert(apply(MOVE,b,ROOT,"Albums",dest)==EEXIST);
 assert(!apply(COPY,a,b,"Music",dest));
 assert(!apply(RENAME,dest,b,"Copied",a));
 assert(!apply(MOVE,a,ROOT,"Practice",dest));
 assert(join(c,dest,"Live/Track.txt")==EINVAL);
 assert(!join(a,dest,"Live"));assert(!join(c,a,"Track.txt"));
 FILE *orig=fopen(source,"rb"),*copy=fopen(c,"rb");assert(orig&&copy);
 for(;;){int ch=fgetc(orig);assert(ch==fgetc(copy));if(ch==EOF)break;}
 fclose(orig);fclose(copy);
 assert(!join(c,ROOT,"Notes.txt"));
 assert(!rename(source,c));
 f=fopen(c,"w");assert(f);fputs("Practice notes\n\n01   Warm up in A minor\n02   Transpose to B minor\n03   Repeat at 75% speed\n\nשלום עולם\n",f);fclose(f);
 atomic_store(&cancel_copy,true);assert(apply(COPY,c,b,"Canceled",dest)==ECANCELED);
 atomic_store(&cancel_copy,false);
 build_ui();snap("/tmp/start.ppm");
 selected=3;show(ACTIONS);draw();snap("/tmp/play.ppm");
 edit_name(RENAME,c);draw();snap("/tmp/files.ppm");
 strcpy(source,c);show(READER);draw();snap("/tmp/read.ppm");
 tap(BACK);tap(COPY_BTN);tap(PASTE);tap(CLEAR);tap(KEY+23);tap(KEY+26);tap(KEY+19);tap(KEY+23);tap(KEY+19);tap(SAVE);
 while(running){poll_job();usleep(1000);}
 assert(screen==HOME);assert(!join(a,ROOT,"x.txt"));assert(!access(a,F_OK));
 draw();tap(TOOLS_BTN);tap(MKDIR);tap(MODE);tap(MODE);tap(MODE);tap(KEY);tap(KEY+1);tap(SAVE);
 while(running){poll_job();usleep(1000);}
 assert(screen==HOME);assert(!join(a,ROOT,"אב"));assert(!access(a,F_OK));
 assert(!join(a,ROOT,"link"));assert(!symlink("/tmp",a));assert(check_path(a)==EPERM);
 for(int i=0;i<10;i++){
    char folder[10];snprintf(folder,sizeof folder,"F%d",i);
    assert(!apply(NEW_DIR,"",ROOT,folder,b));
 }
 reload(ROOT,NULL);draw();
 lv_indev_drv_t driver;lv_indev_drv_init(&driver);driver.read_cb=touch_test;driver.type=LV_INDEV_TYPE_POINTER;lv_indev_drv_register(&driver);
 step(1,236);step(1,192);step(1,137);step(0,137);
 assert(first==2&&!dirty&&screen==HOME);
 step(1,140);step(1,193);step(1,237);step(0,237);
 assert(!first&&!dirty&&screen==HOME);
 step(1,125);step(0,125);assert(dirty&&strcmp(list.dir,ROOT));
 puts("Drag and tap passed");
 puts("Storage and UI smoke tests passed");
}
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
