// Hardware-independent verification of stream length, tail clearing and DMA
// brightness calls. Build with -Itest/display_stubs.
#include "../include/Display.h"
#include "../include/Hub75Display.h"
#include "../include/FaceSimulation/PreparedColumn.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(){
  WS2812Display ws;
  CRGB pixels[4096];
  fill_solid(pixels,4096,CRGB::White);
  ws.begin();
  assert(FastLED.sent.size()==512); // blank a previously lit second panel on boot
  ws.present(pixels,20);
  assert(FastLED.sent.size()==256);
  for(const CRGB& c:FastLED.sent)assert(c.r==255);
  ws.setPanels(2);ws.present(pixels,20);
  assert(FastLED.sent.size()==512);
  ws.setPanels(1);ws.present(pixels,20);
  assert(FastLED.sent.size()==512); // one final black tail
  for(int i=256;i<512;++i)assert(FastLED.sent[i].r==0);
  ws.present(pixels,20);
  assert(FastLED.sent.size()==256);
  // Preserve serpentine mapping, both panel boundaries and mirroring.
  for(int panels=1;panels<=2;++panels)for(int mirror=0;mirror<2;++mirror){
    ws.setPanels(panels);ws.setMirrorX(mirror);
    int w=ws.width();
    for(int i=0;i<w*16;++i)pixels[i]=CRGB(i%251,i/251,0);
    ws.present(pixels,20);
    for(int y=0;y<16;++y)for(int x=0;x<w;++x){
      int lx=mirror?w-1-x:x;
      int physical=(lx/16)*256+y*16+(y%2?15-lx%16:lx%16);
      assert(FastLED.sent[physical].r==pixels[y*w+x].r);
      assert(FastLED.sent[physical].g==pixels[y*w+x].g);
    }
  }
  Hub75Display hub;hub.begin();
  fill_solid(pixels,4096,CRGB::Black);
  hub.present(pixels,20);hub.present(pixels,20);
  assert(MatrixPanel_I2S_DMA::brightnessWrites==1);
  assert(MatrixPanel_I2S_DMA::pixelWrites==0);
  assert(MatrixPanel_I2S_DMA::lineWrites==128); // 64 per frame instead of 4096 calls
  hub.present(pixels,21);
  assert(MatrixPanel_I2S_DMA::brightnessWrites==2);
  // Flat colors, gradient, alternating singletons and mixed runs. Compare every
  // physical pixel, including duplicated single-panel slots and all mirroring.
  for(int panels=1;panels<=2;++panels)for(int mirror=0;mirror<2;++mirror)
    for(int pattern=0;pattern<4;++pattern){
      hub.setPanels(panels);hub.setMirrorX(mirror);
      int w=hub.width();
      for(int y=0;y<32;++y)for(int x=0;x<w;++x){
        int c=pattern==0?0:pattern==1?x:pattern==2?x%2:(x/7)%3;
        pixels[y*w+x]=CRGB(c,y,c*3);
      }
      memset(MatrixPanel_I2S_DMA::touches,0,sizeof MatrixPanel_I2S_DMA::touches);
      hub.present(pixels,21);
      for(int y=0;y<32;++y)for(int x=0;x<128;++x){
        int px=x%w,lx=mirror?w-1-px:px;
        CRGB expected=pixels[y*w+lx],actual=MatrixPanel_I2S_DMA::output[y*128+x];
        assert(actual.r==expected.r&&actual.g==expected.g&&actual.b==expected.b);
        assert(MatrixPanel_I2S_DMA::touches[y*128+x]==1);
      }
    }
  // Representative actual face: every LED still receives the same RGB value,
  // but long empty runs should reduce calls into the DMA driver.
  facefx::Simulation eyes;
  for(int i=0;i<120;++i)eyes.update(0.033f,facefx::Happy,1,false,false,0,0,650);
  facefx::PreparedColumn column;
  for(int x=0;x<128;++x){
    column.prepare(eyes,eyes,x,128,32,facefx::Color(34,211,238),
      facefx::Color(244,114,182),true,true);
    for(int y=0;y<32;++y){
      facefx::Color c=column.pixel(y);
      pixels[y*128+x]=CRGB((uint8_t)c.r,(uint8_t)c.g,(uint8_t)c.b);
    }
  }
  hub.setPanels(2);hub.setMirrorX(false);
  MatrixPanel_I2S_DMA::pixelWrites=MatrixPanel_I2S_DMA::lineWrites=0;
  hub.present(pixels,21);
  for(int i=0;i<4096;++i){
    CRGB a=MatrixPanel_I2S_DMA::output[i],b=pixels[i];
    assert(a.r==b.r&&a.g==b.g&&a.b==b.b);
  }
  int calls=MatrixPanel_I2S_DMA::pixelWrites+MatrixPanel_I2S_DMA::lineWrites;
  assert(calls<4096);
  printf("128x32 happy face: %d driver calls instead of 4096 (RGB888 output unchanged)\n",calls);
  puts("PASS: WS2812 active length/clearing/mapping; HUB75 RGB888 runs, both panel counts/mirroring, brightness caching");
}
