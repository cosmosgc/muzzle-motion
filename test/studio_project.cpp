#include "../include/FaceSimulation/StudioProject.h"
#include "../include/FaceSimulation/MatrixRain.h"
#include "../include/FaceSimulation/LightOverlays.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
using namespace facefx::studio;
static_assert(sizeof(Project)<=2048,"Studio upload must remain bounded");
static_assert(sizeof(Prepared)<=1024,"Studio frame must not become an image buffer");
static_assert(sizeof(facefx::MatrixRain)<=320,"Rain must use per-column state");
static_assert(sizeof(facefx::LightParticles)<=128,"Particles must remain bounded");

int main() {
  static Project project = {};
  project.duration=1000;project.fps=24;project.frames=2;project.profile=2;
  project.counts[0]=project.counts[1]=project.counts[2]=4;
  project.loop=true;project.smooth=false;
  project.eyesEnabled=project.mouthEnabled=true;
  project.eyeColor=0x22d3ee;project.mouthColor=0xf472b6;
  project.key[0].time=0;project.key[1].time=500;
  const Point left[4]={{2000,3000},{8000,3000},{8000,7000},{2000,7000}};
  const Point right[4]={{24000,3000},{30000,3000},{30000,7000},{24000,7000}};
  const Point mouth[4]={{8000,11000},{24000,11000},{24000,14000},{8000,14000}};
  for(int f=0;f<2;++f){
    memcpy(project.key[f].path[0],left,sizeof left);
    memcpy(project.key[f].path[1],right,sizeof right);
    memcpy(project.key[f].path[2],mouth,sizeof mouth);
    if(f)for(int i=0;i<4;++i)project.key[f].path[2][i].y+=1000;
  }
  assert(valid(project));
  Prepared p={};
  prepare(project,p,0,0);
  assert(pixel(p,5,5)==project.eyeColor);
  assert(pixel(p,16,12)==project.mouthColor);
  assert(pixel(p,16,5)==0);
  memcpy(project.key[0].path[2],left,sizeof left);
  prepare(project,p,0,0);
  assert(pixel(p,5,5)==project.mouthColor);
  memcpy(project.key[0].path[2],mouth,sizeof mouth);
  prepare(project,p,0,250);
  assert(pixel(p,16,12)==project.mouthColor);
  prepare(project,p,0,500);
  assert(pixel(p,16,11.5f)==0);
  project.eyesEnabled=false;prepare(project,p,0,0);
  assert(pixel(p,5,5)==0&&pixel(p,16,12)==project.mouthColor);
  project.mouthEnabled=false;prepare(project,p,0,0);
  assert(pixel(p,16,12)==0);
  project.loop=false;project.mouthEnabled=true;
  prepare(project,p,2000,2000);
  assert(pixel(p,16,11.5f)==0); // a non-looping layer holds its last keyframe
  project.key[1].path[2][0].x=32001;
  assert(!valid(project));
  project.key[1].path[2][0].x=8000;
  project.key[1].time=0;assert(!valid(project));
  project.key[1].time=500;project.profile=0;assert(!valid(project));
  puts("PASS: bounded Studio project, independent layer clocks, visibility and geometry validation");
}
