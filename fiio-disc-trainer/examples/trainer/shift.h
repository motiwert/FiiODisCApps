#include <stdint.h>
#include <math.h>
#include <string.h>

// Stereo waveform similarity overlap-add. Variable input hop per fixed hop
// emitted, independent of the read stride inside each grain.
enum { H=1024, M=512, N=4096 };
typedef struct {
    int32_t in[N][2], tail[H][2], out[H*2];
    int used, previous, fraction;
} Shifter;

static int32_t interpolate(Shifter *s, unsigned pos, int ch)
{
    int i=pos>>16;
    int64_t a=s->in[i][ch], b=s->in[i+1][ch];
    return a+(((b-a)*(pos&65535))>>16);
}

static void render(Shifter *s, int pitch, int speed)
{
    unsigned step=lround(pow(2.,pitch/12.)*65536.);
    int start=M;
    int active=pitch || speed!=100;
    if (active) {
        // Coarse search, then refine within four samples of the best match.
        int64_t best=INT64_MAX;
        for(int pass=0;pass<2;pass++){
            int lo=pass ? start-3 : 0, hi=pass ? start+3 : M*2;
            for(int k=lo;k<=hi;k+=pass?1:4){
                if(k<0 || k>M*2) continue;
                int64_t cost=0;
                for(int j=0;j<H;j+=16){
                    int i=k+((j*step+32768)>>16);
                    for(int c=0;c<2;c++){
                        int d=(s->tail[j][c]>>17)-(s->in[i][c]>>17);
                        cost+=(int64_t)d*d;
                    }
                }
                if(cost<best){best=cost; start=k;}
            }
        }
    }
    for(int j=0;j<H;j++){
        unsigned pos=(start<<16)+j*step;
        for(int c=0;c<2;c++){
            int64_t x=interpolate(s,pos,c);
            if(active || s->previous)
                x=(x*j+(int64_t)s->tail[j][c]*(H-j))/H;
            s->out[2*j+c]=x;
            s->tail[j][c]=interpolate(s,pos+H*step,c);
        }
    }
    s->previous=active;
    // Carry hundredths of a frame across blocks to avoid timing drift.
    int advance=H*speed+s->fraction;
    int hop=advance/100;
    s->fraction=advance%100;
    memmove(s->in,s->in+hop,(N-hop)*sizeof s->in[0]);
    s->used=N-hop;
}
