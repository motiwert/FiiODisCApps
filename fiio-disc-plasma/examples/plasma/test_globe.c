#include "music.c"
#include "plasma.h"
#include <assert.h>

static int32_t pcm[2*BLOCK_FRAMES];
static uint32_t original[W*W];
int main(void){
    // Anti-phase stereo must register even though the two channels sum to zero.
    for(unsigned i=0;i<BLOCK_FRAMES;i++){
        pcm[2*i]=1<<30;
        pcm[2*i+1]=-pcm[2*i];
    }
    meter(pcm,BLOCK_FRAMES);
    unsigned bass=music_energy();
    assert((bass>>16)>14000 && (bass&65535)<40 && !music_energy());
    for(unsigned i=0;i<BLOCK_FRAMES;i++){
        pcm[2*i]=i%2 ? INT32_MAX : INT32_MIN;
        pcm[2*i+1]=~pcm[2*i];
    }
    meter(pcm,BLOCK_FRAMES);
    memset(pcm,0,sizeof pcm);
    meter(pcm,BLOCK_FRAMES);
    unsigned treble=music_energy();
    assert((treble&65535)>64000 && (treble>>16)<2000 && !music_energy());

    init_globe();
    Globe g={0};
    draw_globe(&g,0,0,0,0);
    memcpy(original,frame,sizeof frame);
    assert(frame[C*W+C] && !frame[0]);
    g=(Globe){0};
    draw_globe(&g,0,1,260,180);
    assert(g.pull==256 && g.x==80 && !g.y);
    assert(memcmp(original,frame,sizeof frame) && light[180*W+260]>100);
    g.clock=UINT32_MAX;
    draw_globe(&g,bass|treble,1,0,359);
    assert(g.bass==255 && g.air==255 && g.clock<32);
    for(int i=0;i<80;i++)draw_globe(&g,0,0,0,0);
    assert(!g.air && !g.bass && !g.pull);
    for(int i=0;i<120;i++)
        draw_globe(&g,UINT32_MAX,1,(i*17)%W,(i*47)%W);
    puts("Plasma stereo peaks, touch, decay and clock rollover passed");
}
