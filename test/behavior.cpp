#include "../include/FaceSimulation/MoodCycle.h"
#include "../include/FaceSimulation/VisorOverlays.h"
#include "../include/FaceSimulation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>
using namespace facefx;
static_assert(sizeof(MoodCycle)<=16,"Mood timer must remain bounded");
static_assert(sizeof(MoodCycleSettings)<=16,"Mood weights must remain bounded");

int main() {
  MoodCycleSettings s;
  assert(s.valid() && !s.enabled);
  s.avoidRepeat=false;
  int counts[8]={};
  for(unsigned roll=0;roll<100;++roll)++counts[MoodCycle::choose(s,0,roll)];
  for(int i=0;i<8;++i)assert(counts[i]==s.weights[i]);
  s.avoidRepeat=true;
  for(unsigned roll=0;roll<1000;++roll)assert(MoodCycle::choose(s,0,roll)!=0);
  memset(s.weights,0,sizeof s.weights);assert(!s.valid());
  s.weights[7]=100;
  assert(s.valid() && MoodCycle::choose(s,7,910)==7); // one enabled mood can hold
  MoodCycle cycle;cycle.seed(42);
  s.enabled=true;s.minSeconds=s.maxSeconds=5;cycle.restart(s);
  assert(cycle.advance(4999,s,0,false)==-1 && cycle.remainingMs()==1);
  assert(cycle.advance(80000,s,0,true)==-1 && cycle.remainingMs()==1);
  assert(cycle.advance(1,s,0,false)==7 && cycle.remainingMs()==5000);
  s.enabled=false;assert(cycle.advance(80000,s,7,false)==-1);
  s.enabled=true;
  uint32_t before=0xfffffff0u,after=0x00001378u;
  assert(cycle.advance(after-before,s,0,false)==7); // 5000 ms across rollover
  s.minSeconds=40;s.maxSeconds=20;assert(!s.valid());
  s.minSeconds=5;s.maxSeconds=9;
  for(int i=0;i<50;++i) {cycle.restart(s);assert(cycle.remainingMs()>=5000&&cycle.remainingMs()<=9000);}

  // Every procedural overlay lights pixels on all display profiles and crops.
  for(int mode=5;mode<=8;++mode)for(int w : {16,32,64,128}) {
    int h=w>=64?32:16,lit=0;
    for(int layout=0;layout<3;++layout)for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
      float px=(x+.5f)*(layout?16.0f:32.0f)/w+(layout==2?16:0);
      OverlayInk a=visorOverlay(mode,px,(y+.5f)*16/h,1234);
      OverlayInk b=visorOverlay(mode,px,(y+.5f)*16/h,1234);
      assert(a.alpha==b.alpha && a.r==b.r);
      lit+=a.alpha>0;
    }
    assert(lit>0 && lit<w*h*3/2);
  }
  Simulation face;face.update(.1f,Neutral,1,false,false,0,0,0);
  Color primary(34,211,238),accent(244,114,182);
  float mouthBefore=0,mouthAfter=0;
  for(int y=10;y<16;++y)for(int x=0;x<32;++x)
    mouthBefore+=face.pixel(x,y,32,16,primary,accent,true,true).g;
  face.setHeartEyes(true);
  for(int y=10;y<16;++y)for(int x=0;x<32;++x)
    mouthAfter+=face.pixel(x,y,32,16,primary,accent,true,true).g;
  assert(mouthBefore==mouthAfter && mouthAfter>0);
  // Two separate eye hearts, dark center, no whole-face heart.
  assert(face.pixelEyes(8,5,32,16,primary,accent,true,false).g>0);
  assert(face.pixelEyes(24,5,32,16,primary,accent,true,false).g>0);
  assert(face.pixelEyes(16,5,32,16,primary,accent,true,false).g==0);
  float signatures[4]={};
  for(int style=0;style<4;++style) {
    face.setMouthStyle(style);
    for(int y=9;y<16;++y)for(int x=0;x<32;++x)
      signatures[style]+=face.pixel(x,y,32,16,primary,accent,true,true).g;
  }
  assert(signatures[0]!=signatures[1]&&signatures[0]!=signatures[2]&&signatures[0]!=signatures[3]);
  puts("PASS: exact mood weights, rare/disabled moods, dwell/pause/rollover, four overlays, heart eyes preserve mouth, mouth styles");
}
