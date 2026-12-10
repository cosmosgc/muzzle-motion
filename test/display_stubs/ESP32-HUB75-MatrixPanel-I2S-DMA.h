#pragma once
#include <assert.h>
struct HUB75_I2S_CFG {
  HUB75_I2S_CFG(int,int,int){}
  void setPixelColorDepthBits(int){}
};
struct MatrixPanel_I2S_DMA {
  static int brightnessWrites,pixelWrites,lineWrites;
  static CRGB output[4096];
  static int touches[4096];
  MatrixPanel_I2S_DMA(HUB75_I2S_CFG){}
  void setCfg(HUB75_I2S_CFG){}
  bool begin(){return true;}
  void clearScreen(){}
  void setBrightness8(uint8_t){++brightnessWrites;}
  void drawPixelRGB888(int x,int y,uint8_t r,uint8_t g,uint8_t b){
    assert(x>=0&&x<128&&y>=0&&y<32);
    ++pixelWrites;
    output[y*128+x]=CRGB(r,g,b);++touches[y*128+x];
  }
  void drawFastHLine(int x,int y,int w,uint8_t r,uint8_t g,uint8_t b){
    assert(w>1&&x>=0&&x+w<=128&&y>=0&&y<32);
    ++lineWrites;
    for(int i=0;i<w;++i){
      output[y*128+x+i]=CRGB(r,g,b);++touches[y*128+x+i];
    }
  }
};
int MatrixPanel_I2S_DMA::brightnessWrites=0;
int MatrixPanel_I2S_DMA::pixelWrites=0;
int MatrixPanel_I2S_DMA::lineWrites=0;
CRGB MatrixPanel_I2S_DMA::output[4096];
int MatrixPanel_I2S_DMA::touches[4096]={};
