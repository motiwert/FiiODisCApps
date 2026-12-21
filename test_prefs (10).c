#include <assert.h>
#include "radio_ui.c"
static unsigned volume;
void audio_out_bt_level(unsigned x){volume=x;}
int main(void){
    int val=7;
    assert(!radio_restore(&val));
    remember("10:20:30:40:50:AA");val=0;
    assert(radio_restore(&val)&&val==7&&volume==7);
    assert(!strcmp(last_device,"10:20:30:40:50:AA"));
    remember(NULL);
    assert(!radio_restore(&val));
    puts("Bluetooth preferences passed");
}
