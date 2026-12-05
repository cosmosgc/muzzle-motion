#pragma once
#include <ArduinoJson.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "StudioProject.h"

namespace facefx { namespace studio {
inline uint8_t profileCode(const char* name) {
  const char* const profiles[]={"ws16","ws32","hub64","hub128"};
  for(uint8_t i=0;i<4;++i)if(!strcmp(name,profiles[i]))return i+1;
  return 0;
}
inline const char* profileName(uint8_t code) {
  const char* const profiles[]={"ws16","ws32","hub64","hub128"};
  return code>=1&&code<=4?profiles[code-1]:"";
}
inline bool readJson(JsonDocument& d,Project& out,const char* profile) {
  JsonObject root=d.as<JsonObject>();
  if(root.isNull()||!root["version"].is<int>()||root["version"].as<int>()!=2||
     !root["duration"].is<int>()||!root["fps"].is<int>()||
     !root["easing"].is<const char*>()||!root["loop"].is<bool>()||
     !root["profile"].is<const char*>()||strcmp(root["profile"].as<const char*>(),profile)||
     !root["colors"].is<JsonObject>()||!root["layers"].is<JsonObject>()||
     !root["keyframes"].is<JsonArray>())return false;
  JsonObject colors=root["colors"].as<JsonObject>(),layers=root["layers"].as<JsonObject>();
  if(!colors["eye"].is<const char*>()||!colors["mouth"].is<const char*>()||
     !layers["eyes"]["enabled"].is<bool>()||!layers["mouth"]["enabled"].is<bool>())
    return false;
  const char* eye=colors["eye"].as<const char*>(),*mouth=colors["mouth"].as<const char*>();
  for(const char* c : {eye,mouth}) {
    if(strlen(c)!=6)return false;
    for(int i=0;i<6;++i)if(!isxdigit((unsigned char)c[i]))return false;
  }
  const char* easing=root["easing"].as<const char*>();
  if(strcmp(easing,"smooth")&&strcmp(easing,"linear"))return false;
  int duration=root["duration"].as<int>(),fps=root["fps"].as<int>();
  if(duration<200||duration>12000||fps<5||fps>60)return false;
  out.duration=duration;out.fps=fps;out.profile=profileCode(profile);
  out.loop=root["loop"].as<bool>();out.smooth=!strcmp(easing,"smooth");
  out.eyesEnabled=layers["eyes"]["enabled"].as<bool>();
  out.mouthEnabled=layers["mouth"]["enabled"].as<bool>();
  out.eyeColor=strtoul(eye,nullptr,16);out.mouthColor=strtoul(mouth,nullptr,16);
  JsonArray frames=root["keyframes"].as<JsonArray>();
  if(frames.size()<1||frames.size()>MaxFrames)return false;
  out.frames=frames.size();
  const char* names[]={"leftEye","rightEye","mouth"};
  for(int f=0;f<out.frames;++f){
    JsonObject frame=frames[f].as<JsonObject>();
    if(frame.isNull()||!frame["time"].is<int>()||!frame["shapes"].is<JsonObject>())
      return false;
    int time=frame["time"].as<int>();
    if(time<0||time>=duration)return false;
    out.key[f].time=time;
    JsonObject shapes=frame["shapes"].as<JsonObject>();
    for(int k=0;k<3;++k) {
      if(!shapes[names[k]].is<JsonArray>())return false;
      JsonArray points=shapes[names[k]].as<JsonArray>();
      if(points.size()<3||points.size()>(k==2?MaxPoints:MaxEyePoints)||
         (f&&points.size()!=out.counts[k]))return false;
      out.counts[k]=points.size();
      for(int i=0;i<out.counts[k];++i) {
        JsonArray pair=points[i].as<JsonArray>();
        if(pair.isNull()||pair.size()!=2)return false;
        float coords[2];
        for(int j=0;j<2;++j) {
          JsonVariant v=pair[j];
          if(!v.is<int>()&&!v.is<float>()&&!v.is<double>())return false;
          coords[j]=v.as<float>();
          if(!isfinite(coords[j])||coords[j]<0||coords[j]>(j?16:32))return false;
        }
        out.key[f].path[k][i]={(uint16_t)lroundf(coords[0]*1000),
                                (uint16_t)lroundf(coords[1]*1000)};
      }
    }
  }
  return valid(out);
}
inline void writeJson(JsonDocument& d,const Project& p) {
  d["version"]=2;d["duration"]=p.duration;d["fps"]=p.fps;
  d["easing"]=p.smooth?"smooth":"linear";d["loop"]=p.loop;d["profile"]=profileName(p.profile);
  char eye[7],mouth[7];
  snprintf(eye,sizeof eye,"%06lx",(unsigned long)p.eyeColor);
  snprintf(mouth,sizeof mouth,"%06lx",(unsigned long)p.mouthColor);
  d["colors"]["eye"]=eye;d["colors"]["mouth"]=mouth;
  d["layers"]["eyes"]["enabled"]=p.eyesEnabled;
  d["layers"]["mouth"]["enabled"]=p.mouthEnabled;
  JsonArray frames=d["keyframes"].to<JsonArray>();
  const char* names[]={"leftEye","rightEye","mouth"};
  for(int f=0;f<p.frames;++f) {
    JsonObject frame=frames.add<JsonObject>();
    frame["time"]=p.key[f].time;
    for(int k=0;k<3;++k){
      JsonArray path=frame["shapes"][names[k]].to<JsonArray>();
      for(int i=0;i<p.counts[k];++i){
        JsonArray point=path.add<JsonArray>();
        point.add(p.key[f].path[k][i].x/1000.0f);
        point.add(p.key[f].path[k][i].y/1000.0f);
      }
    }
  }
}
} }
