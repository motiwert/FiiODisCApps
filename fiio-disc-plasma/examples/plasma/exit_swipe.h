#ifndef DISC_EXIT_SWIPE_H
#define DISC_EXIT_SWIPE_H
/* Detect a deliberate horizontal right swipe in logical display coordinates.
 * LVGL receives raw (unrotated) coordinates from evdev; the DISC uses ROT_180.
 * On release, suppress the ordinary click so this cannot activate a button.
 * Callers opt out on playing surfaces, destructive dialogs or active writes. */
typedef struct {
    bool down, eligible;
    lv_point_t origin;
    lv_obj_t *screen;
} ExitSwipe;

static inline bool exit_swipe_feed(ExitSwipe *g,lv_indev_drv_t *driver,
                                   const lv_indev_data_t *data,bool allowed){
    lv_point_t p=data->point;
    lv_disp_rot_t r=lv_disp_get_rotation(driver->disp);
    if(r==LV_DISP_ROT_180||r==LV_DISP_ROT_270){
        p.x=driver->disp->driver->hor_res-p.x-1;
        p.y=driver->disp->driver->ver_res-p.y-1;
    }
    if(r==LV_DISP_ROT_90||r==LV_DISP_ROT_270){
        lv_coord_t y=p.y;p.y=p.x;p.x=driver->disp->driver->ver_res-y-1;
    }
    lv_obj_t *screen=lv_scr_act();
    bool pressed=data->state==LV_INDEV_STATE_PRESSED;
    if(pressed&&!g->down){
        g->down=true;g->eligible=allowed;g->origin=p;g->screen=screen;
        return false;
    }
    if(!g->down)return false;
    if(!allowed||screen!=g->screen||p.y-g->origin.y>42||
       g->origin.y-p.y>42||g->origin.x-p.x>32)g->eligible=false;
    if(pressed)return false;
    g->down=false;
    bool exit=g->eligible&&p.x-g->origin.x>=100;
    g->eligible=false;
    if(exit)lv_indev_wait_release(lv_indev_get_act());
    return exit;
}
#endif
