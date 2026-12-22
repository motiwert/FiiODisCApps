#include <assert.h>
#include "radio_ui.c"
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c){return true;}
static unsigned volume,changes;
void audio_out_set_bluetooth(const char *address){
    assert(address && !strcmp(address,connected));
    changes++;
}
static void receive(int peer,const char *data,size_t n){
    assert(send(peer,data,n,0)==(ssize_t)n);
    read_channel();
}
static void helper_messages(int *level){
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,pair));
    channel=pair[0];
    const char bad[]="LINK\t10:20:30:40:50:AAtrailing\n"
                     "LINK\t10:20:30:40:50:AA\0trailing\n"
                     "LINK\t10:20:30:";
    receive(pair[1],bad,sizeof bad-1);
    assert(!changes && !radio_restore(level));
    const char rest[]="40:50:AA\n";
    receive(pair[1],rest,sizeof rest-1);
    assert(changes==1 && !strcmp(connected,"10:20:30:40:50:AA"));
    assert(radio_restore(level) && *level==10);
    receive(pair[1],"LINK\t\n",6);
    assert(changes==2 && !connected[0] && !radio_restore(level));
    close(channel);close(pair[1]);channel=-1;
}
void audio_out_bt_level(unsigned x){volume=x;}
int main(void){
    int val=7;
    assert(!radio_restore(&val));
    remember("10:20:30:40:50:AA");val=0;
    assert(radio_restore(&val)&&val==7&&volume==7);
    assert(!strcmp(last_device,"10:20:30:40:50:AA"));
    remember(NULL);
    assert(!radio_restore(&val));
    const char *bad[]={" 100\n"," 11\n"," -1\n"," 2bad"," 0\nextra","7\n"," 1 2\n"," "};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        FILE *file=fopen(prefs,"wb");assert(file);
        fprintf(file,"10:20:30:40:50:AA%s",bad[i]);
        assert(!fclose(file));
        assert(!radio_restore(&val)&&val==7&&volume==7);
    }
    for(int i=0;i<=10;i++){
        val=i;remember("10:20:30:40:50:AA");val=-1;
        assert(radio_restore(&val)&&val==i&&volume==(unsigned)i);
    }
    remember(NULL);
    helper_messages(&val);
    puts("Bluetooth preference levels, corrupt records and fragmented messages passed");
}
