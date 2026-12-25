#ifndef RECORDER_WIRED_PREVIEW_H
#define RECORDER_WIRED_PREVIEW_H
#include "record.h"
/* Runs in the dedicated review child. Progress is a uint32_t byte offset
 * (native endian, same process ABI). Returns zero after the DAC drains. */
int wired_preview_file(const recording *r,int progress_fd);
#endif
