#pragma once
#include <stdint.h>

namespace facefx {
// Bounded procedural overlay: at most one small state value per physical
// column; never allocates a bitmap or touches the heap during rendering.
class MatrixRain {
  int16_t head[128] = {};
  uint32_t seed = 1, carryMs = 0;
  uint8_t columns = 0;
  uint32_t random() {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return seed;
  }
 public:
  void reset(int width, uint32_t initialSeed) {
    columns = width > 128 ? 128 : width > 0 ? width : 0;
    seed = initialSeed ? initialSeed : 1;
    carryMs = 0;
    for (int x = 0; x < columns; ++x)
      head[x] = -(int16_t)(random() % 25 + 1);
  }
  void advance(uint32_t elapsedMs, int height, uint16_t stepMs = 85) {
    if (!stepMs) return;
    carryMs += elapsedMs > 300 ? 300 : elapsedMs;
    while (carryMs >= stepMs) {
      carryMs -= stepMs;
      for (int x = 0; x < columns; ++x) {
        if (++head[x] > height + 7)
          head[x] = -(int16_t)(random() % (height + 12) + 1);
      }
    }
  }
  uint8_t strength(int x, int y) const {
    if (x < 0 || x >= columns) return 0;
    int trail = head[x] - y;
    if (trail < 0 || trail > 6) return 0;
    return trail == 0 ? 230 : (uint8_t)(140 - trail * 20);
  }
};
}
