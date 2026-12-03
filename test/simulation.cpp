// Host-only tests: cl /EHsc /std:c++14 test/simulation.cpp /Fe:simulation-test.exe
// Or: c++ -std=c++11 test/simulation.cpp -o simulation-test
#include "../include/FaceSimulation.h"
#include "../include/TextScroller.h"
#include <assert.h>
#include <stdio.h>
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
  assert(distance(neutral,intermediate)<distance(neutral,angry)*0.5f);
  assert(distance(intermediate,angry)>100);
  settle(s,Neutral);
  settle(s,Neutral,1,-1);
  assert(distance(neutral,frame(s))>1000); // manual gaze actually moves pupils
  settle(s,Neutral);
  float openEnergy=eyeEnergy(s);
  s.blinkNow();
  s.update(0.075f,Neutral,1,false,false,0,0,0);
  assert(eyeEnergy(s)<openEnergy*0.45f);
  settle(s,Neutral);
  assert(fabsf(eyeEnergy(s)-openEnergy)<10);
  assert(distance(frame(s,true),frame(s,false))>100); // AA has a measurable effect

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
    const int scale=12,width=16*8*scale,height=16*scale;
    fprintf(file,"P6\n%d %d\n255\n",width,height);
    std::vector<Color> gallery;
    for(int mood=0;mood<8;++mood) { Simulation model;settle(model,(Mood)mood);auto f=frame(model);gallery.insert(gallery.end(),f.begin(),f.end()); }
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
      int mood=x/(16*scale);
      Color c=gallery[mood*256+(y/scale)*16+(x/scale)%16];
      unsigned char rgb[3]={(unsigned char)c.r,(unsigned char)c.g,(unsigned char)c.b};
      fwrite(rgb,1,3,file);
    }
    fclose(file);
  }
  puts("PASS: mood morphs, gaze, blink, anti-aliasing, seeded simulation, bounded rendering, text clipping");
}
