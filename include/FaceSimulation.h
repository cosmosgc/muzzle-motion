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
  friend class PreparedColumn;
  float pose[ParameterCount] = {0.82f, 1, 0, 0, 0, 0, 0.5f, 0.72f};
  float wingStyle = 0.5f, jagStyle = 0.65f;
  float gazeX = 0, gazeY = 0, velocityX = 0, velocityY = 0;
  float targetX = 0, targetY = 0, attentionTime = 0;
  float blinkWait = 3, blinkAge = 1, head = 0, headTarget = 0;
  uint32_t rng = 1;
  int mouthStyle = 0;
  float mouthWidth = 1, mouthThickness = 1;
  bool forceHearts = false;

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
  Color sampleEyes(float x, float y, Color primary, Color accent, bool multicolor) const {
    Color result;
    float yy = y - head;
    float shut = closure();
    // Blend a soft filled capsule into the sharper visor wedge as the mood
    // changes. Neither shape has a pupil; gaze moves the whole silhouette.
    for (int eye = 0; eye < 2; ++eye) {
      float cx = eye ? 24.2f : 7.8f;
      float dx = x - cx - gazeX * 0.65f;
      if(fabsf(dx)>5.5f)continue; // conservative eye bounds: skip expensive off-eye geometry
      float outward = eye ? dx : -dx;
      float open = pose[Openness] * (1 - shut) * (eye ? 1 - pose[RightWink] : 1);
      float top = 3.5f + fmaxf(0, -outward) * 0.24f -
                  fmaxf(0, outward) * (0.05f + 0.16f * wingStyle + 0.06f * pose[Smile]) +
                  pose[Tilt] * (-outward) * 0.18f +
                  gazeX * dx * 0.16f + gazeY * 0.35f;
      float taper = clamp((5.8f - outward) / 9.5f, 0.17f, 1);
      float thickness = 0.22f + 2.6f * open * taper;
      float wedge = fminf(1 - fabsf(dx) / 5.45f,
                          fminf((yy - top) / 1.5f, (top + thickness - yy) / 1.5f));
      float ovalWidth = 3.25f - 0.7f * clamp(open - 0.85f);
      float ovalHeight = 0.10f + 2.0f * open;
      float ovalY = yy - (5.2f - 0.20f * pose[Smile] +
                          pose[Tilt] * (-outward) * 0.13f + gazeY * 0.35f);
      float oval = 1 - dx*dx / (ovalWidth*ovalWidth) -
                   ovalY*ovalY / (ovalHeight*ovalHeight);
      Color eyeInk = multicolor ? mix(accent, primary, clamp((outward + 4.8f) / 10.0f)) : primary;
      bool ordinary = mix(wedge, oval, clamp(pose[EyeRoundness])) > 0;
      float hx=dx/2.65f, hy=-(yy-5.35f-gazeY*0.35f)/2.5f;
      float a=hx*hx+hy*hy-1;
      bool heart = a*a*a-hx*hx*hy*hy*hy<=0;
      float hearts=forceHearts?1:pose[Hearts];
      Color eyeColor=mix(ordinary?eyeInk:Color(),heart?eyeInk:Color(),hearts);
      result.r+=eyeColor.r;result.g+=eyeColor.g;result.b+=eyeColor.b;
    }
    return result;
  }
  Color sampleMouth(Color result, float x, float y, Color primary, Color accent,
                    bool multicolor) const {
    float yy = y - head;
    if(mouthStyle!=3) {
      // Connected, symmetric angular visor smile, rather than isolated teeth.
      float mx=(x-16)/mouthWidth, ax=fabsf(mx);
      if(ax>=11.2f)return result;
      float corner=clamp((ax-7.0f)/4.2f);
      float tooth=1-fabsf(fmodf(ax,4.0f)-2.0f); // continuous chevrons
      float edge=12.1f-pose[Smile]*corner*1.5f+
        (mouthStyle==2?0:tooth*jagStyle*0.55f);
      float gap=pose[MouthOpen]*1.9f*(1-corner*0.65f);
      float thickness=0.48f*mouthThickness;
      bool lip=fabsf(yy-edge)<thickness;
      bool lower=gap>0.5f&&fabsf(yy-edge-gap)<thickness;
      bool caps=gap>0.5f&&ax>10.2f&&yy>=edge&&yy<=edge+gap;
      bool fang=mouthStyle==1&&fabsf(ax-7.7f)<0.65f&&
        yy>edge&&yy<edge+1.8f;
      if(lip||lower||caps||fang)
        result=multicolor?mix(primary,accent,clamp((x-4)/24)):primary;
      return result;
    }
    // Long stepped LED jaw with alternating notches and short fangs.
    // Openness separates a second angular edge instead of making round lips.
    float mx = x - 16, span = 11.3f - pose[MouthOpen] * 1.7f;
    if (fabsf(mx) < span) {
      float corner = fabsf(mx) / span;
      float jaw = 12.6f - pose[Smile] * (corner - 0.25f) * 1.35f -
                  gazeX * mx * 0.055f;
      int step = (int)floorf((x - 4.0f) / 2.3f);
      float notch = (step % 3 == 0 ? 1.30f : step % 3 == 2 ? -1.0f : 0) * jagStyle;
      float edge = jaw + notch;
      float gap = pose[MouthOpen] * (1.4f + 1.4f * (1 - corner));
      bool lip = fabsf(yy - edge) < 0.68f;
      bool fang = step % 3 == 1 && jagStyle > 0.15f && pose[MouthOpen] < 0.65f &&
                  fabsf(yy - edge - 1.1f) < 0.52f;
      bool lower = gap > 0.4f && corner < 0.86f &&
                   fabsf(yy - edge - gap) < 0.55f;
      if (lip || fang || lower)
        result = multicolor ? mix(primary, accent, clamp((x - 4.0f) / 24.0f)) : primary;
    }
    return result;
  }
  Color sampleAccents(Color result, float x, float y, Color primary, Color accent,
                      bool multicolor) const {
    const Color trim = multicolor ? accent : primary;
    float yy = y - head;
    float cheek = pose[Cheeks];
    if ((x < 3.5f || x > 28.5f) &&
        fabsf(yy - (10.1f - (x < 16 ? x - 2.5f : 29.5f - x) * 0.6f)) < 0.55f)
      result = mix(result, trim, cheek * 0.55f);
    return result;
  }
public:
  // Eye and jaw samplers have independent pose, gaze and blink state. The
  // legacy path calls both on the same state, preserving existing moods.
  Color sampleLayers(float x, float y, const Simulation& mouth, Color primary,
                     Color accent, bool multicolor) const {
    Color c = sampleEyes(x, y, primary, accent, multicolor);
    c = mouth.sampleMouth(c, x, y, primary, accent, multicolor);
    return sampleAccents(c, x, y, primary, accent, multicolor);
  }
  void setStyle(float wing, float jag) {
    wingStyle = clamp(wing); jagStyle = clamp(jag);
  }
  void seed(uint32_t value) { rng = value ? value : 1; }
  // 0 visor, 1 two fangs, 2 clean slit, 3 original notched jaw.
  void setMouthStyle(int style,float width=1,float thickness=1) {
    mouthStyle=style;mouthWidth=clamp(width,0.65f,1.2f);
    mouthThickness=clamp(thickness,0.5f,1.5f);
  }
  void setHeartEyes(bool enabled) { forceHearts=enabled; }
  Color pixelEyes(int x,int y,int width,int height,Color primary,Color accent,
                  bool multicolor,bool antialias,int layout=0) const {
    Color sum;
    int samples=antialias?3:1;
    for(int sy=0;sy<samples;++sy)for(int sx=0;sx<samples;++sx) {
      float px=(x+(sx+0.5f)/samples)*(layout?16.0f:32.0f)/width+(layout==2?16:0);
      Color c=sampleEyes(px,(y+(sy+0.5f)/samples)*16/height,primary,accent,multicolor);
      sum.r+=c.r;sum.g+=c.g;sum.b+=c.b;
    }
    return Color(sum.r/(samples*samples),sum.g/(samples*samples),sum.b/(samples*samples));
  }
  void blinkNow() { blinkAge = 0; blinkWait = 2.8f + randomUnit() * 4; }
  void update(float seconds, Mood mood, float speed, bool autoBlink, bool autoLook,
               float manualX, float manualY, int transitionMs,
               const float* overridePose = nullptr) {
    const float* targetPose = overridePose ? overridePose : mooddata::poseFor(mood);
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
    return pixelLayers(x,y,width,height,*this,primary,accent,multicolor,antialias,layout);
  }
  Color pixelLayers(int x, int y, int width, int height, const Simulation& mouth,
                    Color primary, Color accent, bool multicolor, bool antialias,
                    int layout = 0) const {
    Color sum;
    int samples = antialias ? 3 : 1;
    for (int sy = 0; sy < samples; ++sy) for (int sx = 0; sx < samples; ++sx) {
      float visorX = (x + (sx + 0.5f) / samples) * (layout == 1 || layout == 2 ? 16.0f : 32.0f) / width +
                     (layout == 2 ? 16.0f : 0.0f);
      Color c = sampleLayers(visorX,
                             (y + (sy + 0.5f) / samples) * 16 / height,
                             mouth, primary, accent, multicolor);
      sum.r += c.r; sum.g += c.g; sum.b += c.b;
    }
    float count = samples * samples;
    return Color(sum.r / count, sum.g / count, sum.b / count);
  }
};
}
