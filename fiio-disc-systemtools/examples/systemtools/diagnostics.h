#ifndef SYSTEM_DIAGNOSTICS_H
#define SYSTEM_DIAGNOSTICS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <linux/input.h>

#define MAX_CAPTURE 32
#define REPORT_SIZE (48*1024)
#define TOUCH_MAX 32

typedef struct {
    unsigned card, device;
    bool usb;
    char name[96];
} CaptureDevice;
typedef struct {
    CaptureDevice devices[MAX_CAPTURE];
    unsigned captures, usb_captures, playback, usb_devices, usb_audio, mixers;
    bool usb_driver, usb_module_file, audio_config, config_known;
    unsigned touch_slots;
    char text[REPORT_SIZE];
    size_t used;
} Scan;

void scan_system(Scan *s,const char *root,const char *touch_path);
void report_add(Scan *s,const char *fmt, ...) __attribute__((format(printf,2,3)));
/* Opens a new unique file under the card's System Tools directory only. */
FILE *new_card_file(const char *card,const char *prefix,const char *extension,
                    char *name,size_t name_size);
int save_report(const Scan *s,const char *card,char *name,size_t size);

typedef struct {
    bool slot_protocol, mt, single, dropped;
    unsigned slots, slot, contacts, peak, frames;
    bool active[TOUCH_MAX];
    unsigned frame_contacts;
    bool point;
} TouchState;
void touch_reset(TouchState *s,unsigned slots,bool mt);
void touch_event(TouchState *s,const struct input_event *e);
unsigned probe_touch(int fd,bool *mt);
#endif
