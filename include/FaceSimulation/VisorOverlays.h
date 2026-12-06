#pragma once
#include <stdint.h>
#include <math.h>

namespace facefx {
struct OverlayInk {
  uint8_t r,g,b,alpha;
  OverlayInk(uint8_t red=0,uint8_t green=0,uint8_t blue=0,uint8_t a=0):
    r(red),g(green),b(blue),alpha(a) {}
};
// Normalized 32x16 coordinates respect left/right cropping on both drivers.
// Integer triangle pulses and short line segments avoid trig/per-pixel RNG.
inline OverlayInk visorOverlay(int mode,float x,float y,uint32_t clock) {
  float side=x<16?x:32-x;
  unsigned phase=(clock/12)%200;
  unsigned pulse=phase<100?phase:200-phase;
  if(mode==5) { // three diagonal blush marks below each eye
    if(y<8.2f||y>10.7f)return {};
    float slant=side+(y-9.4f)*0.45f;
    bool slash=fabsf(slant-4.3f)<0.38f||fabsf(slant-6.1f)<0.38f||
               fabsf(slant-7.9f)<0.38f;
    return slash?OverlayInk(255,65,130,110+pulse):OverlayInk();
  }
  if(mode==6) { // perimeter energy rails with traveling packets
    if(side<1.4f && y>2 && y<14) {
      int packet=((int)(y*2)+clock/75)%24;
      return OverlayInk(45,210,255,packet<5?210:45+pulse/2);
    }
    if((y<1.1f||y>14.9f)&&side>2&&side<13)
      return OverlayInk(80,110,255,55+pulse);
  }
  if(mode==7) { // two restrained electric arcs; no full-frame flashes
    if(y<2||y>13)return {};
    int step=(int)(y-2);
    unsigned tick=clock/160;
    unsigned hash=(uint32_t)(step*17+tick*13);
    float bolt=1.6f+(hash%4)*0.65f;
    if(fabsf(side-bolt)<0.5f)
      return OverlayInk(170,210,255,110+(tick%3)*45);
    if(step==5&&side>bolt&&side<bolt+2.5f&&fabsf(y-7.5f)<0.4f)
      return OverlayInk(85,110,255,120);
  }
  if(mode==8) { // fixed right-angle PCB traces and moving signal nodes
    bool track=(fabsf(y-1.5f)<0.3f&&side>3&&side<13)||
      (fabsf(side-3)<0.55f&&y>=1.5f&&y<=8)||
      (fabsf(y-8)<0.55f&&side>=1&&side<=3)||
      (fabsf(side-1)<0.55f&&y>=8&&y<=14)||
      (fabsf(y-14)<0.55f&&side>=1&&side<11);
    float node=3+(clock/80)%10;
    bool pad=(fabsf(side-node)<0.65f&&fabsf(y-1.5f)<0.65f)||
      (fabsf(side-(12-node))<0.65f&&fabsf(y-14)<0.65f);
    if(pad)return OverlayInk(155,255,205,230);
    if(track)return OverlayInk(30,185,120,95);
  }
  return {};
}
}
