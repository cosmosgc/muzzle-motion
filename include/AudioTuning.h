#pragma once
#include <stdint.h>

namespace audiofx {
// Keep the tuning stage independent from the FFT and phone-mic protocol.
inline uint8_t tuneBand(uint8_t input, uint8_t previous, int band,
                        int sensitivity, int bass, int smoothing) {
  int weight = band < 8 ? bass + (100 - bass) * band / 8 : 100;
  int scaled = input * sensitivity * weight / 10000;
  if (scaled > 100) scaled = 100;
  int decayed = previous * smoothing / 100;
  return (uint8_t)(scaled > decayed ? scaled : decayed);
}
}
