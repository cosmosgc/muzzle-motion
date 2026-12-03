#pragma once
#include "../FaceSimulation.h"

namespace facefx {
inline Color rainbow(float phase) {
  float h = phase - floorf(phase);
  float r = clamp(fabsf(h * 6 - 3) - 1);
  float g = clamp(2 - fabsf(h * 6 - 2));
  float b = clamp(2 - fabsf(h * 6 - 4));
  return Color(r * 255, g * 255, b * 255);
}
inline uint32_t hash(uint32_t n) {
  n ^= n >> 16; n *= 0x7feb352dU; n ^= n >> 15; n *= 0x846ca68bU;
  return n ^ (n >> 16);
}
inline Color effect(Color c, int x, int y, uint32_t now, int mode) {
  float strength = fmaxf(c.r, fmaxf(c.g, c.b)) / 255.0f;
  if (mode == 1 && strength > 0.005f)
    return mix(Color(), rainbow(x / 32.0f + y / 32.0f + now / 2500.0f), strength);
  if (mode == 2) {
    uint32_t tick = now / 110, noise = hash(tick * 131 + y * 17 + x);
    if (noise % 157 == 0) return Color(255 * strength, 255 * strength, 255 * strength);
    if (hash(tick * 43 + y) % 19 == 0) return mix(c, Color(c.b, c.r, c.g), 0.75f);
  }
  if (mode == 3 && strength > 0.005f)
    return mix(c, Color(), 0.25f + 0.25f * sinf(now / 290.0f + x * 0.38f));
  return c;
}
inline Color antialias(Color c, int mode, float threshold) {
  if (mode == 0) return c; // already sampled at pixel center
  float coverage = fmaxf(c.r, fmaxf(c.g, c.b)) / 255;
  if (coverage <= threshold) return Color();
  if (mode == 2 && coverage > 0) return mix(Color(), c, 1 / coverage); // hard edges
  return c;
}
inline float audioEnvelope(float sample, float& baseline, float& level) {
  baseline += (sample - baseline) * 0.004f;
  float magnitude = fabsf(sample - baseline);
  level = fmaxf(magnitude, level * 0.88f);
  return clamp(level / 500.0f);
}
}
