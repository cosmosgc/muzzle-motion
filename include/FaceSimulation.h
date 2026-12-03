#pragma once
#include <stdint.h>
#include <math.h>

// Procedural geometry in a 16x16 design space. No frame sequences or render-time allocation.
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
enum Mood { Happy, Neutral, Angry, Sad, Sleepy, Surprised, Wink, Heart };
enum Parameter { Openness, Smile, Tilt, MouthOpen, RightWink, Hearts, Cheeks, ParameterCount };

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
      float cx = eye ? 11.8f : 4.2f;
      float dx = x - cx - gazeX * 0.22f, dy = yy - 5.3f - gazeY * 0.15f;
      float open = pose[Openness] * (1 - shut) * (eye ? 1 - pose[RightWink] : 1);
      float ry = 0.28f + 2.35f * open;
      float tiltedY = dy - pose[Tilt] * (eye ? -dx : dx) * 0.42f;
      bool inside = dx*dx / 7.1f + tiltedY*tiltedY / (ry*ry) <= 1;
      // A raised lower lid forms a smile; the pupil remains inside the eye silhouette.
      float lowerLid = 0.8f + dx*dx * 0.16f;
      if (open > 0.3f && pose[Smile] > 0)
        inside = inside && dy < mix(3.3f, lowerLid, pose[Smile] * 0.7f);
      if (inside) {
        result = ink;
        float px = dx - gazeX * 1.15f, py = dy - gazeY * 0.85f;
        if (open > 0.22f && px*px / 0.72f + py*py / 1.45f < 1)
          result = mix(Color(), trim, 0.055f);
        if (open > 0.45f && (px+0.42f)*(px+0.42f)+(py+0.65f)*(py+0.65f) < 0.16f)
          result = mix(ink, Color(255,255,255), 0.8f);
      }
    }
    // Morph a parabola smile/frown into a surprised round mouth.
    float mx = x - 8, my = yy - 11.7f;
    float curve = pose[Smile] * (1 - mx*mx / 13);
    float smileDistance = fabsf(my - curve);
    float ringDistance = fabsf(sqrtf(mx*mx / 3.3f + my*my / 3.3f) - 1) * 1.8f;
    float mouthDistance = mix(smileDistance, ringDistance, pose[MouthOpen]);
    if (fabsf(mx) < mix(3.7f, 2.4f, pose[MouthOpen]) && mouthDistance < 0.48f)
      result = trim;
    float cheek = pose[Cheeks];
    if ((x < 3 || x > 13) && fabsf(yy - 9.2f) < 0.38f)
      result = mix(result, trim, cheek * 0.55f);
    // Continuous heart silhouette, blended into/out of the face for boops and heart mood.
    float hx = (x - 8) / 4.3f, hy = -(yy - 7.8f) / 4.3f;
    float a = hx*hx + hy*hy - 1;
    bool heart = a*a*a - hx*hx*hy*hy*hy <= 0;
    return mix(result, heart ? ink : Color(), pose[Hearts]);
  }
public:
  void seed(uint32_t value) { rng = value ? value : 1; }
  void blinkNow() { blinkAge = 0; blinkWait = 2.8f + randomUnit() * 4; }
  void update(float seconds, Mood mood, float speed, bool autoBlink, bool autoLook,
              float manualX, float manualY, int transitionMs) {
    const float targets[][ParameterCount] = {
      {0.82f, 1, 0, 0, 0, 0, 0.6f}, // happy
      {1, 0.1f, 0, 0, 0, 0, 0},     // neutral
      {0.65f, -0.7f, 1, 0, 0, 0, 0}, // angry
      {0.75f, -1, -0.7f, 0, 0, 0, 0.2f}, // sad
      {0.15f, 0, 0, 0, 0, 0, 0},   // sleepy
      {1.2f, 0, 0, 1, 0, 0, 0},    // surprised
      {0.9f, 0.8f, 0, 0, 1, 0, 0.7f}, // wink
      {0.85f, 1, 0, 0, 0, 1, 0.7f} // heart
    };
    float dt = clamp(seconds, 0, 0.1f), simDt = dt * speed;
    float alpha = transitionMs == 0 ? 1 : 1 - expf(-dt * 3000 / transitionMs);
    for (int i = 0; i < ParameterCount; ++i) pose[i] = mix(pose[i], targets[mood][i], alpha);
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
  Color pixel(int x, int y, int width, int height, Color primary, Color accent,
              bool multicolor, bool antialias) const {
    Color sum;
    int samples = antialias ? 3 : 1;
    for (int sy = 0; sy < samples; ++sy) for (int sx = 0; sx < samples; ++sx) {
      Color c = sample((x + (sx + 0.5f) / samples) * 16 / width,
                       (y + (sy + 0.5f) / samples) * 16 / height, primary, accent, multicolor);
      sum.r += c.r; sum.g += c.g; sum.b += c.b;
    }
    float count = samples * samples;
    return Color(sum.r / count, sum.g / count, sum.b / count);
  }
};
}
