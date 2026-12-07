#pragma once
#include <stdint.h>
#include <vector>
struct CRGB {
  uint8_t r,g,b;
  CRGB(uint8_t r=0,uint8_t g=0,uint8_t b=0):r(r),g(g),b(b){}
  static const CRGB Black,White;
};
const CRGB CRGB::Black(0,0,0);
const CRGB CRGB::White(255,255,255);
inline void fill_solid(CRGB* p,int n,CRGB c){for(int i=0;i<n;++i)p[i]=c;}
struct CLEDController {
  CRGB* data=nullptr;
  int count=0;
  CLEDController& setLeds(CRGB* p,int n){data=p;count=n;return *this;}
};
enum { WS2812B,GRB };
struct FastLEDStub {
  CLEDController controller;
  std::vector<CRGB> sent;
  template<int,int,int> CLEDController& addLeds(CRGB* p,int n){
    return controller.setLeds(p,n);
  }
  void setMaxPowerInVoltsAndMilliamps(int,int){}
  void setBrightness(uint8_t){}
  void show(){sent.assign(controller.data,controller.data+controller.count);}
  void clear(bool send){
    fill_solid(controller.data,controller.count,CRGB::Black);
    if(send)show();
  }
};
static FastLEDStub FastLED;
