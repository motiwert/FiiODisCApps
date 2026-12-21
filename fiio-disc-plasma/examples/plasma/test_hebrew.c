#include "lvgl/lvgl.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
LV_FONT_DECLARE(hebrew_14)
LV_FONT_DECLARE(hebrew_20)
int main(void){
    lv_font_t fonts[]={lv_font_montserrat_14,lv_font_montserrat_20};
    fonts[0].fallback=&hebrew_14;
    fonts[1].fallback=&hebrew_20;
    for(int i=0;i<2;i++){
        for(int c=0x5d0;c<=0x5ea;c++){
            lv_font_glyph_dsc_t g;
            assert(lv_font_get_glyph_dsc(&fonts[i],&g,c,0));
            assert(g.resolved_font==fonts[i].fallback && g.box_w>0);
            assert(lv_font_get_glyph_bitmap(g.resolved_font,c));
        }
    }
    char out[256]={0};
    _lv_bidi_process("01 - שלום עולם.mp3",out,LV_BASE_DIR_LTR);
    puts(out);
    assert(!strcmp(out,"01 - םלוע םולש.mp3"));
}
