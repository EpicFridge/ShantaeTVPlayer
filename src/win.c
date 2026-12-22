/* Shantae TV player - Windows front end. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "pad.h"
#define TITLE L"Shantae TV"
static uint32_t px[SW*SH];static HWND win;static int paused,muted,fullscreen,focus=1;static WINDOWPLACEMENT place={sizeof place};
static BITMAPINFO bi;static uint8_t down[256];

/* ---- picture ---- */
static void paint(HDC dc){
  RECT c;GetClientRect(win,&c);int w=c.right,h=c.bottom,dw=w,dh=w*3/4;if(dh>h){dh=h;dw=h*4/3;}
  if(dw<1||dh<1)return;
  if(dw>=SW&&dw%SW&&dw%SW<24&&!fullscreen){dw-=dw%SW;dh=dw*3/4;}
  int x=(w-dw)/2,y=(h-dh)/2;HBRUSH b=GetStockObject(BLACK_BRUSH);
  RECT q[4]={{0,0,w,y},{0,y+dh,w,h},{0,y,x,y+dh},{x+dw,y,w,y+dh}};for(int i=0;i<4;i++)if(q[i].right>q[i].left&&q[i].bottom>q[i].top)FillRect(dc,&q[i],b);
  SetStretchBltMode(dc,COLORONCOLOR);StretchDIBits(dc,x,y,dw,dh,0,0,SW,SH,px,&bi,DIB_RGB_COLORS,SRCCOPY);
}
static void toggle_full(void){
  fullscreen=!fullscreen;LONG s=GetWindowLongW(win,GWL_STYLE);
  if(fullscreen){MONITORINFO m={sizeof m};GetWindowPlacement(win,&place);GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&m);
    SetWindowLongW(win,GWL_STYLE,s&~WS_OVERLAPPEDWINDOW);
    SetWindowPos(win,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
  }else{SetWindowLongW(win,GWL_STYLE,s|WS_OVERLAPPEDWINDOW);SetWindowPlacement(win,&place);
    SetWindowPos(win,0,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED|SWP_NOOWNERZORDER);}
}
static void retitle(void){SetWindowTextW(win,paused?TITLE L" (paused)":muted?TITLE L" (muted)":TITLE);}

/* ---- sound ---- */
#define NB 16
#define MAXS 1000
static HWAVEOUT wo;static WAVEHDR hd[NB];static int16_t sb[NB][MAXS*2];static int nextb;
static void snd_open(void){WAVEFORMATEX f={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
  if(waveOutOpen(&wo,WAVE_MAPPER,&f,0,0,CALLBACK_NULL)){wo=0;return;}
  for(int i=0;i<NB;i++){hd[i].lpData=(char*)sb[i];hd[i].dwBufferLength=sizeof sb[i];waveOutPrepareHeader(wo,&hd[i],sizeof hd[i]);hd[i].dwFlags|=WHDR_DONE;}}
static int queued(void){int n=0;for(int i=0;i<NB;i++)if(!(hd[i].dwFlags&WHDR_DONE))n++;return n;}
static void submit(int n){WAVEHDR*h=&hd[nextb];h->dwBufferLength=n*4;h->dwFlags&=~WHDR_DONE;
  if(waveOutWrite(wo,h,sizeof*h)){h->dwFlags|=WHDR_DONE;return;}nextb=(nextb+1)%NB;}
static void snd_push(const int16_t*in,int n){
  static double pos;static int16_t last[2];static double fL,fR;
  if(!wo||n<=0)return;
  int q=queued();if(q==0)for(int i=0;i<3;i++){memset(sb[nextb],0,800*4);submit(800);}
  if(q>9||!(hd[nextb].dwFlags&WHDR_DONE))return;
  double st=ARATE/48000.0*(1+(q-4)*0.0008);int o=0;int16_t*d=sb[nextb];
  static int16_t flt[1400*2];                               /* gentle low-pass before 70k -> 48k */
  for(int i=0;i<n;i++){fL+=(in[2*i]-fL)*0.75;fR+=(in[2*i+1]-fR)*0.75;flt[2*i]=(int16_t)fL;flt[2*i+1]=(int16_t)fR;}
  while(pos<n&&o<MAXS){int i=(int)pos;double k=pos-i;int a0=i?flt[2*i-2]:last[0],a1=i?flt[2*i-1]:last[1];
    d[2*o]=muted?0:(int16_t)(a0+(flt[2*i]-a0)*k);d[2*o+1]=muted?0:(int16_t)(a1+(flt[2*i+1]-a1)*k);o++;pos+=st;}
  pos=pos>n?pos-n:0;last[0]=flt[2*n-2];last[1]=flt[2*n-1];submit(o);
}

/* ---- controls ---- */
static unsigned input(void){
  if(!focus)return 0;unsigned k=pad_keys();
  if(down[VK_LEFT])k|=K_LEFT;if(down[VK_RIGHT])k|=K_RIGHT;if(down[VK_UP])k|=K_UP;if(down[VK_DOWN])k|=K_DOWN;
  if(down['Z'])k|=K_JUMP;if(down['X'])k|=K_WHIP;if(down['C'])k|=K_FIRE;if(down['V'])k|=K_SMOKE;if(down[VK_RETURN])k|=K_START;
  if((k&3)==3)k&=~3u;if((k&12)==12)k&=~12u;return k;
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
  switch(m){
  case WM_DESTROY:PostQuitMessage(0);return 0;
  case WM_ERASEBKGND:return 1;
  case WM_PAINT:{PAINTSTRUCT p;HDC d=BeginPaint(h,&p);paint(d);EndPaint(h,&p);return 0;}
  case WM_SETFOCUS:focus=1;return 0;
  case WM_KILLFOCUS:focus=0;memset(down,0,sizeof down);return 0;
  case WM_SETCURSOR:if(fullscreen&&LOWORD(l)==HTCLIENT){SetCursor(NULL);return TRUE;}break;
  case WM_SYSKEYDOWN:if(w==VK_RETURN){if(!(l&1<<30))toggle_full();return 0;}break;
  case WM_INPUT:pad_raw(l);break;                          /* DefWindowProc must still run */
  case WM_INPUT_DEVICE_CHANGE:pad_change(w,l);return 0;
  case WM_SYSCHAR:if(w==VK_RETURN)return 0;break;
  case WM_KEYDOWN:if(w<256)down[w]=1;if(l&1<<30)return 0;
    if(w==VK_F11)toggle_full();else if(w=='P'){paused=!paused;retitle();}else if(w=='M'){muted=!muted;retitle();}
    else if(w==VK_F2)core_reset();else if(w==VK_F1){wchar_t t[3000];pad_info(t,3000);MessageBoxW(h,t,TITLE L" - controllers",MB_ICONINFORMATION);}else if(w==VK_ESCAPE){if(fullscreen)toggle_full();else DestroyWindow(h);}
    return 0;
  case WM_KEYUP:if(w<256)down[w]=0;return 0;}
  return DefWindowProcW(h,m,w,l);
}
static int fail(const wchar_t*t){MessageBoxW(win,t,TITLE,MB_ICONWARNING);return 1;}

int WINAPI wWinMain(HINSTANCE hi,HINSTANCE a,PWSTR cmd,int show){(void)a;
  wchar_t path[2048];DWORD n=GetModuleFileNameW(0,path,2000);while(n&&path[n-1]!=L'\\')n--;wcscpy(path+n,L"Shantae.bin");
  FILE*f=_wfopen(path,L"rb");if(!f)return fail(L"Put your original Shantae.bin in the same folder as this program, then open it again.");
  static uint8_t buf[1600000];size_t len=fread(buf,1,sizeof buf,f);fclose(f);
  const char*e=core_load(buf,len);if(e){wchar_t t[512];MultiByteToWideChar(CP_UTF8,0,e,-1,t,512);return fail(t);}
  core_reset();
  static int16_t au[1400*2];
  int test=wcsstr(cmd,L"--selftest")!=NULL;                 /* runs 20 seconds, writes selftest.bmp */
  HMODULE u=GetModuleHandleW(L"user32");BOOL(WINAPI*aware)(void)=(void*)GetProcAddress(u,"SetProcessDPIAware");if(aware)aware();
  bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),SW,-SH,1,32,BI_RGB,0,0,0,0,0};
  WNDCLASSW wc={0};wc.lpfnWndProc=proc;wc.hInstance=hi;wc.hCursor=LoadCursor(0,IDC_ARROW);wc.hIcon=LoadIconW(hi,MAKEINTRESOURCEW(1));wc.lpszClassName=L"ShantaeTV";RegisterClassW(&wc);
  RECT wa;SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0);int s=(wa.bottom-wa.top-60)/SH;if(s>4)s=4;if(s<1)s=1;
  RECT r={0,0,SW*s,SH*s};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);int W=r.right-r.left,H=r.bottom-r.top;
  win=CreateWindowW(L"ShantaeTV",TITLE,WS_OVERLAPPEDWINDOW,wa.left+(wa.right-wa.left-W)/2,wa.top+(wa.bottom-wa.top-H)/2,W,H,0,0,hi,0);
  if(!win)return fail(L"Couldn't open a window.");
  ShowWindow(win,show);snd_open();pad_open(win);timeBeginPeriod(1);
  LARGE_INTEGER hz,now;QueryPerformanceFrequency(&hz);QueryPerformanceCounter(&now);double t=(double)now.QuadPart/hz.QuadPart;int frames=0;
  for(;;){
    MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE)){if(m.message==WM_QUIT)goto out;TranslateMessage(&m);DispatchMessageW(&m);}
    if(!paused){int q=core_frame(px,au,test?(frames>330&&frames<340?K_START:frames>600?K_RIGHT:0):input());snd_push(au,q);
      if(core_error){wchar_t x[200];swprintf(x,200,L"%hs\n\nAddress: %05X",core_error,core_error_pc);fail(x);break;}}
    HDC d=GetDC(win);paint(d);ReleaseDC(win,d);
    if(test&&++frames==1200){memcpy(path+n,L"selftest.bmp",26);f=_wfopen(path,L"wb");BITMAPFILEHEADER bh={0x4d42,54+sizeof px,0,0,54};fwrite(&bh,14,1,f);fwrite(&bi.bmiHeader,40,1,f);fwrite(px,1,sizeof px,f);fclose(f);break;}
    t+=1/60.0;
    for(;;){QueryPerformanceCounter(&now);double c=(double)now.QuadPart/hz.QuadPart,w=t-c;if(w<-0.1){t=c;break;}if(w<=0)break;Sleep(w>0.002?(DWORD)((w-0.001)*1000):0);}
  }
out:
  if(wo){waveOutReset(wo);waveOutClose(wo);}timeEndPeriod(1);return 0;
}
