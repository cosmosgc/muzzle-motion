#pragma once
#include <stdint.h>
#include <math.h>
#include "FaceSimulation/MoodPresets.h"

// Procedural visor geometry in a 32x16 design space. No frame sequences or render-time allocation.
// The clock and seed are supplied by the caller, which also makes simulation reproducible in tests.
namespace facefx {
struct Color {
  float r, g, b;
  Color(float red = 0, float green = 0, float blue = 0) : r(red), g(green), b(blue) {}
};
inline float clamp(float x, float lo = 0, float hi = 1) { return fmaxf(lo, fminf(hi, x)); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline Color mix(Color a, Color b, float t) {
  return Color(mix(a.r,b.r,t), mix(a.g,b.g,t), mix(a.b,b.b,t));
}
class Simulation {
  float pose[ParameterCount] = {0.82f, 1, 0, 0, 0, 0, 0.5f};
  float gazeX = 0, gazeY = 0, velocityX = 0, velocityY = 0;
  float targetX = 0, targetY = 0, attentionTime = 0;
  float blinkWait = 3, blinkAge = 1, head = 0, headTarget = 0;
  uint32_t rng = 1;

  float randomUnit() {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return float(rng & 0xffff) / 65535.0f;
  }
  static void spring(float& value, float& velocity, float target, float dt) {
    // Exact critically damped spring step: stable even after a delayed HTTP request.
    const float omega = 12;
    float delta = value - target, c = velocity + omega * delta;
    float decay = expf(-omega * dt);
    value = target + (delta + c * dt) * decay;
    velocity = (velocity - omega * c * dt) * decay;
  }
  float closure() const {
    if (blinkAge < 0.075f) return clamp(blinkAge / 0.075f);
    return clamp(1 - (blinkAge - 0.075f) / 0.16f);
  }
  Color sample(float x, float y, Color primary, Color accent, bool multicolor) const {
    const Color ink = multicolor ? mix(primary, accent, clamp(y / 16)) : primary;
    const Color trim = multicolor ? accent : primary;
    Color result;
    float yy = y - head;
    float shut = closure();
    for (int eye = 0; eye < 2; ++eye) {
      float cx = eye ? 24.2f : 7.8f;
      float dx = x - cx - gazeX * 0.5f, dy = yy - 5.3f - gazeY * 0.25f;
      float open = pose[Openness] * (1 - shut) * (eye ? 1 - pose[RightWink] : 1);
      float ry = 0.22f + 2.15f * open;
      float outer = eye ? dx : -dx; // pointy outer visor corners, thick inner brow
      float top = -ry + fmaxf(0, outer) * 0.18f - pose[Tilt] * (eye ? -dx : dx) * 0.23f;
      float bottom = ry - fmaxf(0, outer) * 0.35f;
      bool inside = fabsf(dx) < 4.7f && dy > top && dy < bottom &&
                    fabsf(dx) / 4.7f + fmaxf(0, -dy) / (ry * 2.5f) < 1.32f;
      // Smile lifts the inner lower eyelid without replacing the visor silhouette.
      float lowerLid = 0.8f + dx * dx * 0.12f;
      if (open > 0.3f && pose[Smile] > 0)
        inside = inside && dy < mix(3.4f, lowerLid, pose[Smile] * 0.65f);
      if (inside) {
        result = ink;
        float px = dx - gazeX * 1.45f, py = dy - gazeY * 0.75f;
        if (open > 0.22f && px*px / 0.85f + py*py / 1.5f < 1)
          result = mix(Color(), trim, 0.04f);
        if (open > 0.45f && (px+0.4f)*(px+0.4f)+(py+0.6f)*(py+0.6f) < 0.16f)
          result = mix(ink, Color(255,255,255), 0.65f);
      }
    }
    // Central muzzle bridge and grinning jaw: thin pixel-like teeth on a curved lip.
    // A tiny bridge chevron follows the center detail in the supplied visor reference.
    if (fabsf(x - 16) < 0.65f && fabsf(yy - 2.2f) < 0.5f)
      result = trim;
    float mx = x - 16, my = yy - 13.4f;
    float curve = pose[Smile] * (1 - mx*mx / 27);
    float smileDistance = fabsf(my - curve);
    float ringDistance = fabsf(sqrtf(mx*mx / 5.0f + my*my / 2.8f) - 1) * 1.8f;
    float mouthDistance = mix(smileDistance, ringDistance, pose[MouthOpen]);
    if (fabsf(mx) < mix(5.4f, 2.8f, pose[MouthOpen]) && mouthDistance < 0.48f)
      result = trim;
    float cheek = pose[Cheeks];
    if ((x < 3.5f || x > 28.5f) && fabsf(yy - 10.3f) < 0.5f)
      result = mix(result, trim, cheek * 0.55f);
    // Continuous heart silhouette, blended into/out of the face for boops and heart mood.
    float hx = (x - 16) / 6.0f, hy = -(yy - 7.8f) / 5.0f;
    float a = hx*hx + hy*hy - 1;
    bool heart = a*a*a - hx*hx*hy*hy*hy <= 0;
    return mix(result, heart ? ink : Color(), pose[Hearts]);
  }
public:
  void seed(uint32_t value) { rng = value ? value : 1; }
  void blinkNow() { blinkAge = 0; blinkWait = 2.8f + randomUnit() * 4; }
  void update(float seconds, Mood mood, float speed, bool autoBlink, bool autoLook,
              float manualX, float manualY, int transitionMs) {
    const float* targetPose = mooddata::poseFor(mood);
    float dt = clamp(seconds, 0, 0.1f), simDt = dt * speed;
    float alpha = transitionMs == 0 ? 1 : 1 - expf(-dt * 3000 / transitionMs);
    for (int i = 0; i < ParameterCount; ++i) pose[i] = mix(pose[i], targetPose[i], alpha);
    attentionTime = fmaxf(-1, attentionTime - simDt);
    if (autoLook && attentionTime <= 0) {
      attentionTime = 0.7f + randomUnit() * 3.2f;
      // Most fixations are small; occasional longer looks break the mechanical rhythm.
      targetX = (randomUnit() * 2 - 1) * (randomUnit() < 0.25f ? 1 : 0.55f);
      targetY = (randomUnit() * 2 - 1) * 0.65f;
      headTarget = (randomUnit() * 2 - 1) * 0.32f;
    }
    spring(gazeX, velocityX, autoLook ? targetX : manualX, simDt);
    spring(gazeY, velocityY, autoLook ? targetY : manualY, simDt);
    head = mix(head, autoLook ? headTarget : 0, 1 - expf(-simDt * 2));
    blinkAge = fminf(1, blinkAge + simDt);
    blinkWait = fmaxf(-1, blinkWait - simDt);
    if (autoBlink && blinkWait <= 0) blinkNow();
  }
  // layout: compressed full visor, crop left half, crop right half, or full 32x16 chain.
  Color pixel(int x, int y, int width, int height, Color primary, Color accent,
              bool multicolor, bool antialias, int layout = 0) const {
    Color sum;
    int samples = antialias ? 3 : 1;
    for (int sy = 0; sy < samples; ++sy) for (int sx = 0; sx < samples; ++sx) {
      float visorX = (x + (sx + 0.5f) / samples) * (layout == 1 || layout == 2 ? 16.0f : 32.0f) / width +
                     (layout == 2 ? 16.0f : 0.0f);
      Color c = sample(visorX,
                        (y + (sy + 0.5f) / samples) * 16 / height, primary, accent, multicolor);
      sum.r += c.r; sum.g += c.g; sum.b += c.b;
    }
    float count = samples * samples;
    return Color(sum.r / count, sum.g / count, sum.b / count);
  }
};
}
