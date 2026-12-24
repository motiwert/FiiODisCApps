#ifndef WOODEN_FISH_RADIO_UI_H
#define WOODEN_FISH_RADIO_UI_H

#include "lvgl/lvgl.h"

bool radio_restore(int *level);
void radio_ui_open(lv_obj_t *parent, const lv_font_t *font, bool bluetooth);
void radio_ui_poll(void);
/* Voice capture uses the existing paired/connected device and radio helper. */
typedef void (*radio_mic_result)(const char *path,unsigned rate,const char *error,void *context);
const char *radio_ui_connected_address(void);
bool radio_ui_request_mic(radio_mic_result callback,void *context);
void radio_ui_cancel_mic(void);
void radio_ui_close(void);

#endif
