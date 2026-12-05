#pragma once
#include <stdint.h>

namespace facefx {
// Three-row sweep; only the illuminated rows need to be composited.
class Scanline {
  uint16_t carryMs = 0;
  int16_t head = 0;
 public:
  void reset() { carryMs = 0; head = 0; }
  void advance(uint32_t elapsedMs, int height) {
    if (height <= 0) return;
    carryMs += elapsedMs > 300 ? 300 : elapsedMs;
    while (carryMs >= 55) {
      carryMs -= 55;
      head = (head + 1) % height;
    }
  }
  uint8_t strength(int y, int height) const {
    if (height <= 0 || y < 0 || y >= height) return 0;
    int trail = (head - y + height) % height;
    return trail == 0 ? 190 : trail == 1 ? 100 : trail == 2 ? 40 : 0;
  }
};

// Fixed-size pixel particles; neither mode allocates a bitmap or a frame buffer.
class LightParticles {
 public:
  static const int Count = 12;
  enum Mode { Sparkles, Embers };
 private:
  struct Particle { int16_t x, y; uint8_t age; };
  Particle particles[Count] = {};
  uint32_t seed = 1;
  uint16_t carryMs = 0;
  uint8_t columns = 0, rows = 0;
  Mode mode = Sparkles;
  uint32_t random() {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return seed;
  }
  void spawn(Particle& p, bool staggered) {
    p.x = random() % columns;
    p.y = mode == Embers ? (staggered ? random() % rows : rows - 1) :
                           random() % rows;
    p.age = staggered && mode == Sparkles ? random() % 9 : 0;
  }
 public:
  void reset(int width, int height, uint32_t initialSeed, Mode nextMode) {
    columns = width > 128 ? 128 : width > 0 ? width : 0;
    rows = height > 32 ? 32 : height > 0 ? height : 0;
    seed = initialSeed ? initialSeed : 1;
    mode = nextMode;
    carryMs = 0;
    for (int i = 0; i < Count; ++i) {
      particles[i] = {};
      if (columns && rows) spawn(particles[i], true);
    }
  }
  void advance(uint32_t elapsedMs) {
    if (!columns || !rows) return;
    carryMs += elapsedMs > 300 ? 300 : elapsedMs;
    uint16_t step = mode == Sparkles ? 65 : 90;
    while (carryMs >= step) {
      carryMs -= step;
      for (int i = 0; i < Count; ++i) {
        Particle& p = particles[i];
        if (mode == Sparkles) {
          if (++p.age > 8) spawn(p, false);
        } else if (--p.y < 0) {
          spawn(p, false);
        } else {
          int drift = (int)(random() % 3) - 1;
          int x = p.x + drift;
          p.x = x < 0 ? 0 : x >= columns ? columns - 1 : x;
        }
      }
    }
  }
  int x(int i) const { return particles[i].x; }
  int y(int i) const { return particles[i].y; }
  uint8_t strength(int i) const {
    if (!columns || !rows || i < 0 || i >= Count) return 0;
    const Particle& p = particles[i];
    return mode == Sparkles ?
      (p.age <= 4 ? p.age * 55 : (8 - p.age) * 55) :
      (uint8_t)(70 + 150 * p.y / rows);
  }
};
}
