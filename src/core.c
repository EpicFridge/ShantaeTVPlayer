/* SPDX-License-Identifier: GPL-2.0-or-later - see core.h */
#include "core.h"
#include <string.h>
#include <math.h>
typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef int16_t s16;
const char *core_error; unsigned core_error_pc;
static u16 rom[0x400000];
static u16 ram[0x4000];                 /* work RAM, plus register shadows */
static u16 *const V=ram+0x2800,*const SCROLL=ram+0x2900,*const PAL=ram+0x2b00,*const SPR=ram+0x2c00;
static u16 *const AR=ram+0x3000,*const AP=ram+0x3200,*const AC=ram+0x3400;
static unsigned keys;

/* ---------------- loading ---------------- */
static u32 crc32(const uint8_t *p,size_t n){u32 c=~0u;while(n--){c^=*p++;for(int k=0;k<8;k++)c=(c>>1)^(0xEDB88320u&-(c&1));}return ~c;}
/* start, end, address the game's code expects (16-bit words) */
static const u32 blocks[][3]={
 {0x00000,0x10000,0x00000},                                   /* code and tables */
 {0x10000,0x914f6,0x40000},                                   /* music */
 {0xc08bd,0xc1035,0xc14f6},{0x0c4f3,0x0ef10,0xc1c6e},{0xbd4d4,0xbf075,0xc468b},
 {0xc0090,0xc08bd,0xc622c},{0xbf075,0xc0090,0xc6a59},{0xbb552,0xbd4d4,0xc7a74},
 {0xb485e,0xb94e0,0xc99f6},{0x0ef10,0x0fb1f,0xce678},{0xb94e0,0xbb552,0xcf287}, /* effects */
 {0x914f6,0xb485e,0xe0000}};                                  /* graphics */
const char *core_load(const uint8_t *f,size_t n){
  if(n!=1581162||crc32(f,n)!=0x7051429du)return "This isn't the original Shantae.bin.\n\nIt needs the untouched 1,581,162-byte file from the Internet Archive, not a converted or patched one.";
  memset(rom,0,sizeof rom);
  for(unsigned b=0;b<sizeof blocks/sizeof*blocks;b++)
    for(u32 a=blocks[b][0],d=blocks[b][2];a<blocks[b][1];a++,d++)rom[d]=f[a*2]|f[a*2+1]<<8;
  rom[0x5db5]=0x3800;rom[0x5ecb]=0;rom[0x5ecc]=0xe;           /* graphics now start at bank 0xE */
  return NULL;
}

/* ---------------- sound ---------------- */
static struct{u32 addr;int shift,sig,step;double rate,acc;}ch[16];
static int difftab[49*16];
static void adpcm_init(void){for(int s=0;s<49;s++){int v=(int)floor(16.0*pow(11.0/10.0,s));
  for(int n=0;n<16;n++){int d=v*!!(n&4)+v/2*!!(n&2)+v/4*!!(n&1)+v/8;difftab[s*16+n]=n&8?-d:d;}}}
static u16 rd(u32 a);
static void ch_stop(int c){u16 m=~(1<<c);AC[0]&=m;AC[0xf]&=m;AR[c*16+1]&=0x7fff;AC[0x16]&=m;AC[0xa]&=m;}
static int fetch(int c){
  u16*r=AR+c*16;static const int8_t sh[8]={-1,-1,-1,-1,2,4,6,8};
  r[9]=r[0xb];int tone=r[1]>>12&3;u16 raw=tone?rd(ch[c].addr):r[0xb];
  int end=0;
  if(r[1]&0x8000){
    if(tone&&raw==0xffff)end=1;
    else{int n=raw>>ch[c].shift&15;ch[c].sig+=difftab[ch[c].step*16+n];
      if(ch[c].sig>2047)ch[c].sig=2047;if(ch[c].sig<-2048)ch[c].sig=-2048;
      ch[c].step+=sh[n&7];if(ch[c].step>48)ch[c].step=48;if(ch[c].step<0)ch[c].step=0;
      r[0xb]=(u16)(ch[c].sig<<4)^0x8000;}
  }else if(r[1]&0x4000){if(tone&&raw==0xffff)end=1;else r[0xb]=raw;}
  else if(tone){raw=ch[c].shift?raw&0xff00:raw<<8;raw|=raw>>8;if(raw==0xffff)end=1;else r[0xb]=raw;}
  if(end){if(tone==1){ch_stop(c);return 0;}
    ch[c].addr=(u32)(r[1]>>6&0x3f)<<16|r[2];ch[c].shift=0;r[1]&=0x7fff;}
  return 1;
}
static void mix(s16*out){
  s32 L=0,R=0;
  for(int c=0;c<16;c++){if(!(AC[0xf]>>c&1))continue;
    u16*r=AR+c*16;int play=1;ch[c].acc+=ch[c].rate;
    while(ch[c].acc>=ARATE){ch[c].acc-=ARATE;if(!(play=fetch(c)))break;
      if(r[1]&0x8000){if((ch[c].shift+=4)>=16){ch[c].shift=0;ch[c].addr++;}}
      else if(r[1]&0x4000)ch[c].addr++;
      else if((ch[c].shift+=8)>=16){ch[c].shift=0;ch[c].addr++;}}
    if(!play)continue;
    s32 s=(s16)(r[0xb]^0x8000);
    if(!(AC[0xd]&0x200)){s32 p=(s16)(r[9]^0x8000);int k=(int)(ch[c].acc/ARATE*256);s=((s*k)>>8)+((p*(256-k))>>8);}
    s=s*(r[5]&0x7f)>>7;
    s32 vol=r[3]&0x7f,pan=r[3]>>8&0x7f,pl,pr;
    if(pan<0x40){pl=0x7f*vol;pr=pan*2*vol;}else{pl=(0x7f-pan)*2*vol;pr=0x7f*vol;}
    L+=(s16)s*(s16)pl>>14;R+=(s16)s*(s16)pr>>14;}
  int sh=(AC[0xd]&0xc0)?2:4;L=(L>>sh)*AC[1]>>7;R=(R>>sh)*AC[1]>>7;
  out[0]=L>32767?32767:L<-32768?-32768:L;out[1]=R>32767?32767:R<-32768?-32768:R;
}
static void actrl_w(int o,u16 d){
  switch(o){
  case 0:{u16 chg=AC[0]^d;for(int c=0;c<16;c++){u16 m=1<<c;if(!(chg&m))continue;
    if(!(d&m)){ch_stop(c);continue;}
    if(AC[0xf]&m)continue;
    AC[0]|=m;if(!(AC[0xb]&m)){AC[0xf]|=m;ch[c].addr=(u32)(AR[c*16+1]&0x3f)<<16|AR[c*16];}
    ch[c].sig=ch[c].step=ch[c].shift=0;}break;}
  case 1:AC[1]=d&0x7f;break;
  case 3:case 0xb:case 0x17:AC[o]&=~d;break;
  case 0xa:AC[o]=0;for(int c=0;c<16;c++)if(d&AC[0xf]&1<<c){ch_stop(c);AC[0xb]|=1<<c;}break;
  case 0xd:AC[o]=d&0x9fe8;break;
  case 0xf:break;
  default:AC[o]=d;}
}

/* ---------------- memory ---------------- */
static u32 r[8];enum{SP,R1,R2,R3,R4,BP,SR,PC};
static int line;static int irq0,in_irq,irq_en,fir=1;static u32 sb;
static void vid_irq(void){irq0=(V[0x62]&V[0x63])!=0;}
static u16 rd(u32 a){
  a&=0x3fffff;if(a>=0x4000)return rom[a];
  if((a&0xff00)==0x2800){if((a&0xff)==0x38)return line;return ram[a];}
  if(a>=0x3d00){switch(a){
    case 0x3d01:return keys;case 0x3d06:case 0x3d0b:return 0;
    case 0x3d2c:case 0x3d2d:{u16 v=ram[a];ram[a]=(v<<1|((v>>14^v>>13)&1))&0x7fff;return v;}
    case 0x3d2f:return r[SR]>>10&0x3f;case 0x3e02:return 0;}
    return ram[a];}
  return ram[a];
}
static void wr(u32 a,u16 d){
  a&=0x3fffff;if(a>=0x4000)return;
  if(a<0x2800||(a>=0x2900&&a<0x3000)){ram[a]=d;return;}
  if(a<0x2900){int o=a&0xff;switch(o){
    case 0x10:case 0x16:V[o]=d&0x1ff;return;case 0x11:case 0x17:V[o]=d&0xff;return;
    case 0x2a:V[o]=d&3;return;case 0x62:V[o]=d&7;vid_irq();return;case 0x63:V[o]&=~d;vid_irq();return;
    case 0x70:V[o]=d&0x3fff;return;case 0x71:V[o]=d&0x3ff;return;
    case 0x72:{u32 n=d&0x3ff;if(!n)n=0x400;for(u32 j=0;j<n;j++)SPR[(V[0x71]+j)&0x3ff]=rd(V[0x70]+j);
      V[0x72]=0;if(V[0x62]&4){V[0x63]|=4;vid_irq();}return;}
    default:V[o]=d;return;}}
  if(a<0x3200){int o=a&0xf;ram[a]=o==3?d&0x7f7f:o==5?d&0xff7f:o==0xd?d&0xfe00:d;return;}
  if(a<0x3400){int o=a&0xf,c=a>>4&15;ram[a]=o<4?d&7:d;
    if(a<0x3300&&(o==0||o==4)){ch[c].rate=((u32)AP[c*16]<<16|AP[c*16+4])*281250.0/524288.0;ch[c].acc=0;}return;}
  if(a<0x3800){actrl_w(a&0x3ff,d);return;}
  if(a==0x3d2f){r[SR]=(r[SR]&0x3ff)|(d&0x3f)<<10;return;}
  if(a==0x3d2c||a==0x3d2d){ram[a]=d&0x7fff;return;}
  if(a==0x3e02){if(!(d&0xc000)){u32 s=(ram[0x3e01]&0x3f)<<16|ram[0x3e00],t=ram[0x3e03]&0x3fff;
    for(u32 j=0;j<d;j++)wr((t+j)&0x3fff,rd(s+j));s+=d;ram[0x3e00]=s;ram[0x3e01]=s>>16&0x3f;ram[0x3e03]=(t+d)&0x3fff;}return;}
  ram[a]=d;
}
uint16_t core_peek(uint32_t a){return a<0x4000?ram[a]:rom[a&0x3fffff];}

/* ---------------- unSP CPU ---------------- */
#define FN 0x200
#define FZ 0x100
#define FS 0x80
#define FC 0x40
static int cyc;
static u32 lpc(void){return (r[SR]&0x3f)<<16|r[PC];}
static void addpc(s32 o){u32 n=lpc()+o;r[PC]=n&0xffff;r[SR]=(r[SR]&0xffc0)|(n>>16&0x3f);}
static u16 imm(void){u16 v=rd(lpc());addpc(1);return v;}
static void push(u32 v,u32*p){wr(*p,v);*p=(u16)(*p-1);}
static u16 pop(u32*p){*p=(u16)(*p+1);return rd(*p);}
static void bad(u16 op){(void)op;if(!core_error){core_error="The game hit an instruction this player doesn't know.";core_error_pc=lpc();}}
static void nz(u32 v){r[SR]&=~(FN|FZ);if(v&0x8000)r[SR]|=FN;if(!(u16)v)r[SR]|=FZ;}
static void nzsc(u32 v,u16 a,u16 b){r[SR]&=~(FN|FZ|FS|FC);if((v>>16&1)!=((a^b)>>15&1))r[SR]|=FS;
  if(v&0x8000)r[SR]|=FN;if(!(u16)v)r[SR]|=FZ;if(v>>16&1)r[SR]|=FC;}
static void group_f(u16 op){
  int a=op>>9&7,b=op&7;
  switch(op>>6&7){
  case 0:{cyc-=12;u32 v=r[a]*r[b];if(r[b]&0x8000)v-=r[a]<<16;r[R4]=v>>16;r[R3]=(u16)v;return;}
  case 1:if((op&0xf3c0)==0xf040){cyc-=9;u16 t=imm();push(r[PC],&r[SP]);push(r[SR],&r[SP]);r[PC]=t;r[SR]=(r[SR]&0xffc0)|(op&0x3f);return;}break;
  case 2:if((op&0xffc0)==0xfe80){cyc-=5;r[PC]=rd(lpc());r[SR]=(r[SR]&0xffc0)|(op&0x3f);return;}break;
  case 4:if((op&0xf1f8)==0xf108){cyc-=12;u32 v=r[a]*r[b];if(r[b]&0x8000)v-=r[a]<<16;if(r[a]&0x8000)v-=r[b]<<16;r[R4]=v>>16;r[R3]=(u16)v;return;}break;
  case 5:cyc-=2;switch(op&0x3f){
    case 0:case 2:case 8:irq_en=0;return;case 1:case 3:case 9:irq_en=1;return;
    case 4:fir=1;return;case 5:fir=0;return;case 0xc:case 0xe:return;
    case 0x25:case 0x2d:case 0x35:case 0x3d:return;}break;
  case 6:case 7:{int n=(op>>3&7)+((op&0x40)?8:0);if(!n)n=16;u16 v[16];int64_t t=0;
    for(int i=0;i<n;i++){v[i]=rd(r[a]+i);t+=(s32)(s16)v[i]*(s16)rd(r[b]+i);}
    sb=0;if(fir)for(int i=n-1;i>0;i--)wr(r[a]+i,v[i-1]);
    r[a]=(u16)(r[a]+n);r[b]=(u16)(r[b]+n);r[R4]=(u16)(t>>16);r[R3]=(u16)t;return;}
  }
  bad(op);
}
static void step(void){
  u16 op=imm();int op0=op>>12,a=op>>9&7,op1=op>>6&7,n=op>>3&7,b=op&7;
  if(op0==15){group_f(op);goto irq;}
  if(a==7&&op1<2){
    u32 f=r[SR];int N=!!(f&FN),Z=!!(f&FZ),S=!!(f&FS),C=!!(f&FC),t;
    switch(op0){case 0:t=!C;break;case 1:t=C;break;case 2:t=!S;break;case 3:t=S;break;case 4:t=!Z;break;case 5:t=Z;break;
      case 6:t=!N;break;case 7:t=N;break;case 8:t=Z||!C;break;case 9:t=!Z&&C;break;case 10:t=Z||S;break;case 11:t=!(Z||S);break;
      case 12:t=N==S;break;case 13:t=N!=S;break;default:t=1;}
    if(t){cyc-=4;addpc(op1?-(op&0x3f):(op&0x3f));}else cyc-=2;goto irq;}
  if(op0==14){bad(op);return;}
  int lo=op1<<4|op0;
  if(lo==0x2d){cyc-=4+2*n;while(n--)push(r[a--&7],&r[b]);goto irq;}
  if(lo==0x29){
    if(op==0x9a98){cyc-=8;r[SR]=pop(&r[SP]);r[PC]=pop(&r[SP]);in_irq=0;return;}
    cyc-=4+2*n;while(n--){a=(a+1)&7;r[a]=pop(&r[b]);}goto irq;}
  {u16 x=r[a],y=0;u32 ad=0;int st=op0==13,p=a==7;
  switch(op1){
  case 0:cyc-=6;ad=(u16)(r[BP]+(op&0x3f));if(!st)y=rd(ad);break;
  case 1:cyc-=2;y=op&0x3f;break;
  case 3:{cyc-=6+p;int ds=n&4,m=n&3;
    if(m==3){r[b]=(u16)(r[b]+1);if(ds&&!r[b])r[SR]+=0x400;}
    ad=ds?((r[SR]>>10&0x3f)<<16|r[b]):r[b];if(!st)y=rd(ad);
    if(m==1){r[b]=(u16)(r[b]-1);if(ds&&r[b]==0xffff)r[SR]-=0x400;}
    if(m==2){r[b]=(u16)(r[b]+1);if(ds&&!r[b])r[SR]+=0x400;}
    r[SR]&=0xffff;break;}
  case 4:
    if(n==0){cyc-=p?5:3;y=r[b];}
    else if(n==1){cyc-=p?5:4;x=r[b];y=imm();}
    else if(n==2){cyc-=p?8:7;x=r[b];ad=imm();if(!st)y=rd(ad);}
    else if(n==3){cyc-=p?8:7;y=x;x=r[b];ad=imm();}
    else{cyc-=p?5:3;u32 s=r[b]<<4|sb;if(s&0x80000)s|=0xf00000;s>>=n-3;sb=s&15;y=s>>4;}
    break;
  case 5:cyc-=p?5:3;
    if(n&4){u32 s=(r[b]<<4|sb)>>(n-3);sb=s&15;y=s>>4;}
    else{u32 s=(sb<<16|r[b])<<(n+1);sb=s>>16&15;y=s;}break;
  case 6:{cyc-=p?5:3;u32 s=(sb<<16|r[b])<<4|sb;if(n&4){s>>=n-3;sb=s&15;}else{s<<=n+1;sb=s>>20&15;}y=s>>4;break;}
  case 7:cyc-=p?6:5;ad=op&0x3f;y=rd(ad);break;
  default:break;}
  u32 v;int fl=!p,c=!!(r[SR]&FC);
  switch(op0){
  case 0:v=x+y;if(fl)nzsc(v,x,y);break;
  case 1:v=x+y+c;if(fl)nzsc(v,x,y);break;
  case 2:v=x+(u16)~y+1u;if(fl)nzsc(v,x,~y);break;
  case 3:v=x+(u16)~y+(u32)c;if(fl)nzsc(v,x,~y);break;
  case 4:v=x+(u16)~y+1u;if(fl)nzsc(v,x,~y);goto irq;
  case 6:v=-(u32)y;if(fl)nz(v);break;
  case 8:v=x^y;if(fl)nz(v);break;
  case 9:v=y;if(fl)nz(v);break;
  case 10:v=x|y;if(fl)nz(v);break;
  case 11:v=x&y;if(fl)nz(v);break;
  case 12:v=x&y;if(fl)nz(v);goto irq;
  case 13:
    if(op1==4&&n==3){wr(ad,x);goto irq;}
    wr(ad,x);goto irq;
  default:goto irq;}
  if(op1==4&&n==3)wr(ad,v);else r[a]=(u16)v;}
irq:
  if(irq0&&irq_en&&!in_irq){in_irq=1;push(r[PC],&r[SP]);push(r[SR],&r[SP]);r[PC]=rd(0xfff8);r[SR]=0;}
}

/* ---------------- picture ---------------- */
static u16 lb[SW];
static void strip(u32 gfx,u32 tile,int tw,int th,int row,int dx,int fx,int fy,u32 pal,int bpp,int blend){
  u32 per=bpp*tw/16,m=gfx+per*th*tile+per*(fy?row^(th-1):row),bits=0;int nb=0;static const uint8_t lv[4]={8,16,24,32};int al=lv[V[0x2a]&3];
  for(int i=0;i<tw;i++){
    int x=(dx+(fx?tw-1-i:i))&0x1ff;bits<<=bpp;
    if(nb<bpp){u16 w=rd(m++);w=w<<8|w>>8;bits|=(u32)w<<(bpp-nb);nb+=16;}
    nb-=bpp;u32 p=pal+(bits>>16);bits&=0xffff;if(x>=SW)continue;
    u16 c=PAL[p&0xff];if(c&0x8000)continue;
    if(blend){u16 o=lb[x];int q=32-al;
      c=((q*(o>>10&31)+al*(c>>10&31))>>5)<<10|((q*(o>>5&31)+al*(c>>5&31))>>5)<<5|((q*(o&31)+al*(c&31))>>5);}
    lb[x]=c;}
}
static void page(int y,int pri,u32 gfx,const u16*sc,const u16*t){
  u16 at=t[0],ct=t[1];if(!(ct&8)||(at>>12&3)!=pri||(ct&1))return;
  int th=8<<(at>>6&3),tw=8<<(at>>4&3),bpp=((at&3)+1)*2,cols=512/tw,yy=(y+sc[1])&0xff,xs=sc[0];
  if(ct&0x10)xs+=(s16)SCROLL[(y+sc[1])&0xff];
  int first=xs>>(3+(at>>4&3));
  for(int i=0;i<(SW+tw)/tw;i++){
    int c=(i+first)&(cols-1);u32 ta=(ct&4)?0:c+cols*(yy/th);u16 tile=rd(t[2]+ta);if(!tile)continue;
    u16 A=at,C=ct;
    if(!(ct&2)){u16 e=rd(t[3]+ta/2);e=c&1?e>>8:e&0xff;A=(A&~0xf0c)|(e>>2&0xc)|(e<<8&0xf00);C=(C&~0x100)|(e<<2&0x100);}
    strip(gfx,tile,tw,th,yy%th,i*tw-(xs&(tw-1)),A&4,A&8,((A&0xf00)>>4)>>bpp<<bpp,bpp,C&0x100);}
}
static void sprites(int y,int pri,u32 gfx){
  if(!(V[0x42]&1))return;
  for(int i=0;i<256;i++){u16*s=SPR+i*4;u16 A=s[3];if(!s[0]||(A>>12&3)!=pri)continue;
    int th=8<<(A>>6&3),tw=8<<(A>>4&3),bpp=((A&3)+1)*2,x=(s16)s[1],yy=(s16)s[2];
    if(!(V[0x42]&2)){x=160+x-tw/2;yy=128-yy-th/2;}
    int row=(y-yy)&0x1ff;if(row>=th)continue;
    strip(gfx,s[0],tw,th,row,x&0x1ff,A&4,A&8,((A&0xf00)>>4)>>bpp<<bpp,bpp,A&0x4000);}
}
static void draw(uint32_t*px){
  for(int y=0;y<SH;y++){memset(lb,0,sizeof lb);
    for(int p=0;p<4;p++){page(y,p,64u*V[0x20],V+0x10,V+0x12);page(y,p,64u*V[0x21],V+0x16,V+0x18);sprites(y,p,64u*V[0x22]);}
    int fade=V[0x30]&0xff;
    for(int x=0;x<SW;x++){u16 c=lb[x];int R=c>>10&31,G=c>>5&31,B=c&31;R=R<<3|R>>2;G=G<<3|G>>2;B=B<<3|B>>2;
      if(fade){R=R>fade?R-fade:0;G=G>fade?G-fade:0;B=B>fade?B-fade:0;}
      *px++=(u32)R<<16|G<<8|B;}}
}

/* ---------------- machine ---------------- */
static double afrac,rfrac;
static void rng(int a){u16 v=ram[a];ram[a]=(v<<1|((v>>14^v>>13)&1))&0x7fff;}
void core_reset(void){
  adpcm_init();memset(ram,0,sizeof ram);memset(ch,0,sizeof ch);memset(r,0,sizeof r);
  ram[0x3d2c]=0x1418;ram[0x3d2d]=0x1658;V[0x42]=1;V[0x3c]=0x20;
  AC[0x14]=AC[0x15]=0x3f;irq0=in_irq=irq_en=0;fir=1;sb=0;cyc=0;afrac=rfrac=0;core_error=NULL;r[PC]=rom[0xfff7];
}
int core_frame(uint32_t*pix,int16_t*au,unsigned k){
  int n=0;keys=k;
  for(line=0;line<262;line++){
    if(line==0){V[0x63]&=~1;vid_irq();}
    if(line==SH){draw(pix);if(V[0x62]&1){V[0x63]|=1;vid_irq();}}
    cyc+=27000000/60/262;
    while(cyc>0&&!core_error){step();if(r[PC]==0xc03b&&r[SR]<0x10000&&!irq0&&!(r[SR]&0x3f)&&(u16)r[R1]==ram[0x260b])cyc=0;} /* idle: waiting for vblank */
    for(rfrac+=1234.0/60/262;rfrac>=1;rfrac-=1){rng(0x3d2c);rng(0x3d2d);} /* free-running, same guess as MAME */
    for(afrac+=ARATE/60/262;afrac>=1;afrac-=1)mix(au+2*n++);
  }
  return n;
}
