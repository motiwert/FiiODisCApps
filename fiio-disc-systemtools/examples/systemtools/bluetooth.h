#ifndef SYSTEM_BT_H
#define SYSTEM_BT_H
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include <stdint.h>
#define BT_ROWS 32
typedef struct {char address[18],name[96];bool paired;} BtRow;
typedef struct {
    pid_t pid;int fd;
    bool receiver,busy,reconnecting,stopping,restart,skip_resume,discard,forget,mic_pending,mic_ready;
    unsigned count,revision,rate;
    uint64_t since;
    char connected[18],last[18],status[128],profiles[2048],pcm[128],mic_error[128],line[768];
    char format[16],codec[24],sender[101];
    char diagnostics[12288];
    size_t length;
    int volume;
    BtRow rows[BT_ROWS];
    const char *root,*script;
} Bluetooth;
void bt_init(Bluetooth *b,const char *root,const char *script);
bool bt_start(Bluetooth *b);
bool rx_start(Bluetooth *b);
bool rx_check(Bluetooth *b);
void bt_shutdown(Bluetooth *b);
void bt_poll(Bluetooth *b);
void bt_close(Bluetooth *b);
void bt_cancel(Bluetooth *b);
void bt_scan(Bluetooth *b);
void bt_connect(Bluetooth *b,unsigned row);
void bt_disconnect(Bluetooth *b);
bool bt_mic(Bluetooth *b);
#endif
