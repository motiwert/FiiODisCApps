#ifndef SYSTEM_USB_DIAG_H
#define SYSTEM_USB_DIAG_H
#include "diagnostics.h"
/* Append only bounded read-only USB evidence. Never mount debugfs, clear
   the kernel ring, read registers or write power/controller settings. */
void usb_diag_append(Scan *report,const char *root);
#endif
