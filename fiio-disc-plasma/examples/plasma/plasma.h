#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
// A scalar light field and radial colour lookup keep blending cheap on MIPS.
enum { W=360, C=180 };
static uint16_t light[W*W];
static uint8_t radius_map[W*W],brush[17][17];
static uint32_t palette[182][512],frame[W*W];
static int wave[1024];
static int sine(unsigned a){return wave[a&1023];}
static unsigned sat(int x){return x>255?255:x<0?0:x;}
static void init_globe(void){
    for(int i=0;i<1024;i++)wave[i]=lround(1024*sin(i*6.283185307/1024));
    for(int i=0;i<W*W;i++){
        int x=i%W-C,y=i/W-C,r=(int)sqrt(x*x+y*y);
        radius_map[i]=r>180?181:r;
    }
    for(int y=-8;y<=8;y++)for(int x=-8;x<=8;x++)
        brush[y+8][x+8]=190/(1+x*x+y*y);
    for(int r=0;r<=180;r++)for(int j=0;j<512;j++){
        float edge=1.f/(1.f+(r-174)*(r-174)*.15f);
        float core=1.f/(1.f+r*r*.0016f);
        float pink=fminf(1.f,fabsf(r-86)/86.f);
        pink=pink*pink*pink;
        float f=j+core*70+edge*14;
        int red=5+f*(.48f+pink*1.6f)+edge*28;
        int green=2+f*.12f+f*f*.0026f+edge*8;
        int blue=17+f*(2.7f-1.4f*pink)+edge*60;
        palette[r][j]=0xff000000u|(sat(red)<<16)|(sat(green)<<8)|sat(blue);
    }
}
static inline void stamp(int x,int y,int power){
    if((unsigned)(x-8)>=W-16 || (unsigned)(y-8)>=W-16)return;
    for(int i=0;i<17;i++){
        uint16_t *p=light+(y-8+i)*W+x-8;
        for(int j=0;j<17;j++)p[j]+=(brush[i][j]*power)>>8;
    }
}
static void line(int x,int y,int u,int v,int power){
    int dx=u-x,dy=v-y,n=abs(dx)>abs(dy)?abs(dx):abs(dy);
    if(!n)return;
    int sx=dx*256/n,sy=dy*256/n;
    for(int i=0;i<n;i++)stamp(x+((sx*i)>>8),y+((sy*i)>>8),power);
}
// Displace the filament at several spatial frequencies. The envelope pins both ends.
static void filament(int dx,int dy,int phase,int t,int power,int width,int sparks){
    int x=C,y=C;
    for(int i=1;i<=48;i++){
        int env=sine(i*512/48);
        int bend=(sine(phase+i*17-t*2)*14+sine(phase*3+i*39+t*3)*6+
            sine(phase+i*102-t*5)*3+sine(i*367+phase+t*8)*(2+sparks))>>10;
        bend=(bend*env*width)>>20;
        int u=C+dx*i/48-dy*bend/170;
        int v=C+dy*i/48+dx*bend/170;
        line(x,y,u,v,power);
        if(i==34 && (phase&1)){
            int side=phase&2?1:-1;
            int a=u,b=v;
            for(int k=1;k<=12;k++){
                int off=side*(k*3+(sine(phase+k*63+t*4)>>8));
                int m=u+dx*k/54-dy*off/170,n=v+dy*k/54+dx*off/170;
                line(a,b,m,n,power*(13-k)/23);a=m;b=n;
            }
        }
        x=u;y=v;
    }
    stamp(x,y,power*3);
}
typedef struct {int bass,air,pull,x,y;unsigned clock;} Globe;
static void draw_globe(Globe *g,unsigned energy,int touching,int x,int y){
    int b=sat((energy>>16)/26),h=sat((energy&65535)/12);
    g->bass=b>g->bass?b:g->bass*85/100;
    g->air=h>g->air?h:g->air*73/100;
    if(touching){g->pull=256;g->x=x-C;g->y=y-C;}
    else g->pull=g->pull*3/4;
    g->clock+=5+g->air/22+g->bass/48;
    int t=g->clock&65535;
    memset(light,0,sizeof light);
    for(int i=0;i<19;i++){
        int p=i*719;
        int a=i*1024/19+(sine(p+t/4)>>5)+(sine(3*p+t/2)>>6)+(sine(t/7)>>4);
        int dx=sine(a+256)*170/1024,dy=sine(a)*170/1024;
        int power=44+(sine(p+t)>>5)+g->bass/4+g->air/7;
        power=power*(512-g->pull)/512;
        filament(dx,dy,p,t,power,1024,g->air/70);
    }
    if(g->pull>5)for(int i=0;i<6;i++)
        filament(g->x,g->y,i*291,t,(68+g->bass/5)*g->pull/256,1650,g->air/80);
    int size=12+g->bass/28;
    for(int i=0;i<W*W;i++){
        int r=radius_map[i],f=light[i];
        if(r<size) f=6+125*r*r*r/(size*size*size);
        else if(r<size+16) f=f*(r-size)/16+4800/(24+(r-size)*(r-size));
        frame[i]=palette[r][f>511?511:f];
    }
}
