#pragma once
#include <Arduino.h>
#include <FastLED.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// EXPERIMENTAL: standard 64x32 1/16-scan, two horizontal ribbon-chained panels.
// Library defaults are a development pin map, NOT a universal HUB75 wiring plan.
// Do not attach unknown hardware until the panel, scan mapping, board and power
// supply have been checked against the library's supported configurations.
class Hub75Display {
  HUB75_I2S_CFG config;
  MatrixPanel_I2S_DMA matrix;
  bool available = false;
  bool mirrorX = false;
  uint8_t panels = 1;
  int lastBrightness = -1;
public:
  Hub75Display() : config(64, 32, 2), matrix(config) {
    config.setPixelColorDepthBits(4);
    matrix.setCfg(config);
  }
  uint16_t width() const { return 64 * panels; }
  uint16_t height() const { return 32; }
  const char* type() const { return "hub75-experimental"; }
  void setMirrorX(bool enabled) { mirrorX = enabled; }
  void setPanels(uint8_t count) { panels = count == 2 ? 2 : 1; }
  void begin() {
    available = matrix.begin();
    if (!available) Serial.println("HUB75 DMA init failed: display output disabled");
    else matrix.clearScreen();
  }
  void present(const CRGB* pixels, uint8_t brightness) {
    if (!available) return;
    // Updating brightness rewrites OE bits across the DMA buffers.
    if(lastBrightness!=brightness) {
      matrix.setBrightness8(brightness);
      lastBrightness=brightness;
    }
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 128; ++x) {
      // The DMA chain is fixed at two panels so runtime panel-count changes
      // do not require reinitializing I2S. For one physical panel repeat its
      // data in both shift-register slots; a single attached module sees
      // whichever slot reaches it last.
      int physicalX = panels == 1 ? x % 64 : x;
      int logicalX = mirrorX ? width() - 1 - physicalX : physicalX;
      CRGB c = pixels[y * width() + logicalX];
      matrix.drawPixelRGB888(x, y, c.r, c.g, c.b);
    }
  }
};
