#include <assert.h>
#include <stdio.h>
#include "theory.h"
#include "reference.h"
int main(void){
    assert(fabs(frequency(69,440)-440)<.001);
    assert(fabs(frequency(57,440)-220)<.001);
    assert(guitar[0]==40&&guitar[5]==64&&violin[0]==55&&violin[3]==76);
    char out[5];spell(1,4,2,out);assert(!strcmp(out,"E#"));
    spell(10,4,2,out);assert(!strcmp(out,"D"));
    int total=0,available=0;
    for(int root=0;root<12;++root)for(int c=0;c<ARRAY_COUNT(chords);++c){
        const Formula *f=&chords[c];
        unsigned mask=notes_mask(root,f);
        for(int inv=0;inv<f->count;++inv){
            int notes[7];keyboard_voicing(root,f,inv,notes);
            unsigned actual=0;
            for(int i=0;i<f->count;++i){actual|=1u<<(notes[i]%12);if(i)assert(notes[i]>notes[i-1]);}
            assert(actual==mask&&notes[0]%12==wrap(root+f->semi[inv],12));
            Shape shapes[SHAPES];int n=guitar_shapes(root,f,inv,shapes);++total;if(n)++available;
            if(c<2&&inv==0)assert(n>0);
            for(int k=0;k<n;++k){
                unsigned actual_mask=0;int low=99;
                for(int i=0;i<6;++i)if(shapes[k].fret[i]>=0){
                    assert(shapes[k].fret[i]<=15);int note=guitar[i]+shapes[k].fret[i];
                    if(note<low)low=note;
                    actual_mask|=1u<<(note%12);
                }
                assert(actual_mask==mask&&low%12==wrap(root+f->semi[inv],12));
            }
        }
        int roots[24],types[24];unsigned n=reverse_chords(mask,roots,types);bool match=false;
        for(unsigned i=0;i<n;++i)if(roots[i]==root&&types[i]==c)match=true;
        assert(match);
    }
    printf("Keyboard and reverse lookup: %d chord/inversion combinations; %d with complete guitar shapes\n",total,available);
    int32_t pcm[BLOCK*2];Voice v={0};reference_init();
    Command c={.mode=TONE,.serial=1,.count=1,.midi={69},.a4=440,.volume=2};
    unsigned crossings=0;int32_t last=0;
    for(unsigned block=0;block<RATE/BLOCK;++block){
        render_reference(&v,&c,pcm);
        for(int i=0;i<BLOCK;++i){int32_t x=pcm[2*i];assert(x==pcm[2*i+1]);if(last<0&&x>=0)++crossings;last=x;}
    }
    assert(crossings>=437&&crossings<=440);
    assert(reference_attenuation(0)==255&&reference_attenuation(10)==28);
    for(int i=1;i<=10;++i)assert(reference_attenuation(i)<reference_attenuation(i-1));
    c.volume=10;
    int32_t peak=0;
    for(int i=0;i<20;++i){render_reference(&v,&c,pcm);for(int j=0;j<BLOCK*2;j++)if(pcm[j]>peak)peak=pcm[j];}
    assert(peak>1500000000&&peak<INT32_MAX);
    c.volume=0;render_reference(&v,&c,pcm);for(int i=0;i<BLOCK*2;++i)assert(!pcm[i]);c.volume=2;
    c.mode=METRO;c.serial++;c.bpm=120;c.beats=4;c.sub=2;
    for(int i=0;i<750;++i)render_reference(&v,&c,pcm);
    assert(v.current_tick==16&&v.bars==1);
    c.mode=SCALE;c.serial++;c.count=8;c.down=1;for(int j=0;j<8;++j)c.midi[j]=60+j;
    for(int i=0;i<500;++i)render_reference(&v,&c,pcm);
    c.mode=QUIET;c.serial++;render_reference(&v,&c,pcm);
    for(int i=0;i<BLOCK*2;++i)assert(!pcm[i]);
    puts("Reference pitch, metronome frame clock, scale exercise and silence passed");
}
