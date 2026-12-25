#ifndef DISC_SWIPE_DECK_H
#define DISC_SWIPE_DECK_H
/* Whole-screen, vertically snapping pages keep controls inside the round
 * panel's touch-safe area. LVGL suppresses clicks during actual scrolling. */
static inline lv_obj_t *swipe_deck(lv_obj_t *root){
    lv_obj_clear_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *o=lv_obj_create(root);
    lv_obj_remove_style_all(o);lv_obj_set_size(o,360,360);lv_obj_set_pos(o,0,0);
    lv_obj_set_scroll_dir(o,LV_DIR_VER);
    lv_obj_set_scroll_snap_y(o,LV_SCROLL_SNAP_START);
    lv_obj_set_scrollbar_mode(o,LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLL_ELASTIC);
    return o;
}
static inline lv_obj_t *swipe_panel(lv_obj_t *deck,unsigned index){
    lv_obj_t *o=lv_obj_create(deck);
    lv_obj_remove_style_all(o);lv_obj_set_size(o,360,360);lv_obj_set_pos(o,0,index*360);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o,LV_OBJ_FLAG_SNAPPABLE|LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    return o;
}
static inline void swipe_hint(lv_obj_t *p,const char *s,unsigned color){
    lv_obj_t *l=lv_label_create(p);
    lv_label_set_text(l,s);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_obj_align(l,LV_ALIGN_CENTER,0,145);
}
static inline unsigned swipe_position(lv_obj_t *deck){
    int y=lv_obj_get_scroll_y(deck);
    return y>0?(unsigned)(y+180)/360:0;
}
static inline void swipe_go(lv_obj_t *deck,unsigned index){
    lv_obj_update_layout(deck);lv_obj_scroll_to_y(deck,index*360,LV_ANIM_OFF);
}
#endif
