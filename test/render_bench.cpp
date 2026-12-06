// Optional host CPU comparison only; not an ESP32/DMA FPS measurement.
// cl /O2 /EHsc /Iinclude test/render_bench.cpp
// c++ -O2 -std=c++11 -Iinclude test/render_bench.cpp -o render-bench
#include "FaceSimulation.h"
#include <chrono>
#include <stdio.h>
int main() {
  const int widths[]={16,32,64,128};
  for(int width : widths) {
    int height=width>=64?32:16;
    facefx::Simulation sim;
    sim.seed(42);
    double checksum=0;
    auto start=std::chrono::steady_clock::now();
    for(int frame=0;frame<64;++frame) {
      sim.update(.033f,(facefx::Mood)((frame/8)%8),1,true,true,0,0,650);
      for(int y=0;y<height;++y)for(int x=0;x<width;++x) {
        auto c=sim.pixel(x,y,width,height,facefx::Color(34,211,238),
                         facefx::Color(244,114,182),true,true);
        checksum+=c.r+c.g+c.b;
      }
    }
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/64;
    printf("%dx%d soft-AA: %.3f host ms/frame; checksum %.0f\n",width,height,ms,checksum);
  }
}
