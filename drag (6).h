// Five reusable rows cover a four-row window, even mid-drag.
static lv_obj_t *window,*cells[5][2];
static int stride,scroll_start,press_y,row_shift;
static bool dragging;
static size_t *top,*total;
static void (*paint)(void);
static int limit(void){return *total>4?(int)(*total-4):0;}
static void place_rows(void){
    for(int i=0;i<5;i++)for(int k=0;k<2;k++){
        lv_obj_t *o=cells[i][k];if(!o)continue;
        lv_obj_set_y(o,i*stride-row_shift);
        if(*top+i>=*total)lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
        else lv_obj_clear_flag(o,LV_OBJ_FLAG_HIDDEN);
    }
}
static void drag_event(lv_event_t *event){
    lv_event_code_t code=lv_event_get_code(event);
    if(code!=LV_EVENT_PRESSED&&code!=LV_EVENT_PRESSING&&code!=LV_EVENT_RELEASED&&code!=LV_EVENT_PRESS_LOST)return;
    lv_point_t p;lv_indev_get_point(lv_indev_get_act(),&p);
    if(code==LV_EVENT_PRESSED){
        dragging=false;press_y=p.y;scroll_start=(int)*top*stride;return;
    }
    if(code==LV_EVENT_PRESSING){
        int dy=press_y-p.y;
        if(!dragging&&abs(dy)<9)return;
        dragging=true;
        int pos=scroll_start+dy;
        if(pos<0)pos=0;
        if(pos>limit()*stride)pos=limit()*stride;
        size_t old=*top;*top=pos/stride;row_shift=pos%stride;
        if(old!=*top)paint();
        place_rows();
    }else if(dragging){
        if(row_shift>=stride/2&&*top<(size_t)limit())(*top)++;
        row_shift=0;paint();place_rows();
    }
}
static void begin_list(int y,int height,size_t *index,size_t *count,void (*fn)(void)){
    stride=height;top=index;total=count;paint=fn;
    dragging=false;row_shift=0;memset(cells,0,sizeof cells);
    window=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(window);
    lv_obj_clear_flag(window,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(window,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(window,drag_event,LV_EVENT_ALL,NULL);
    lv_obj_set_size(window,294,4*stride);lv_obj_align(window,LV_ALIGN_CENTER,0,y);
}
static void attach_row(lv_obj_t *o,int i,int k,int x){
    cells[i][k]=o;lv_obj_set_parent(o,window);
    lv_obj_align(o,LV_ALIGN_TOP_MID,x,i*stride);
    lv_obj_add_flag(o,LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(o,drag_event,LV_EVENT_ALL,NULL);
}
