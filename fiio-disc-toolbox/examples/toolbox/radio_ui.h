#ifndef WOODEN_FISH_RADIO_UI_H
#define WOODEN_FISH_RADIO_UI_H

#include "lvgl/lvgl.h"

bool radio_restore(int *level);
void radio_ui_open(lv_obj_t *parent, const lv_font_t *font, bool bluetooth);
void radio_ui_poll(void);
void radio_ui_suspend(void);
bool radio_ui_running(void);
void radio_ui_close(void);

#endif
