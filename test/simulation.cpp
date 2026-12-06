// Host-only tests: cl /EHsc /std:c++14 test/simulation.cpp /Fe:simulation-test.exe
// Or: c++ -std=c++11 test/simulation.cpp -o simulation-test
#include "../include/FaceSimulation.h"
#include "../include/FaceSimulation/Effects.h"
#include "../include/FaceSimulation/MatrixRain.h"
#include "../include/FaceSimulation/LightOverlays.h"
#include "../include/AudioSpectrum.h"
#include "../include/AudioTuning.h"
#include "../include/TextScroller.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace facefx;
static const Color primary(34,211,238), accent(244,114,182);
static std::vector<Color> frame(const Simulation& s, bool aa = true) {
  std::vector<Color> result;
  for (int y=0;y<16;++y) for(int x=0;x<16;++x)
    result.push_back(s.pixel(x,y,16,16,primary,accent,true,aa));
  return result;
}
static float distance(const std::vector<Color>& a, const std::vector<Color>& b) {
  float sum=0;
  for(size_t i=0;i<a.size();++i)
    sum+=fabsf(a[i].r-b[i].r)+fabsf(a[i].g-b[i].g)+fabsf(a[i].b-b[i].b);
  return sum;
}
static void settle(Simulation& s, Mood mood, float x=0, float y=0) {
  for(int i=0;i<120;++i) s.update(1.0f/30,mood,1,false,false,x,y,650);
}
static float eyeEnergy(const Simulation& s) {
  float total=0;
  for(int y=2;y<9;++y) for(int x=0;x<16;++x) {
    Color c=s.pixel(x,y,16,16,primary,accent,true,true);
    total+=c.r+c.g+c.b;
  }
  return total;
}
int main(int argc, char** argv) {
  Simulation s;
  settle(s, Neutral);
  auto neutral=frame(s);
  s.update(1.0f/30,Angry,1,false,false,0,0,1000);
  auto intermediate=frame(s);
  settle(s,Angry);
  auto angry=frame(s);
  assert(distance(neutral,angry)>1000);
  Simulation rounded;
  settle(rounded,Neutral);
  Color neutralLowerEye=rounded.pixel(78,70,320,160,primary,accent,true,false);
  Color angryLowerEye=s.pixel(78,70,320,160,primary,accent,true,false);
  assert(neutralLowerEye.r+neutralLowerEye.g+neutralLowerEye.b>250);
  assert(angryLowerEye.r+angryLowerEye.g+angryLowerEye.b<10);
  settle(rounded,Surprised);
  assert(distance(neutral,frame(rounded))>1000);
  settle(rounded,Sleepy);
  assert(distance(neutral,frame(rounded))>1000);
  assert(distance(neutral,intermediate)<distance(neutral,angry)*0.5f);
  assert(distance(intermediate,angry)>100);
  settle(s,Neutral);
  Simulation pairedEyes,pairedMouth;
  pairedEyes.seed(4821);pairedMouth.seed(4821);
  for (Mood mood : {Happy,Neutral,Angry,Sad,Sleepy,Surprised,Wink,Heart}) {
    for(int tick=0;tick<100;++tick) {
      pairedEyes.update(0.033f,mood,1,true,true,0,0,650);
      pairedMouth.update(0.033f,mood,1,true,true,0,0,650);
    }
    for(int y=0;y<16;++y)for(int x=0;x<32;++x) {
      Color old=pairedEyes.pixel(x,y,32,16,primary,accent,true,true);
      Color split=pairedEyes.pixelLayers(x,y,32,16,pairedMouth,
                                         primary,accent,true,true);
      assert(old.r==split.r && old.g==split.g && old.b==split.b);
    }
  }
  Simulation separateMouth;
  settle(separateMouth,Angry);
  Color ordinaryJaw=s.pixel(16,12,32,16,primary,accent,true,false);
  assert(s.pixelLayers(16,12,32,16,s,primary,accent,true,false).r==ordinaryJaw.r);
  float jawDifference=0,eyeDifference=0;
  for(int y=0;y<16;++y)for(int x=0;x<32;++x) {
    Color original=s.pixel(x,y,32,16,primary,accent,true,false);
    Color mixed=s.pixelLayers(x,y,32,16,separateMouth,primary,accent,true,false);
    if(y>9)jawDifference+=fabsf(original.r-mixed.r);
    if(y<9)eyeDifference+=fabsf(original.r-mixed.r);
  }
  assert(jawDifference>100 && eyeDifference<0.01f);
  MatrixRain rainA,rainB;
  rainA.reset(128,123);rainB.reset(128,123);
  for(int tick=0;tick<200;++tick){rainA.advance(33,32);rainB.advance(33,32);}
  for(int y=0;y<32;++y)for(int x=0;x<128;++x)
    assert(rainA.strength(x,y)==rainB.strength(x,y));
  assert(rainA.strength(128,5)==0 && rainA.strength(-1,5)==0);
  Scanline sweep;
  sweep.reset();
  assert(sweep.strength(0,16)==190 && sweep.strength(15,16)==100);
  sweep.advance(110,16);
  assert(sweep.strength(2,16)==190 && sweep.strength(0,16)==40);
  assert(sweep.strength(-1,16)==0 && sweep.strength(16,16)==0);
  for (auto mode : {LightParticles::Sparkles,LightParticles::Embers}) {
    LightParticles first,second;
    first.reset(128,32,9821,mode);second.reset(128,32,9821,mode);
    int visible=0;
    for(int frame=0;frame<300;++frame) {
      first.advance(33);second.advance(33);
      for(int i=0;i<LightParticles::Count;++i) {
        assert(first.x(i)==second.x(i) && first.y(i)==second.y(i));
        assert(first.strength(i)==second.strength(i));
        assert(first.x(i)>=0 && first.x(i)<128);
        assert(first.y(i)>=0 && first.y(i)<32);
        visible+=first.strength(i)>0;
      }
    }
    assert(visible>0 && first.strength(-1)==0 && first.strength(12)==0);
  }
  settle(s,Neutral,1,-1);
  assert(distance(neutral,frame(s))>1000); // manual gaze moves the entire visor shape
  settle(s,Neutral);
  // Rounded neutral eyes stay solid: no central pupil cutout or white catchlight.
  for (int center : {78,242}) {
    Color solid=s.pixel(center,45,320,160,primary,accent,true,false);
    assert(solid.r+solid.g+solid.b>250);
  }
  for (int y=20;y<90;++y) for (int x=0;x<320;++x) {
    Color c=s.pixel(x,y,320,160,primary,accent,true,false);
    assert(c.g<=primary.g+0.01f && c.b<=primary.b+0.01f);
  }
  // The jaw has several real stepped changes, not one smooth human smile.
  s.setMouthStyle(3); // legacy style remains selectable
  int last=-1,steps=0;
  for (int x=6;x<=26;x+=2) {
    int first=-1;
    for (int y=100;y<155;++y) {
      Color c=s.pixel(x*10+5,y,320,160,primary,accent,true,false);
      if (c.r+c.g+c.b>250) { first=y; break; }
    }
    assert(first>=0);
    if (last>=0 && abs(first-last)>=7) ++steps;
    last=first;
  }
  assert(steps>=3);
  s.setMouthStyle(0);
  Simulation sculpt;
  settle(sculpt,Neutral);
  float customPose[ParameterCount]={0.35f,-0.8f,1.0f,0.6f,0,0,0.35f,0};
  sculpt.setStyle(1,1);
  sculpt.update(0.1f,Neutral,1,false,false,0,0,0,customPose);
  assert(distance(frame(s),frame(sculpt))>1000);
  assert(audiofx::tuneBand(40,0,0,100,200,72)==80);
  assert(audiofx::tuneBand(40,0,12,100,200,72)==40);
  assert(audiofx::tuneBand(0,80,3,100,100,50)==40);
  assert(audiofx::tuneBand(100,0,0,300,200,0)==100);
  float openEnergy=eyeEnergy(s);
  s.blinkNow();
  s.update(0.075f,Neutral,1,false,false,0,0,0);
  assert(eyeEnergy(s)<openEnergy*0.45f);
  settle(s,Neutral);
  assert(fabsf(eyeEnergy(s)-openEnergy)<10);
  assert(distance(frame(s,true),frame(s,false))>100); // AA has a measurable effect
  // Each single-panel visor view samples a different region of the same 32x16 design.
  Color full=s.pixel(3,5,16,16,primary,accent,true,true,0);
  Color left=s.pixel(3,5,16,16,primary,accent,true,true,1);
  assert(fabsf(full.r-left.r)+fabsf(full.g-left.g)+fabsf(full.b-left.b)>1);
  float cropDifference=0;
  for(int y=2;y<9;++y) for(int x=0;x<16;++x) {
    Color l=s.pixel(x,y,16,16,primary,accent,true,true,1);
    Color r=s.pixel(x,y,16,16,primary,accent,true,true,2);
    cropDifference+=fabsf(l.r-r.r)+fabsf(l.g-r.g)+fabsf(l.b-r.b);
  }
  assert(cropDifference>100);
  assert(s.pixel(6,5,32,16,primary,accent,true,true,0).g>=0);
  assert(effect(Color(0,120,0),3,4,100,1).r!=effect(Color(0,120,0),9,4,100,1).r);
  assert(antialias(Color(2,5,7),1,0.1f).g==0);
  assert(antialias(Color(80,120,80),2,0.1f).g==255);
  float baseline=2048,level=0;
  for(int i=0;i<100;++i) audioEnvelope(2048,baseline,level);
  assert(audioEnvelope(3000,baseline,level)>0);
  // Frequency-specific test: changing the sine pitch must move the dominant bar.
  int16_t lowTone[audiofx::Samples], highTone[audiofx::Samples], silence[audiofx::Samples] = {};
  uint8_t lowBands[audiofx::Bands], highBands[audiofx::Bands], quiet[audiofx::Bands];
  for (int i = 0; i < audiofx::Samples; ++i) {
    lowTone[i] = (int16_t)(10000 * sinf(6.2831853f * 300 * i / 11025));
    highTone[i] = (int16_t)(10000 * sinf(6.2831853f * 2900 * i / 11025));
  }
  audiofx::spectrum(lowTone, 11025, lowBands);
  audiofx::spectrum(highTone, 11025, highBands);
  audiofx::spectrum(silence, 11025, quiet);
  int lowPeak=0, highPeak=0;
  for(int i=0;i<audiofx::Bands;++i) {
    if(lowBands[i]>lowBands[lowPeak])lowPeak=i;
    if(highBands[i]>highBands[highPeak])highPeak=i;
    assert(quiet[i]==0);
  }
  assert(highPeak>lowPeak+3 && lowBands[lowPeak]>30 && highBands[highPeak]>30);

  Simulation a,b;
  a.seed(123);b.seed(123);
  for(int i=0;i<240;++i) {
    a.update(1.0f/30,Happy,1,true,true,0,0,650);
    b.update(1.0f/30,Happy,1,true,true,0,0,650);
  }
  assert(distance(frame(a),frame(b))==0); // controllable seed, not render-rate randomness
  auto first=frame(a);
  for(int i=0;i<75;++i) a.update(1.0f/30,Happy,1,true,true,0,0,650);
  assert(distance(first,frame(a))>100);
  for(int mood=0;mood<8;++mood) for(int i=0;i<120;++i) {
    a.update(i%17==0?10:1.0f/30,(Mood)mood,3,true,true,0,0,650);
    for(Color c:frame(a))
      assert(isfinite(c.r)&&isfinite(c.g)&&isfinite(c.b)&&
             c.r>=0&&c.r<=255&&c.g>=0&&c.g<=255&&c.b>=0&&c.b<=255);
  }
  const char* text="A";
  assert(textfx::row('a',0)==textfx::row('A',0));
  assert(textfx::row('@',0)==textfx::row('?',0));
  assert(textfx::coverage(text,1,0,0,16,true)==0); // entirely offscreen on right
  assert(textfx::coverage(text,1,0,0,-6,true)==0); // entirely offscreen on left
  assert(textfx::coverage(text,1,1,0,0,false)==1);
  assert(textfx::coverage(text,1,0,0,-0.5f,true)==0.5f);
  assert(textfx::coverage(text,1,0,-1,0,true)==0);
  assert(textfx::coverage(text,1,0,7,0,true)==0);
  for(int ch=32;ch<=126;++ch) for(int y=0;y<7;++y) assert(textfx::row((char)ch,y)<32);

  // Optional PPM contact sheet to visually inspect the exact native renderer.
  if(argc>1) {
    FILE* file=fopen(argv[1],"wb");assert(file);
    const int scale=12,width=32*8*scale,height=16*scale;
    fprintf(file,"P6\n%d %d\n255\n",width,height);
    std::vector<Color> gallery;
    for(int mood=0;mood<8;++mood) {
      Simulation model;settle(model,(Mood)mood);
      for(int y=0;y<16;++y) for(int x=0;x<32;++x)
        gallery.push_back(model.pixel(x,y,32,16,primary,accent,true,true));
    }
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
      int mood=x/(32*scale);
      Color c=gallery[mood*512+(y/scale)*32+(x/scale)%32];
      unsigned char rgb[3]={(unsigned char)c.r,(unsigned char)c.g,(unsigned char)c.b};
      fwrite(rgb,1,3,file);
    }
    fclose(file);
  }
  puts("PASS: visor moods/layouts, real FFT frequency bands, effects, gaze, blink, AA, seeded simulation, text clipping");
}
