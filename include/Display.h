#pragma once
#include <Arduino.h>
#include <FastLED.h>

// Two 16x16 WS2812B panels chained DIN -> DOUT, laid out left to right.
// Both panels start top-left and snake horizontally. No second GPIO is needed.
class WS2812Display {
  CRGB leds[512] = {};
  bool mirrorX = false;
  uint8_t panels = 1;
  CLEDController* controller = nullptr;
  bool clearTail = false;
public:
  uint16_t width() const { return 16 * panels; }
  uint16_t height() const { return 16; }
  const char* type() const { return "ws2812b"; }
  void setMirrorX(bool enabled) { mirrorX = enabled; }
  void setPanels(uint8_t count) {
    uint8_t next=count==2?2:1;
    // Flush black to the formerly active second panel once before shortening
    // the stream; otherwise its LEDs would keep their last latched colors.
    if(controller&&panels==2&&next==1)clearTail=true;
    panels=next;
    if(controller)controller->setLeds(leds,clearTail?512:256*panels);
  }
  void begin() {
    controller=&FastLED.addLeds<WS2812B, 16, GRB>(leds, 512);
    FastLED.setMaxPowerInVoltsAndMilliamps(5, 2000);
    FastLED.clear(true);
    controller->setLeds(leds,256*panels);
  }
  void present(const CRGB* pixels, uint8_t brightness) {
    if(clearTail)fill_solid(leds+256,256,CRGB::Black);
    for (int y = 0; y < 16; ++y) for (int x = 0; x < width(); ++x) {
      int logicalX = mirrorX ? width() - 1 - x : x;
      int panel = logicalX / 16, localX = logicalX % 16;
      leds[panel * 256 + y * 16 + (y % 2 ? 15 - localX : localX)] =
          pixels[y * width() + x];
    }
    FastLED.setBrightness(brightness);
    FastLED.show();
    if(clearTail) {
      clearTail=false;
      controller->setLeds(leds,256*panels);
    }
  }
};
