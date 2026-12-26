#include "export_hq.h"
#include <dlfcn.h>
#include <stdio.h>
/* Keep C++ runtime and spectral processing out of the playback executable.
 * If the optional library cannot load on a particular firmware, only Save fails. */
int hq_export_mp3(const char *source,int rate,int pitch,int tempo,hq_reader reader,hq_cancel cancel,hq_progress progress,void *context){
    void *lib=dlopen("libtrainerhq.so",RTLD_NOW|RTLD_LOCAL);
    if(!lib){fprintf(stderr,"HQ engine: %s\n",dlerror());return HQ_ENGINE;}
    int (*render)(const char *,int,int,int,hq_reader,hq_cancel,hq_progress,void *)=dlsym(lib,"hq_render_mp3_cents");
    int result=render?render(source,rate,pitch,tempo,reader,cancel,progress,context):HQ_ENGINE;
    dlclose(lib);
    return result;
}
