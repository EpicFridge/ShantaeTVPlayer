/* PlayStation pad report decoding. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SONY_H
#define SONY_H
#include "core.h"
static int is_dualsense(unsigned pid){return pid==0x0ce6||pid==0x0df2;}
/* returns game keys, or -1 if this isn't an input report we know */
static int sony_decode(const uint8_t*r,int n,unsigned pid){
  int st,bt;                                   /* offsets of sticks and of hat/face buttons */
  if(n<10)return -1;
  if(is_dualsense(pid)){
    if(r[0]==0x31&&n>=12){st=2;bt=9;}          /* Bluetooth, extended */
    else if(r[0]==0x01&&n==64){st=1;bt=8;}     /* USB */
    else if(r[0]==0x01){st=1;bt=5;}            /* Bluetooth, simple */
    else return -1;
  }else{
    if(r[0]==0x01){st=1;bt=5;}                 /* USB, or Bluetooth simple */
    else if(r[0]>=0x11&&r[0]<=0x19&&n>=12){st=3;bt=7;} /* Bluetooth extended: set by browsers, Steam, etc. */
    else return -1;
  }
  int hat=r[bt]&15,k=0;if(hat>8)return -1;
  static const uint8_t h[9]={K_UP,K_UP|K_RIGHT,K_RIGHT,K_RIGHT|K_DOWN,K_DOWN,K_DOWN|K_LEFT,K_LEFT,K_LEFT|K_UP,0};
  k|=h[hat];
  if(r[st]<64)k|=K_LEFT;if(r[st]>192)k|=K_RIGHT;if(r[st+1]<48)k|=K_UP;if(r[st+1]>208)k|=K_DOWN;
  if(r[bt]&0x10)k|=K_WHIP;if(r[bt]&0x20)k|=K_JUMP;if(r[bt]&0x40)k|=K_FIRE;if(r[bt]&0x80)k|=K_SMOKE;
  if(r[bt+1]&0x20)k|=K_START;
  return k;
}
#endif
