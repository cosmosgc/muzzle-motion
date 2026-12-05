#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

namespace facefx { namespace studio {
// v2 Studio JSON is the portable format. These fixed-size structs are only
// the private, validated firmware representation; no heap or image frames.
constexpr uint8_t MaxFrames = 4, MaxPoints = 32, MaxEyePoints = 16;
struct Point { uint16_t x, y; }; // thousandths of the 32x16 design space
struct Frame { uint16_t time; Point path[3][MaxPoints]; };
struct Project {
  uint16_t duration;
  uint8_t fps, frames, counts[3], profile;
  bool loop, smooth, eyesEnabled, mouthEnabled;
  uint32_t eyeColor, mouthColor;
  Frame key[MaxFrames];
};
struct Vertex { float x, y; };
struct Path {
  Vertex point[MaxPoints];
  uint8_t count;
  float minX, maxX, minY, maxY;
};
struct Prepared {
  Path path[3];
  bool eyesEnabled, mouthEnabled;
  uint32_t eyeColor, mouthColor;
};
inline float area(const Point* path, uint8_t count) {
  float twice = 0;
  for (int i=0;i<count;++i) {
    const Point& a=path[i],&b=path[(i+1)%count];
    twice += float(a.x)*b.y-float(b.x)*a.y;
  }
  return twice / 2000000.0f;
}
inline bool valid(const Project& p) {
  if (p.duration<200||p.duration>12000||p.fps<5||p.fps>60||
      p.profile<1||p.profile>4||
      p.frames<1||p.frames>MaxFrames||p.key[0].time!=0) return false;
  for(int k=0;k<3;++k)
    if(p.counts[k]<3||p.counts[k]>(k==2?MaxPoints:MaxEyePoints))return false;
  for(int f=0;f<p.frames;++f) {
    if(p.key[f].time>=p.duration||(f&&p.key[f].time<=p.key[f-1].time))return false;
    for(int k=0;k<3;++k) {
      for(int i=0;i<p.counts[k];++i)
        if(p.key[f].path[k][i].x>32000||p.key[f].path[k][i].y>16000)return false;
      if(fabsf(area(p.key[f].path[k],p.counts[k]))<0.01f)return false;
    }
  }
  return true;
}
inline bool inside(const Path& path,float x,float y) {
  if(x<path.minX||x>path.maxX||y<path.minY||y>path.maxY)return false;
  bool hit=false;
  for(int i=0,j=path.count-1;i<path.count;j=i++) {
    const Vertex& a=path.point[i],&b=path.point[j];
    if((a.y>y)!=(b.y>y) && x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x) hit=!hit;
  }
  return hit;
}
inline void prepareLayer(const Project& project,Prepared& out,int begin,int end,float clockMs) {
  float t=project.loop?fmodf(clockMs,project.duration):
    fminf(fmaxf(clockMs,0),project.key[project.frames-1].time);
  if(t<0)t+=project.duration;
  int next=0;
  while(next<project.frames&&project.key[next].time<=t)++next;
  int a=next?next-1:project.frames-1,b=next<project.frames?next:0;
  float endMs=b==0?project.duration:project.key[b].time;
  float alpha=endMs==project.key[a].time?0:(t-project.key[a].time)/
    (endMs-project.key[a].time);
  if(project.smooth)alpha=alpha*alpha*(3-2*alpha);
  for(int k=begin;k<end;++k) {
    Path& path=out.path[k];
    path.count=project.counts[k];
    path.minX=32;path.maxX=0;path.minY=16;path.maxY=0;
    for(int i=0;i<path.count;++i) {
      const Point& pa=project.key[a].path[k][i],&pb=project.key[b].path[k][i];
      float x=roundf(pa.x+(float(pb.x)-pa.x)*alpha)/1000.0f;
      float y=roundf(pa.y+(float(pb.y)-pa.y)*alpha)/1000.0f;
      path.point[i]={x,y};
      if(x<path.minX)path.minX=x;
      if(x>path.maxX)path.maxX=x;
      if(y<path.minY)path.minY=y;
      if(y>path.maxY)path.maxY=y;
    }
  }
}
inline void prepare(const Project& project,Prepared& out,float eyesMs,float mouthMs) {
  out.eyesEnabled=project.eyesEnabled;out.mouthEnabled=project.mouthEnabled;
  out.eyeColor=project.eyeColor;out.mouthColor=project.mouthColor;
  prepareLayer(project,out,0,2,eyesMs);
  prepareLayer(project,out,2,3,mouthMs);
}
inline uint32_t pixel(const Prepared& p,float x,float y) {
  // Eyes are painted first; mouth takes precedence where polygons overlap.
  uint32_t color=p.eyesEnabled&&
    (inside(p.path[0],x,y)||inside(p.path[1],x,y))?p.eyeColor:0;
  if(p.mouthEnabled&&inside(p.path[2],x,y))color=p.mouthColor;
  return color;
}
} }
