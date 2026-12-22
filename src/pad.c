/* Controllers. Every source that has data is combined, so a silent virtual pad can't block a real one.
   SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winternl.h>
#include <mmsystem.h>
#include <hidusage.h>
#include <hidpi.h>
#include <stdio.h>
#include <stdlib.h>
#include "sony.h"
#include "pad.h"
#define SONY 0x054c
#define VDESK 0x001f                            /* Virtual Desktop's fake gamepad */

/* ---- XInput ---- */
typedef struct{WORD b;BYTE lt,rt;SHORT lx,ly,rx,ry;}XPad;typedef struct{DWORD n;XPad p;}XState;
static DWORD(WINAPI*xget)(DWORD,XState*);static int xseen;
static unsigned xinput(void){
  static int wait[4];unsigned k=0;if(!xget)return 0;
  for(int i=0;i<4;i++){if(wait[i]){wait[i]--;continue;}XState s;if(xget(i,&s)){wait[i]=60+i*7;xseen&=~(1<<i);continue;}xseen|=1<<i;WORD b=s.p.b;
    if(b&4||s.p.lx<-12000)k|=K_LEFT;if(b&8||s.p.lx>12000)k|=K_RIGHT;if(b&1||s.p.ly>16000)k|=K_UP;if(b&2||s.p.ly<-16000)k|=K_DOWN;
    if(b&0x1000)k|=K_JUMP;if(b&0x4000)k|=K_WHIP;if(b&0x2000)k|=K_FIRE;if(b&0x8000)k|=K_SMOKE;if(b&0x10)k|=K_START;}
  return k;
}

/* ---- Raw Input: Sony pads byte by byte, other pads through their own descriptor ---- */
typedef struct{HANDLE dev;DWORD vid,pid;int skip,len,id,ok;unsigned keys;PHIDP_PREPARSED_DATA pp;USHORT il;HIDP_VALUE_CAPS vc[32];USHORT nvc;}Raw;
static Raw raw[16];
static Raw*raw_find(HANDLE h){
  Raw*e=NULL;for(int i=0;i<16;i++){if(raw[i].dev==h)return &raw[i];if(!raw[i].dev&&!e)e=&raw[i];}
  if(!e)return NULL;memset(e,0,sizeof*e);e->dev=h;e->skip=1;
  RID_DEVICE_INFO di={.cbSize=sizeof di};UINT z=sizeof di;
  if(GetRawInputDeviceInfoW(h,RIDI_DEVICEINFO,&di,&z)==(UINT)-1||di.dwType!=RIM_TYPEHID)return e;
  e->vid=di.hid.dwVendorId;e->pid=di.hid.dwProductId;
  wchar_t nm[512]=L"";z=511;GetRawInputDeviceInfoW(h,RIDI_DEVICENAME,nm,&z);
  if(e->vid==SONY){e->skip=0;return e;}
  if(e->vid==VDESK||wcsstr(nm,L"IG_")||wcsstr(nm,L"ig_"))return e;         /* IG_ = XInput already reads it */
  z=0;GetRawInputDeviceInfoW(h,RIDI_PREPARSEDDATA,NULL,&z);if(!z||!(e->pp=malloc(z)))return e;
  HIDP_CAPS c;e->nvc=32;
  if(GetRawInputDeviceInfoW(h,RIDI_PREPARSEDDATA,e->pp,&z)==(UINT)-1||HidP_GetCaps(e->pp,&c)!=HIDP_STATUS_SUCCESS||
     HidP_GetValueCaps(HidP_Input,e->vc,&e->nvc,e->pp)!=HIDP_STATUS_SUCCESS){free(e->pp);e->pp=NULL;return e;}
  e->skip=0;return e;
}
static unsigned generic(Raw*p,BYTE*r,int n){
  unsigned k=0;USAGE u[64];ULONG nu=64,b=0;
  if(HidP_GetUsages(HidP_Input,HID_USAGE_PAGE_BUTTON,0,u,&nu,p->pp,(PCHAR)r,n)==HIDP_STATUS_SUCCESS)for(ULONG i=0;i<nu;i++)if(u[i]>=1&&u[i]<=32)b|=1u<<(u[i]-1);
  if(b&1)k|=K_JUMP;if(b&2)k|=K_FIRE;if(b&4)k|=K_WHIP;if(b&8)k|=K_SMOKE;if(b&0x280)k|=K_START;
  for(int i=0;i<p->nvc;i++){HIDP_VALUE_CAPS*c=&p->vc[i];USAGE us=c->IsRange?c->Range.UsageMin:c->NotRange.Usage;ULONG v;
    if(c->UsagePage!=1||(us!=0x30&&us!=0x31&&us!=0x39)||HidP_GetUsageValue(HidP_Input,1,0,us,&v,p->pp,(PCHAR)r,n)!=HIDP_STATUS_SUCCESS)continue;
    LONG lo=c->LogicalMin,hi=c->LogicalMax,x=(LONG)v;
    if(us==0x39){int cnt=hi-lo+1;x-=lo;if(x<0||x>=cnt||cnt<4)continue;if(cnt==4)x*=2;
      if(x==7||x<=1)k|=K_UP;if(x>=1&&x<=3)k|=K_RIGHT;if(x>=3&&x<=5)k|=K_DOWN;if(x>=5&&x<=7)k|=K_LEFT;continue;}
    if(hi<=lo){lo=0;hi=c->BitSize>=1&&c->BitSize<31?(1<<c->BitSize)-1:65535;}
    if(lo<0&&c->BitSize<32&&(v>>(c->BitSize-1)&1))x=(LONG)(v|~0ul<<c->BitSize);
    double f=(double)(x-lo)/((double)hi-lo);
    if(us==0x30){if(f<.25)k|=K_LEFT;if(f>.75)k|=K_RIGHT;}else{if(f<.2)k|=K_UP;if(f>.8)k|=K_DOWN;}}
  return k;
}
static uint8_t lastrep[16];
void pad_raw(LPARAM l){
  static union{RAWINPUT r;BYTE b[4096];}in;UINT z=sizeof in;
  if(GetRawInputData((HRAWINPUT)l,RID_INPUT,&in,&z,sizeof(RAWINPUTHEADER))==(UINT)-1||in.r.header.dwType!=RIM_TYPEHID)return;
  Raw*p=raw_find(in.r.header.hDevice);if(!p||p->skip)return;
  int n=in.r.data.hid.dwSizeHid;
  for(DWORD i=0;i<in.r.data.hid.dwCount;i++){BYTE*r=in.r.data.hid.bRawData+i*n;p->len=n;p->id=r[0];
    if(p->vid==SONY){memcpy(lastrep,r,n<16?n:16);int k=sony_decode(r,n,p->pid);if(k>=0){p->keys=k;p->ok=1;}}
    else{p->keys=generic(p,r,n);p->ok=1;}}
}
void pad_change(WPARAM w,LPARAM l){if(w!=GIDC_REMOVAL)return;for(int i=0;i<16;i++)if(raw[i].dev==(HANDLE)l){free(raw[i].pp);memset(&raw[i],0,sizeof raw[i]);}}

/* ---- direct HID: opens Sony pads itself, on background threads ---- */
typedef struct{volatile LONG used,keys,len,id,ok,err;DWORD pid;wchar_t path[512];}Hid;
static Hid hid[4];
static DWORD WINAPI hid_read(void*a){
  Hid*h=a;HANDLE f=CreateFileW(h->path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0);
  if(f==INVALID_HANDLE_VALUE)h->err=GetLastError();
  else{static __thread BYTE b[2048];DWORD n;h->err=0;
    while(ReadFile(f,b,sizeof b,&n,0)&&n){h->len=n;h->id=b[0];int k=sony_decode(b,n,h->pid);if(k>=0){h->keys=k;h->ok=1;}}
    CloseHandle(f);}
  h->keys=0;h->ok=0;Sleep(2000);h->used=0;return 0;
}
static DWORD WINAPI hid_scan(void*a){(void)a;
  for(;;Sleep(2000)){RAWINPUTDEVICELIST l[128];UINT n=128;n=GetRawInputDeviceList(l,&n,sizeof*l);if(n==(UINT)-1)continue;
    for(UINT i=0;i<n;i++){if(l[i].dwType!=RIM_TYPEHID)continue;RID_DEVICE_INFO d={.cbSize=sizeof d};UINT z=sizeof d;
      if(GetRawInputDeviceInfoW(l[i].hDevice,RIDI_DEVICEINFO,&d,&z)==(UINT)-1||d.hid.dwVendorId!=SONY||d.hid.usUsagePage!=1||(d.hid.usUsage!=5&&d.hid.usUsage!=4))continue;
      wchar_t p[512]=L"";z=511;if(GetRawInputDeviceInfoW(l[i].hDevice,RIDI_DEVICENAME,p,&z)==(UINT)-1||!p[0])continue;
      int have=0,fr=-1;for(int j=0;j<4;j++){if(hid[j].used){if(!wcscmp(hid[j].path,p))have=1;}else fr=j;}
      if(have||fr<0)continue;Hid*h=&hid[fr];wcscpy(h->path,p);h->pid=d.hid.dwProductId;h->keys=h->ok=h->len=h->id=0;h->used=1;
      HANDLE t=CreateThread(0,0,hid_read,h,0,0);if(t)CloseHandle(t);else h->used=0;}}
}

/* ---- old joystick interface, Sony only, when nothing else is reading ---- */
static unsigned joy(void){
  static int wait[16];unsigned k=0;
  for(int i=0;i<16;i++){if(wait[i]){wait[i]--;continue;}JOYCAPSW c;JOYINFOEX j={sizeof j,JOY_RETURNALL};
    if(joyGetDevCapsW(i,&c,sizeof c)||c.wMid!=SONY||joyGetPosEx(i,&j)){wait[i]=120+i*5;continue;}
    if(j.dwXpos<16000)k|=K_LEFT;if(j.dwXpos>49000)k|=K_RIGHT;if(j.dwYpos<12000)k|=K_UP;if(j.dwYpos>53000)k|=K_DOWN;
    if(j.dwPOV<=36000){int a=j.dwPOV/100;if(a>=315||a<=45)k|=K_UP;if(a>=45&&a<=135)k|=K_RIGHT;if(a>=135&&a<=225)k|=K_DOWN;if(a>=225&&a<=315)k|=K_LEFT;}
    DWORD b=j.dwButtons;if(b&2)k|=K_JUMP;if(b&1)k|=K_WHIP;if(b&4)k|=K_FIRE;if(b&8)k|=K_SMOKE;if(b&0x200)k|=K_START;}
  return k;
}

void pad_open(HWND w){
  const wchar_t*n[]={L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"};
  for(int i=0;i<3&&!xget;i++){HMODULE m=LoadLibraryW(n[i]);if(m)xget=(void*)GetProcAddress(m,"XInputGetState");}
  RAWINPUTDEVICE d[2]={{1,5,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,w},{1,4,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,w}};
  RegisterRawInputDevices(d,2,sizeof*d);
  HANDLE t=CreateThread(0,0,hid_scan,0,0,0);if(t)CloseHandle(t);
}
unsigned pad_keys(void){
  unsigned k=xinput();int live=0;
  for(int i=0;i<16;i++)if(raw[i].dev&&raw[i].ok){k|=raw[i].keys;live|=raw[i].vid==SONY;}
  for(int i=0;i<4;i++)if(hid[i].used&&hid[i].ok){k|=hid[i].keys;live=1;}
  return live?k:k|joy();
}
void pad_info(wchar_t*o,int n){
  int c=swprintf(o,n,L"Hold a button on the controller while pressing F1.\n\n"),any=0;
#define P(...) do{if(c<n-200)c+=swprintf(o+c,n-c,__VA_ARGS__);any=1;}while(0)
  for(int i=0;i<4;i++)if(xseen>>i&1)P(L"Xbox-style pad in slot %d\n",i+1);
  for(int i=0;i<16;i++)if(raw[i].dev&&raw[i].vid)P(L"Raw %04X:%04X  report %02X, %d bytes, %ls, keys %03X\n",(unsigned)raw[i].vid,(unsigned)raw[i].pid,raw[i].id,raw[i].len,raw[i].skip?L"ignored":raw[i].ok?L"reading":L"not understood",raw[i].keys);
  for(int i=0;i<4;i++)if(hid[i].used)P(L"Direct %04X  report %02X, %d bytes, %ls, error %d, keys %03X\n",(unsigned)hid[i].pid,(int)hid[i].id,(int)hid[i].len,hid[i].ok?L"reading":L"waiting",(int)hid[i].err,(int)hid[i].keys);
  RAWINPUTDEVICELIST l[128];UINT m=128;m=GetRawInputDeviceList(l,&m,sizeof*l);
  if(m!=(UINT)-1)for(UINT i=0;i<m;i++){RID_DEVICE_INFO d={.cbSize=sizeof d};UINT z=sizeof d;if(l[i].dwType==RIM_TYPEHID&&GetRawInputDeviceInfoW(l[i].hDevice,RIDI_DEVICEINFO,&d,&z)!=(UINT)-1&&d.hid.usUsagePage==1&&(d.hid.usUsage==4||d.hid.usUsage==5))
    P(L"Windows lists pad %04X:%04X\n",(unsigned)d.hid.dwVendorId,(unsigned)d.hid.dwProductId);}
  if(lastrep[0]){P(L"Last PlayStation data:");for(int i=0;i<12;i++)P(L" %02X",lastrep[i]);P(L"\n");}
  if(!any)P(L"Windows isn't reporting any controller.");
}
