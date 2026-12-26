#ifndef DISC_EXIT_SWIPE_H
#define DISC_EXIT_SWIPE_H
/* A horizontal swipe owns the whole gesture only after horizontal intent is
 * clear. The actual LVGL screen follows the finger (including its background
 * and any scroll deck); on release we ease it off-screen or back to zero.
 * The firmware uses ROT_180; input coordinates here must match LVGL's.
 * Opt out on playing surfaces, active writes and slider drags. */
typedef enum { SWIPE_NONE, SWIPE_EXIT, SWIPE_LEFT } SwipeResult;
typedef struct {
    bool down, eligible, owned, settling;
    int direction, offset, from, target;
    uint32_t released;
    lv_point_t origin;
    lv_obj_t *screen;
    lv_disp_t *display;
    lv_color_t background;
    lv_opa_t opacity;
} ExitSwipe;

static inline lv_point_t swipe_logical_point(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    lv_point_t p=data->point;
    lv_disp_rot_t r=lv_disp_get_rotation(driver->disp);
    if(r==LV_DISP_ROT_180||r==LV_DISP_ROT_270){
        p.x=driver->disp->driver->hor_res-p.x-1;
        p.y=driver->disp->driver->ver_res-p.y-1;
    }
    if(r==LV_DISP_ROT_90||r==LV_DISP_ROT_270){
        lv_coord_t y=p.y;p.y=p.x;p.x=driver->disp->driver->ver_res-y-1;
    }
    return p;
}

static inline void exit_swipe_move(ExitSwipe *g,int x){
    if(g->offset==x)return;
    g->offset=x;
    if(lv_obj_is_valid(g->screen))lv_obj_set_x(g->screen,x);
}

static inline void exit_swipe_restore(ExitSwipe *g){
    if(g->owned){
        exit_swipe_move(g,0);
        if(lv_obj_is_valid(g->screen))lv_obj_update_layout(g->screen);
        lv_disp_set_bg_color(g->display,g->background);
        lv_disp_set_bg_opa(g->display,g->opacity);
    }
    g->owned=g->settling=false;
    g->direction=0;
}

static inline void exit_swipe_claim(ExitSwipe *g,lv_indev_drv_t *driver,int direction){
    g->owned=true;g->direction=direction;g->display=driver->disp;
    g->background=g->display->bg_color;g->opacity=g->display->bg_opa;
    lv_disp_set_bg_color(g->display,lv_color_black());
    lv_disp_set_bg_opa(g->display,LV_OPA_COVER);
    lv_indev_wait_release(lv_indev_get_act()); /* no click or repeat after claiming */
}

/* allow_right selects the normal exit direction; allow_left is used by Trainer
 * to open its seek screen. Both use the same visual motion and threshold. */
static inline SwipeResult horizontal_swipe_feed(ExitSwipe *g,lv_indev_drv_t *driver,
                                 const lv_indev_data_t *data,bool allow_right,bool allow_left){
    const unsigned duration=160, final_frame=35;
    lv_point_t p=swipe_logical_point(driver,data);
    lv_obj_t *screen=lv_scr_act();
    bool pressed=data->state==LV_INDEV_STATE_PRESSED;
    bool allowed=allow_right||allow_left;
    if(g->settling){
        bool still_allowed=screen==g->screen&&(g->direction>0?allow_right:allow_left);
        if(!still_allowed){
            exit_swipe_restore(g);
            g->down=pressed;g->eligible=false;
            if(pressed)lv_indev_wait_release(lv_indev_get_act());
            return SWIPE_NONE;
        }
        /* Touching during a cancelled gesture immediately re-centers the
         * screen so the subsequent tap is handled normally. */
        if(pressed&&!g->target)exit_swipe_restore(g);
        else{
            if(pressed)lv_indev_wait_release(lv_indev_get_act());
            unsigned elapsed=lv_tick_elaps(g->released);
            unsigned left=elapsed<duration?duration-elapsed:0;
            int x=g->target+(g->from-g->target)*(int)(left*left)/(int)(duration*duration);
            exit_swipe_move(g,x);
            if(!left&&!g->target)exit_swipe_restore(g);
            else if(g->target&&elapsed>=duration+final_frame){
                SwipeResult result=g->direction>0?SWIPE_EXIT:SWIPE_LEFT;
                g->settling=false;
                /* Keep the final frame displaced for normal exit. A caller
                 * navigating to another screen restores it before switching. */
                return result;
            }
            return SWIPE_NONE;
        }
    }
    if(pressed&&!g->down){
        g->down=true;g->eligible=allowed;g->origin=p;g->screen=screen;
        return SWIPE_NONE;
    }
    if(!g->down)return SWIPE_NONE;
    int dx=p.x-g->origin.x,dy=p.y-g->origin.y;
    int ax=dx<0?-dx:dx,ay=dy<0?-dy:dy;
    if(!allowed||screen!=g->screen||ay>42||
       (!allow_left&&dx<-32)||(!allow_right&&dx>32)||
       (!g->owned&&((ay>=12&&ay>ax)||lv_indev_get_scroll_obj(lv_indev_get_act())!=NULL))||
       (g->owned&&((g->direction>0&&!allow_right)||(g->direction<0&&!allow_left)||
                   dx*g->direction<-32)))g->eligible=false;
    if(g->eligible&&!g->owned&&ax>=10&&ax>=2*ay&&
       ((dx>0&&allow_right)||(dx<0&&allow_left)))
        exit_swipe_claim(g,driver,dx>0?1:-1);
    if(g->owned){
        lv_indev_wait_release(lv_indev_get_act());
        if(screen!=g->screen||!allowed)exit_swipe_restore(g);
        else if(g->eligible||pressed)
            exit_swipe_move(g,g->eligible&&dx*g->direction>0?dx:0);
    }
    if(pressed)return SWIPE_NONE;
    g->down=false;
    if(g->owned){
        g->settling=true;g->released=lv_tick_get();g->from=g->offset;
        int width=lv_disp_get_hor_res(driver->disp);
        g->target=g->eligible&&dx*g->direction>=100?g->direction*width:0;
    }
    g->eligible=false;
    return SWIPE_NONE;
}

static inline bool exit_swipe_feed(ExitSwipe *g,lv_indev_drv_t *driver,
                                   const lv_indev_data_t *data,bool allowed){
    return horizontal_swipe_feed(g,driver,data,allowed,false)==SWIPE_EXIT;
}
#endif
