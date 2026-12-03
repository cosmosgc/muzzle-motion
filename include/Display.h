#pragma once
#include <Arduino.h>
#include <FastLED.h>
class Display {
public:
  virtual void begin()=0;
  virtual void present(const CRGB* pixels,uint8_t brightness)=0;
  virtual void setMirrorX(bool enabled)=0;
  virtual uint16_t width() const=0;
  virtual uint16_t height() const=0;
  virtual const char* type() const=0;
  virtual ~Display()=default;
};
class WS2812Display final : public Display {
  CRGB leds[256];
  bool mirrorX = false;
public:
  uint16_t width() const override { return 16; }
  uint16_t height() const override { return 16; }
  const char* type() const override { return "ws2812b"; }
  void setMirrorX(bool enabled) override { mirrorX = enabled; }
  void begin() override { FastLED.addLeds<WS2812B, 16, GRB>(leds,256); FastLED.setMaxPowerInVoltsAndMilliamps(5,2000); FastLED.clear(true); }
 void present(const CRGB* pixels,uint8_t brightness) override {
   for(int y=0;y<16;y++) for(int x=0;x<16;x++) {
    int physicalX = mirrorX ? 15-x : x;
    leds[y*16+(y%2?15-physicalX:physicalX)]=pixels[y*16+x];
   }
  FastLED.setBrightness(brightness); FastLED.show();
 }
};
