#ifndef SYSTEM_USB_ROLE_H
#define SYSTEM_USB_ROLE_H
#include <stdbool.h>
#include <limits.h>
typedef struct {
    char path[PATH_MAX],role[16],original[16],udc_state[64],message[160];
    bool writable,unattached,changed;
} UsbRole;
void usb_role_probe(UsbRole *u,const char *root);
bool usb_role_host(UsbRole *u,const char *root);
bool usb_role_restore(UsbRole *u);
#endif
