// Check the optimized path against the original sampler and benchmark both.
// Compile with optimization, but without fast-math; pixel edges are intentional.
#include "../include/FaceSimulation/PreparedColumn.h"
#include <assert.h>
#include <chrono>
#include <stdio.h>
#include <vector>
using namespace facefx;
static const Color primary(34,211,238),accent(244,114,182);
static volatile float sink=0;
static void equal(Color a,Color b) {
  assert(fabsf(a.r-b.r)<0.0001f);
  assert(fabsf(a.g-b.g)<0.0001f);
  assert(fabsf(a.b-b.b)<0.0001f);
}
static void compare(const Simulation& eyes,const Simulation& mouth,int w,int h,
                    int layout,bool aa,bool multicolor) {
  PreparedColumn column;
  for(int x=0;x<w;++x) {
    column.prepare(eyes,mouth,x,w,h,primary,accent,multicolor,aa,layout);
    for(int y=0;y<h;++y) {
      equal(column.pixel(y),eyes.pixelLayers(x,y,w,h,mouth,primary,accent,multicolor,aa,layout));
      equal(column.pixel(y,true),eyes.pixelEyes(x,y,w,h,primary,accent,multicolor,aa,layout));
    }
  }
}
static double bench(const Simulation& eyes,const Simulation& mouth,int w,int h,bool prepared) {
  PreparedColumn column;
  const int frames=40;
  float total=0;
  auto start=std::chrono::steady_clock::now();
  for(int frame=0;frame<frames;++frame) {
    if(prepared) {
      for(int x=0;x<w;++x) {
        column.prepare(eyes,mouth,x,w,h,primary,accent,true,true);
        for(int y=0;y<h;++y) {
          Color c=column.pixel(y);total+=c.r+c.g+c.b;
        }
      }
    }else{
      for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        Color c=eyes.pixelLayers(x,y,w,h,mouth,primary,accent,true,true);
        total+=c.r+c.g+c.b;
      }
    }
  }
  sink=total;
  return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/frames;
}
int main() {
  Simulation eyes,mouth;
  eyes.seed(42);mouth.seed(99);
  // Independent animated poses/gaze, partial heart transitions, blinks, all
  // mouths, cropped layouts, AA modes and both production display resolutions.
  for(int step=0;step<64;++step) {
    eyes.update(0.033f,(Mood)(step%8),1.3f,true,true,0,0,650);
    mouth.update(0.033f,(Mood)((step+3)%8),0.7f,true,true,0,0,900);
    eyes.setStyle((step%5)/4.0f,(step%7)/6.0f);
    mouth.setStyle((step%7)/6.0f,(step%5)/4.0f);
    mouth.setMouthStyle(step%4,step%2?0.65f:1.2f,step%2?0.5f:1.5f);
    eyes.setHeartEyes(step%7==0);
    if(step%11==0)eyes.blinkNow();
    for(int layout=0;layout<3;++layout)
      for(int aa=0;aa<2;++aa)compare(eyes,mouth,16,16,layout,aa,step%2);
    compare(eyes,mouth,32,16,0,true,true);
    compare(eyes,mouth,64,32,step%3,true,true);
    compare(eyes,mouth,128,32,0,true,true);
  }
  for(int mood=0;mood<8;++mood) {
    eyes.setHeartEyes(false);
    for(int i=0;i<120;++i) {
      eyes.update(0.033f,(Mood)mood,1,false,false,mood%2?1:-1,mood%2?-1:1,650);
      mouth.update(0.033f,(Mood)((mood+4)%8),1,false,false,0,0,650);
    }
    for(int style=0;style<4;++style) {
      mouth.setMouthStyle(style,1.2f,1.5f);
      compare(eyes,mouth,128,32,0,true,true);
      compare(eyes,mouth,64,32,2,false,false);
    }
  }
  // Sculpt extremes and fractional heart/roundness mixes exercise the
  // conservative vertical bounds, including wide/open/thick mouths.
  for(int i=0;i<32;++i) {
    float pose[ParameterCount]={i%2?1.4f:0.1f,i%4<2?-1.0f:1.0f,
      i%8<4?-1.0f:1.0f,i%2?1.0f:0.0f,0,(i%5)/4.0f,1,(i%7)/6.0f};
    eyes.update(0.1f,Neutral,1,false,false,i%2?1:-1,i%2?-1:1,0,pose);
    mouth.update(0.1f,Neutral,1,false,false,0,0,0,pose);
    eyes.setHeartEyes(i%3==0);
    mouth.setMouthStyle(i%4,i%2?1.2f:0.65f,i%2?1.5f:0.5f);
    compare(eyes,mouth,128,32,0,true,true);
    compare(eyes,mouth,16,16,i%3,false,false);
  }
  // Benchmark a fresh, fixed pose so adding correctness cases above does not
  // change the measured workload (e.g. residual heart blends or sculpt styles).
  eyes=Simulation();mouth=Simulation();
  eyes.setHeartEyes(false);
  mouth.setMouthStyle(0);
  for(int i=0;i<120;++i) {
    eyes.update(0.033f,Happy,1,false,false,0,0,650);
    mouth.update(0.033f,Happy,1,false,false,0,0,650);
  }
  printf("PASS: optimized/reference samples match; column scratch %zu bytes\n",sizeof(PreparedColumn));
  for(int w : {16,64,128}) {
    int h=w==16?16:32;
    double reference=bench(eyes,mouth,w,h,false),optimized=bench(eyes,mouth,w,h,true);
    printf("%dx%d host render: reference %.3f ms, prepared %.3f ms, %.2fx\n",
      w,h,reference,optimized,reference/optimized);
  }
}
