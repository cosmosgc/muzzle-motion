// Hardware-independent verification of stream length, tail clearing and DMA
// brightness calls. Build with -Itest/display_stubs.
#include "../include/Display.h"
#include "../include/Hub75Display.h"
#include <assert.h>
#include <stdio.h>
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
  hub.present(pixels,20);hub.present(pixels,20);
  assert(MatrixPanel_I2S_DMA::brightnessWrites==1);
  assert(MatrixPanel_I2S_DMA::pixelWrites==8192);
  hub.present(pixels,21);
  assert(MatrixPanel_I2S_DMA::brightnessWrites==2);
  puts("PASS: WS2812 active length, startup/tail clearing, panel mapping; HUB75 brightness caching");
}
