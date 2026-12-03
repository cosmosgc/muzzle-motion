#pragma once
#include <math.h>
#include <stdint.h>

// 256-point real-input FFT; usable by both the ESP32 firmware and host tests.
// Call with roughly uniform PCM samples. Each band covers an independent
// logarithmic frequency range, unlike the former volume-driven wave animation.
namespace audiofx {
constexpr int Samples = 256, Bands = 16;
inline void spectrum(const int16_t* pcm, float sampleRate, uint8_t* bands) {
  float re[Samples], im[Samples] = {};
  for (int i = 0; i < Samples; ++i) {
    float window = 0.5f - 0.5f * cosf(6.283185307f * i / (Samples - 1));
    re[i] = pcm[i] * window;
  }
  for (int i = 1, j = 0; i < Samples; ++i) {
    int bit = Samples >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float a = re[i]; re[i] = re[j]; re[j] = a;
    }
  }
  for (int len = 2; len <= Samples; len <<= 1) {
    float angle = -6.283185307f / len;
    for (int start = 0; start < Samples; start += len)
      for (int j = 0; j < len / 2; ++j) {
        float wr = cosf(angle * j), wi = sinf(angle * j);
        int a = start + j, b = a + len / 2;
        float tr = wr * re[b] - wi * im[b], ti = wr * im[b] + wi * re[b];
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
      }
  }
  float upper = fminf(5000, sampleRate * 0.46f);
  for (int band = 0; band < Bands; ++band) {
    float lo = 60 * powf(upper / 60, band / float(Bands));
    float hi = 60 * powf(upper / 60, (band + 1) / float(Bands));
    float peak = 0;
    for (int k = 1; k < Samples / 2; ++k) {
      float freq = k * sampleRate / Samples;
      if (freq < lo || freq >= hi) continue;
      float magnitude = 2 * sqrtf(re[k] * re[k] + im[k] * im[k]) / Samples;
      peak = fmaxf(peak, magnitude);
    }
    if (peak == 0) {
      // Very low logarithmic bands can be narrower than one FFT bin.
      int nearest = (int)(sqrtf(lo * hi) * Samples / sampleRate + 0.5f);
      nearest = nearest < 1 ? 1 : nearest >= Samples / 2 ? Samples / 2 - 1 : nearest;
      peak = 1.4f * sqrtf(re[nearest] * re[nearest] + im[nearest] * im[nearest]) / Samples;
    }
    float level = fmaxf(0, (20 * log10f(peak + 1) - 40) / 40);
    bands[band] = (uint8_t)(fminf(1, level) * 100 + 0.5f);
  }
}
}
