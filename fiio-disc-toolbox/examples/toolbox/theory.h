#ifndef TOOLBOX_THEORY_H
#define TOOLBOX_THEORY_H
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {const char *name; int count; int semi[7], degree[7];} Formula;
static const char *const note_names[]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
static const Formula scales[]={
    {"Major",7,{0,2,4,5,7,9,11},{0,1,2,3,4,5,6}},
    {"Natural minor",7,{0,2,3,5,7,8,10},{0,1,2,3,4,5,6}},
    {"Harmonic minor",7,{0,2,3,5,7,8,11},{0,1,2,3,4,5,6}},
    {"Melodic minor",7,{0,2,3,5,7,9,11},{0,1,2,3,4,5,6}},
    {"Major pentatonic",5,{0,2,4,7,9},{0,1,2,4,5}},
    {"Minor pentatonic",5,{0,3,5,7,10},{0,2,3,4,6}},
    {"Dorian",7,{0,2,3,5,7,9,10},{0,1,2,3,4,5,6}},
    {"Phrygian",7,{0,1,3,5,7,8,10},{0,1,2,3,4,5,6}},
    {"Lydian",7,{0,2,4,6,7,9,11},{0,1,2,3,4,5,6}},
    {"Mixolydian",7,{0,2,4,5,7,9,10},{0,1,2,3,4,5,6}},
    {"Locrian",7,{0,1,3,5,6,8,10},{0,1,2,3,4,5,6}},
    {"Blues",6,{0,3,5,6,7,10},{0,2,3,4,4,6}}
};
static const Formula chords[]={
    {"Major",3,{0,4,7},{0,2,4}},{"Minor",3,{0,3,7},{0,2,4}},
    {"Dim",3,{0,3,6},{0,2,4}},{"Aug",3,{0,4,8},{0,2,4}},
    {"sus2",3,{0,2,7},{0,1,4}},{"sus4",3,{0,5,7},{0,3,4}},
    {"6",4,{0,4,7,9},{0,2,4,5}},{"m6",4,{0,3,7,9},{0,2,4,5}},
    {"7",4,{0,4,7,10},{0,2,4,6}},{"maj7",4,{0,4,7,11},{0,2,4,6}},
    {"m7",4,{0,3,7,10},{0,2,4,6}},{"dim7",4,{0,3,6,9},{0,2,4,6}},
    {"m7b5",4,{0,3,6,10},{0,2,4,6}},{"9",5,{0,4,7,10,14},{0,2,4,6,1}},
    {"maj9",5,{0,4,7,11,14},{0,2,4,6,1}},{"m9",5,{0,3,7,10,14},{0,2,4,6,1}}
};
static const int guitar[]={40,45,50,55,59,64},violin[]={55,62,69,76};
#define ARRAY_COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
static inline int wrap(int n,int mod){return (n%mod+mod)%mod;}
static inline double frequency(int midi,int a4){return a4*exp2((midi-69)/12.0);}
static inline unsigned notes_mask(int root,const Formula *f){
    unsigned mask=0;
    for(int i=0;i<f->count;++i)mask|=1u<<wrap(root+f->semi[i],12);
    return mask;
}
/* Spell notes by diatonic letter, including double accidentals. */
static inline void spell(int root,int interval,int degree,char out[5]){
    const char *letters="CDEFGAB";
    const int natural[]={0,2,4,5,7,9,11};
    int letter=0;
    while(letters[letter]!=note_names[root][0])++letter;
    letter=(letter+degree)%7;
    int acc=wrap(root+interval-natural[letter]+6,12)-6;
    out[0]=letters[letter];int n=1;
    while(acc>0&&n<4){out[n++]='#';--acc;}
    while(acc<0&&n<4){out[n++]='b';++acc;}
    out[n]=0;
}
static inline void formula_notes(int root,const Formula *f,char *out,size_t size){
    size_t used=0;
    out[0]=0;
    for(int i=0;i<f->count&&used<size;++i){
        char s[5];spell(root,f->semi[i],f->degree[i],s);
        int n=snprintf(out+used,size-used,"%s%s",i?"  ":"",s);
        if(n<0||(size_t)n>=size-used)break;
        used+=(size_t)n;
    }
}
static inline void keyboard_voicing(int root,const Formula *f,int inversion,int out[7]){
    int base=48+root;
    for(int i=0;i<f->count;++i)out[i]=base+f->semi[i];
    for(int i=0;i<inversion;++i){
        int first=out[0]+12;
        while(first<=out[f->count-1])first+=12;
        memmove(out,out+1,(f->count-1)*sizeof *out);out[f->count-1]=first;
    }
}
typedef struct{int fret[6],score;} Shape;
#define SHAPES 4
typedef struct{Shape best[SHAPES];int count;unsigned target;int bass,start,fret[6];} ShapeSearch;
static inline void consider_shape(ShapeSearch *s,unsigned mask,int bass,int fingers){
    if(mask!=s->target||bass!=s->bass)return;
    int min=99,max=0,first=6,last=-1,played=0,low=6,high=-1,mutes=0,sum=0;
    for(int i=0;i<6;++i){
        int f=s->fret[i];
        if(f<0)continue;
        ++played;if(low==6)low=i;high=i;
        if(f>0&&f<min)min=f;
        if(f>max)max=f;
        sum+=f;
    }
    if(min!=99&&max-min>3)return;
    for(int i=0;i<6;++i)if(s->fret[i]==min){if(first==6)first=i;last=i;}
    if(first<last){
        bool barre=true;
        for(int i=first;i<=last;++i)if(s->fret[i]>=0&&s->fret[i]<min)barre=false;
        if(barre)for(int i=first+1;i<=last;++i)if(s->fret[i]==min)--fingers;
    }
    if(fingers>4)return;
    for(int i=low;i<=high;++i)if(s->fret[i]<0)++mutes;
    int score=(min==99?0:min)*12+sum*2+(6-played)*10+mutes*22+(max-(min==99?0:min))*5;
    int pos=0;
    while(pos<s->count){
        if(!memcmp(s->best[pos].fret,s->fret,sizeof s->fret))return;
        if(score<s->best[pos].score)break;
        ++pos;
    }
    /* Duplicate can also be below the insertion point. */
    for(int i=pos;i<s->count;++i)if(!memcmp(s->best[i].fret,s->fret,sizeof s->fret))return;
    if(pos>=SHAPES)return;
    if(s->count<SHAPES)++s->count;
    for(int i=s->count-1;i>pos;--i)s->best[i]=s->best[i-1];
    s->best[pos].score=score;memcpy(s->best[pos].fret,s->fret,sizeof s->fret);
}
static inline void shape_dfs(ShapeSearch *s,int string,unsigned mask,int bass,int fingers){
    if(string==6){consider_shape(s,mask,bass,fingers);return;}
    for(int f=-1;f<=s->start+3;++f){
        if(f>0&&f<s->start)continue;
        if(f==0&&s->start>1)continue;
        int pc=wrap(guitar[string]+f,12);
        if(f>=0&&!(s->target&(1u<<pc)))continue;
        if(f>=0&&bass<0&&pc!=s->bass)continue;
        s->fret[string]=f;
        shape_dfs(s,string+1,mask|(f<0?0:1u<<pc),bass<0&&f>=0?pc:bass,fingers+(f>0));
    }
}
static inline int guitar_shapes(int root,const Formula *f,int inversion,Shape out[SHAPES]){
    ShapeSearch s={.target=notes_mask(root,f),.bass=wrap(root+f->semi[inversion],12)};
    for(s.start=1;s.start<=12;++s.start)shape_dfs(&s,0,0,-1,0);
    memcpy(out,s.best,s.count*sizeof *out);
    return s.count;
}
static inline unsigned reverse_chords(unsigned mask,int roots[24],int types[24]){
    unsigned n=0;
    for(int r=0;r<12;++r)for(int t=0;t<ARRAY_COUNT(chords);++t)
        if(notes_mask(r,&chords[t])==mask&&n<24){roots[n]=r;types[n++]=t;}
    return n;
}
#endif
