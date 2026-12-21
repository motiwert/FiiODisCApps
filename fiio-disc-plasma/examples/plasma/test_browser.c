#define _GNU_SOURCE
#include "browser.h"
#include <assert.h>
#include <unistd.h>
int main(void){
    char dir[]="/tmp/pitch-test-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    assert(!mkdir("אלבום [1]",0700));
    const char *names[]={"song.FLAC","song.wav","song.mp3","song.m4a","song.opus","unknown","אלבום [1]/שלום עולם 01.ogg"};
    for(int i=0;i<7;i++) assert(!fclose(fopen(names[i],"w")));
    Listing l={0};
    assert(scan(&l,dir,false) && l.first==1 && l.count==6);
    assert(scan(&l,l.dir,true) && l.count==7);
    assert(!scan(&l,"missing",true) && l.count==7);
    assert(scan(&l,l.entries[0].path,false) && l.count==1);
    assert(!strcmp(leaf(l.entries[0].path),"שלום עולם 01.ogg"));
    release(&l);
    for(int i=0;i<7;i++) unlink(names[i]);
    rmdir("אלבום [1]");
    chdir("/");
    rmdir(dir);
    puts("Browser passed");
}
