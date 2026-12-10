#pragma once
#include "../FaceSimulation.h"

namespace facefx {
// Cache x-dependent geometry for one column's AA samples. No framebuffer,
// heap allocation or approximation: evaluate the same silhouettes at the same
// sample coordinates as Simulation::pixelLayers, reusing geometry across rows.
class PreparedColumn {
  struct Eye {
    bool active;
    float wedgeLimit, ovalBase, top, thickness, height2, centerY, hx;
    float minY, maxY;
    Color ink;
  };
  struct Sample {
    Eye eyes[2];
    bool mouthActive, legacyFang, cheekActive;
    float ax, corner, edge, gap, cheekY, mouthMinY, mouthMaxY;
    Color mouthInk;
  } samples[3];
  int sampleCount = 1, height = 16, style = 0;
  float eyeHead = 0, mouthHead = 0, eyeY = 0, hearts = 0, roundness = 0;
  float lipThickness = 0, cheekAlpha = 0;
  Color trim;

  Color sample(const Sample& s, float y, bool eyesOnly) const {
    Color result;
    float yy = y - eyeHead;
    for (int i=0;i<2;++i) {
      const Eye& e=s.eyes[i];
      if(!e.active||yy<e.minY||yy>e.maxY)continue;
      bool ordinary=false, heart=false;
      if(hearts!=1) {
        float wedge=fminf(e.wedgeLimit,
          fminf((yy-e.top)/1.5f,(e.top+e.thickness-yy)/1.5f));
        float ovalY=yy-e.centerY;
        float oval=e.ovalBase-ovalY*ovalY/e.height2;
        ordinary=mix(wedge,oval,roundness)>0;
      }
      if(hearts!=0) {
        float hy=-(yy-5.35f-eyeY)/2.5f;
        float a=e.hx*e.hx+hy*hy-1;
        heart=a*a*a-e.hx*e.hx*hy*hy*hy<=0;
      }
      Color ink;
      if(hearts==0)ink=ordinary?e.ink:Color();
      else if(hearts==1)ink=heart?e.ink:Color();
      else ink=mix(ordinary?e.ink:Color(),heart?e.ink:Color(),hearts);
      result.r+=ink.r;result.g+=ink.g;result.b+=ink.b;
    }
    if(eyesOnly)return result;
    float my=y-mouthHead;
    if(s.mouthActive&&my>=s.mouthMinY&&my<=s.mouthMaxY) {
      bool lip, lower, fang;
      if(style!=3) {
        lip=fabsf(my-s.edge)<lipThickness;
        lower=s.gap>0.5f&&fabsf(my-s.edge-s.gap)<lipThickness;
        bool caps=s.gap>0.5f&&s.ax>10.2f&&my>=s.edge&&my<=s.edge+s.gap;
        fang=style==1&&fabsf(s.ax-7.7f)<0.65f&&my>s.edge&&my<s.edge+1.8f;
        if(lip||lower||caps||fang)result=s.mouthInk;
      } else {
        lip=fabsf(my-s.edge)<0.68f;
        fang=s.legacyFang&&fabsf(my-s.edge-1.1f)<0.52f;
        lower=s.gap>0.4f&&s.corner<0.86f&&fabsf(my-s.edge-s.gap)<0.55f;
        if(lip||fang||lower)result=s.mouthInk;
      }
    }
    if(s.cheekActive&&fabsf(yy-s.cheekY)<0.55f)
      result=mix(result,trim,cheekAlpha);
    return result;
  }
public:
  void prepare(const Simulation& eyes,const Simulation& mouth,int x,int width,
               int h,Color primary,Color accent,bool multicolor,bool aa,int layout=0) {
    sampleCount=aa?3:1;height=h;style=mouth.mouthStyle;
    eyeHead=eyes.head;mouthHead=mouth.head;eyeY=eyes.gazeY*0.35f;
    hearts=eyes.forceHearts?1:eyes.pose[Hearts];
    roundness=clamp(eyes.pose[EyeRoundness]);
    lipThickness=0.48f*mouth.mouthThickness;
    cheekAlpha=eyes.pose[Cheeks]*0.55f;trim=multicolor?accent:primary;
    float shut=eyes.closure();
    for(int sx=0;sx<sampleCount;++sx) {
      float px=(x+(sx+0.5f)/sampleCount)*
        (layout==1||layout==2?16.0f:32.0f)/width+(layout==2?16.0f:0.0f);
      Sample& s=samples[sx];
      for(int i=0;i<2;++i) {
        Eye& e=s.eyes[i];
        float dx=px-(i?24.2f:7.8f)-eyes.gazeX*0.65f;
        e.active=fabsf(dx)<=5.5f;
        if(!e.active)continue;
        float outward=i?dx:-dx;
        float open=eyes.pose[Openness]*(1-shut)*(i?1-eyes.pose[RightWink]:1);
        e.top=3.5f+fmaxf(0,-outward)*0.24f-
          fmaxf(0,outward)*(0.05f+0.16f*eyes.wingStyle+0.06f*eyes.pose[Smile])+
          eyes.pose[Tilt]*(-outward)*0.18f+eyes.gazeX*dx*0.16f+eyeY;
        float taper=clamp((5.8f-outward)/9.5f,0.17f,1);
        e.thickness=0.22f+2.6f*open*taper;
        float ovalWidth=3.25f-0.7f*clamp(open-0.85f);
        float ovalHeight=0.10f+2.0f*open;
        e.wedgeLimit=1-fabsf(dx)/5.45f;
        e.ovalBase=1-dx*dx/(ovalWidth*ovalWidth);
        e.height2=ovalHeight*ovalHeight;
        e.centerY=5.2f-0.20f*eyes.pose[Smile]+
          eyes.pose[Tilt]*(-outward)*0.13f+eyeY;
        e.hx=dx/2.65f;
        // The mixed ordinary silhouette cannot be positive outside the union
        // of the wedge and oval. The heart polynomial is negative only within
        // |hy|<2. Pad bounds to avoid rejecting a floating-point edge sample.
        e.minY=fminf(e.top,e.centerY-ovalHeight)-0.001f;
        e.maxY=fmaxf(e.top+e.thickness,e.centerY+ovalHeight)+0.001f;
        if(hearts!=0) {
          e.minY=fminf(e.minY,5.35f+eyeY-5.001f);
          e.maxY=fmaxf(e.maxY,5.35f+eyeY+5.001f);
        }
        e.ink=multicolor?mix(accent,primary,clamp((outward+4.8f)/10.0f)):primary;
      }
      if(style!=3) {
        s.ax=fabsf((px-16)/mouth.mouthWidth);
        s.mouthActive=s.ax<11.2f;
        s.corner=clamp((s.ax-7.0f)/4.2f);
        float tooth=1-fabsf(fmodf(s.ax,4.0f)-2.0f);
        s.edge=12.1f-mouth.pose[Smile]*s.corner*1.5f+
          (style==2?0:tooth*mouth.jagStyle*0.55f);
        s.gap=mouth.pose[MouthOpen]*1.9f*(1-s.corner*0.65f);
        s.mouthMinY=s.edge-lipThickness-0.001f;
        s.mouthMaxY=s.edge+fmaxf(s.gap+lipThickness,style==1?1.8f:0)+0.001f;
      } else {
        float mx=px-16,span=11.3f-mouth.pose[MouthOpen]*1.7f;
        s.ax=fabsf(mx);s.mouthActive=s.ax<span;s.corner=s.ax/span;
        float jaw=12.6f-mouth.pose[Smile]*(s.corner-0.25f)*1.35f-
          mouth.gazeX*mx*0.055f;
        int step=(int)floorf((px-4.0f)/2.3f);
        float notch=(step%3==0?1.30f:step%3==2?-1.0f:0)*mouth.jagStyle;
        s.edge=jaw+notch;
        s.gap=mouth.pose[MouthOpen]*(1.4f+1.4f*(1-s.corner));
        s.legacyFang=step%3==1&&mouth.jagStyle>0.15f&&mouth.pose[MouthOpen]<0.65f;
        s.mouthMinY=s.edge-0.681f;
        s.mouthMaxY=s.edge+fmaxf(s.gap+0.55f,1.62f)+0.001f;
      }
      s.mouthInk=multicolor?mix(primary,accent,clamp((px-4.0f)/24.0f)):primary;
      s.cheekActive=px<3.5f||px>28.5f;
      s.cheekY=10.1f-(px<16?px-2.5f:29.5f-px)*0.6f;
    }
  }
  Color pixel(int y,bool eyesOnly=false) const {
    Color sum;
    for(int sy=0;sy<sampleCount;++sy) {
      float py=(y+(sy+0.5f)/sampleCount)*16/height;
      for(int sx=0;sx<sampleCount;++sx) {
        Color c=sample(samples[sx],py,eyesOnly);
        sum.r+=c.r;sum.g+=c.g;sum.b+=c.b;
      }
    }
    float count=sampleCount*sampleCount;
    return Color(sum.r/count,sum.g/count,sum.b/count);
  }
};
}
