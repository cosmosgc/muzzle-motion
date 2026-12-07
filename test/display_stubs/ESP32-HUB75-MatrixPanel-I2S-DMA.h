#pragma once
struct HUB75_I2S_CFG {
  HUB75_I2S_CFG(int,int,int){}
  void setPixelColorDepthBits(int){}
};
struct MatrixPanel_I2S_DMA {
  static int brightnessWrites,pixelWrites;
  MatrixPanel_I2S_DMA(HUB75_I2S_CFG){}
  void setCfg(HUB75_I2S_CFG){}
  bool begin(){return true;}
  void clearScreen(){}
  void setBrightness8(uint8_t){++brightnessWrites;}
  void drawPixelRGB888(int,int,uint8_t,uint8_t,uint8_t){++pixelWrites;}
};
int MatrixPanel_I2S_DMA::brightnessWrites=0;
int MatrixPanel_I2S_DMA::pixelWrites=0;
