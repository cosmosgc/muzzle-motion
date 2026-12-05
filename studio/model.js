(function (root, factory) {
  const model = factory();
  if (typeof module === 'object' && module.exports) module.exports = model;
  else root.FaceStudioModel = model;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';
  const names = ['leftEye', 'rightEye', 'mouth'];
  const clone = value => JSON.parse(JSON.stringify(value));
  const clamp = (value, min, max) => Math.max(min, Math.min(max, value));
  const round = value => Math.round(value * 1000) / 1000;
  const shape = points => points.map(([x, y]) => [x, y]);
  const mirror = points => points.map(([x, y]) => [32 - x, y]).reverse();
  const presets = ['default', 'happy', 'neutral', 'angry', 'sad', 'sleepy',
    'surprised', 'wink', 'heart'];
  const baseEye = shape([[4.8, 4.8], [5.5, 3.7], [7.4, 3.2], [9.6, 3.7],
    [10.4, 4.9], [9.5, 6.6], [7.6, 7.0], [5.5, 6.4]]);
  const baseMouth = shape([[5, 11.4], [7, 11.0], [9, 12.0], [11, 11.2],
    [13, 12.4], [15, 11.5], [17, 12.5], [19, 11.4], [21, 12.3],
    [23, 11.3], [25, 12.0], [27, 11.5], [27, 13.2], [25, 12.8],
    [23, 13.8], [21, 13.0], [19, 14.0], [17, 13.1], [15, 14.0],
    [13, 13.0], [11, 13.8], [9, 12.8], [7, 13.4], [5, 12.7]]);

  function createProject(preset = 'default') {
    // Keep the original template names valid for existing projects/tools.
    preset = {rounded:'default', sharp:'angry'}[preset] || preset;
    if (!presets.includes(preset)) throw Error('Unknown Studio preset');
    let eye = clone(baseEye), mouth = clone(baseMouth);
    if (preset === 'happy' || preset === 'wink') {
      eye = shape([[4.8, 5.0], [5.3, 3.8], [7.2, 3.2], [9.5, 3.0],
        [10.4, 3.8], [9.4, 5.5], [7.4, 6.2], [5.5, 6.0]]);
      mouth.forEach(p => { p[1] = round(p[1] - 0.15 -
        0.75 * Math.abs(p[0] - 16) / 11); });
    }
    if (preset === 'neutral') {
      eye.forEach(p => {
        p[0] = round(7.8 + (p[0] - 7.8) * 0.83);
        p[1] = round(5.2 + (p[1] - 5.2) * 0.86);
      });
      mouth.forEach(p => { p[1] = round(12.5 + (p[1] - 12.5) * 0.55); });
    }
    if (preset === 'angry') {
      eye = shape([[4.0, 5.3], [5.1, 4.7], [7.1, 4.0], [9.7, 3.4],
        [10.9, 3.7], [10.0, 5.1], [7.8, 6.0], [5.1, 6.3]]);
      mouth.forEach((p, i) => {
        p[1] = round(12.5 + (p[1] - 12.5) * 1.15 + (i < 12 ? -0.1 : 0.1));
      });
    }
    if (preset === 'sad') {
      eye = shape([[4.7, 3.9], [5.9, 3.4], [7.4, 3.8], [9.5, 4.7],
        [10.3, 5.3], [9.4, 6.8], [7.4, 6.3], [5.5, 5.8]]);
      mouth.forEach(p => { p[1] = round(p[1] - 0.45 +
        0.9 * Math.abs(p[0] - 16) / 11); });
    }
    if (preset === 'sleepy') {
      eye.forEach(p => { p[1] = round(5.1 + (p[1] - 5.1) * 0.32); });
      mouth.forEach(p => { p[1] = round(12.5 + (p[1] - 12.5) * 0.6); });
    }
    if (preset === 'surprised') {
      eye.forEach(p => { p[0] = round(7.8 + (p[0] - 7.8) * 0.86);
        p[1] = round(5.1 + (p[1] - 5.1) * 1.3); });
      mouth.forEach(p => { p[0] = round(16 + (p[0] - 16) * 0.7);
        p[1] = round(12.5 + (p[1] - 12.5) * 1.35); });
    }
    if (preset === 'heart') {
      eye = shape([[7.8, 7.2], [5.1, 5.5], [4.7, 4.5], [5.5, 3.5],
        [6.5, 3.5], [7.8, 4.4], [9.0, 3.5], [10.1, 3.5],
        [10.9, 4.5], [10.5, 5.5]]);
      mouth.forEach(p => { p[1] = round(p[1] - 0.4); });
    }
    const first = {leftEye:eye, rightEye:mirror(eye), mouth};
    if (preset === 'wink')
      first.rightEye.forEach(p => { p[1] = round(5.2 + (p[1] - 5.2) * 0.18); });
    const second = clone(first);
    for (const eyeName of names.slice(0, 2))
      second[eyeName].forEach(p => { p[1] = round(p[1] +
        (preset === 'wink' && eyeName === 'rightEye' ? 0.1 : 0.5)); });
    second.mouth.forEach((p, i) => { p[1] = round(p[1] + (i < 12 ? -0.3 : 0.3)); });
    return {version:2, duration:1800, fps:24, easing:'smooth', loop:true,
      profile:'ws32', colors:{eye:'22d3ee', mouth:'f472b6'},
      layers:{eyes:{enabled:true},mouth:{enabled:true}},
      keyframes:[{time:0,shapes:first},{time:900,shapes:second}]};
  }

  function validateProject(input) {
    if (!input || typeof input !== 'object' || Array.isArray(input) ||
        input.version !== 1 && input.version !== 2)
      throw Error('Unsupported Studio project version');
    const {duration, fps, easing, loop, profile, colors, keyframes} = input;
    const layers = input.version === 1 ?
      {eyes:{enabled:true},mouth:{enabled:true}} : input.layers;
    if (!layers || typeof layers !== 'object' ||
        typeof layers.eyes?.enabled !== 'boolean' ||
        typeof layers.mouth?.enabled !== 'boolean')
      throw Error('Invalid eyes or mouth layer');
    if (!Number.isInteger(duration) || duration < 200 || duration > 12000 ||
        !Number.isInteger(fps) || fps < 5 || fps > 60 ||
        !['linear', 'smooth'].includes(easing) || typeof loop !== 'boolean' ||
        !['ws16', 'ws32', 'hub64', 'hub128'].includes(profile) ||
        !colors || !/^[0-9a-f]{6}$/i.test(colors.eye) ||
        !/^[0-9a-f]{6}$/i.test(colors.mouth))
      throw Error('Invalid timing, display profile or colors');
    if (!Array.isArray(keyframes) || keyframes.length < 1 || keyframes.length > 16 ||
        keyframes[0]?.time !== 0) throw Error('Expected 1–16 keyframes beginning at 0 ms');
    const counts = {};
    const cleanFrames = keyframes.map((frame, index) => {
      if (!frame || !Number.isInteger(frame.time) || frame.time < 0 ||
          frame.time >= duration || index > 0 && frame.time <= keyframes[index-1].time ||
          !frame.shapes || typeof frame.shapes !== 'object') throw Error('Invalid keyframe time or shape');
      const cleanShapes = {};
      for (const name of names) {
        const points = frame.shapes[name];
        if (!Array.isArray(points) || points.length < 3 || points.length > 32 ||
            counts[name] !== undefined && points.length !== counts[name])
          throw Error('Every keyframe must have matching 3–32 point polygons');
        counts[name] = points.length;
        cleanShapes[name] = points.map(point => {
          if (!Array.isArray(point) || point.length !== 2 ||
              !Number.isFinite(point[0]) || !Number.isFinite(point[1]) ||
              point[0] < 0 || point[0] > 32 || point[1] < 0 || point[1] > 16)
            throw Error('Points must be inside the 32×16 design space');
          return [round(point[0]), round(point[1])];
        });
        let area = 0;
        for (let i = 0; i < points.length; i++) {
          const a = points[i], b = points[(i + 1) % points.length];
          area += a[0] * b[1] - b[0] * a[1];
        }
        if (Math.abs(area) < 0.01) throw Error('Polygons need a visible area');
      }
      return {time:frame.time, shapes:cleanShapes};
    });
    return {version:2,duration,fps,easing,loop,profile,
      colors:{eye:colors.eye.toLowerCase(),mouth:colors.mouth.toLowerCase()},
      layers:{eyes:{enabled:layers.eyes.enabled},mouth:{enabled:layers.mouth.enabled}},
      keyframes:cleanFrames};
  }

  function loadLayer(project, layer, preset) {
    if (!['eyes','mouth'].includes(layer)) throw Error('Unknown face layer');
    const source = createProject(preset);
    const namesToLoad = layer === 'eyes' ? names.slice(0,2) : ['mouth'];
    for (const frame of project.keyframes) {
      const shapes = sample(source, frame.time * source.duration / project.duration);
      for (const name of namesToLoad) frame.shapes[name] = shapes[name];
    }
    project.layers[layer].enabled = true;
  }

  function sample(project, time) {
    const frames = project.keyframes, duration = project.duration;
    let t = project.loop ? ((time % duration) + duration) % duration : clamp(time, 0, duration);
    if (!project.loop && t >= frames[frames.length-1].time) return clone(frames[frames.length-1].shapes);
    let next = frames.findIndex(frame => frame.time > t);
    if (next < 0) next = frames.length;
    const a = frames[next-1] || frames[frames.length-1];
    const b = frames[next] || frames[0];
    const end = next === frames.length ? duration : b.time;
    let alpha = end === a.time ? 0 : clamp((t - a.time) / (end - a.time), 0, 1);
    if (project.easing === 'smooth') alpha = alpha * alpha * (3 - 2 * alpha);
    const shapes = {};
    for (const name of names)
      shapes[name] = a.shapes[name].map((point, i) =>
        point.map((coordinate, axis) => round(coordinate +
          (b.shapes[name][i][axis] - coordinate) * alpha)));
    return shapes;
  }
  function ensureKeyframe(project, time) {
    time = Math.round(clamp(time, 0, project.duration - 1));
    let found = project.keyframes.find(frame => frame.time === time);
    if (found) return found;
    if (project.keyframes.length >= 16) throw Error('At most 16 keyframes');
    found = {time, shapes:sample(project,time)};
    project.keyframes.push(found);
    project.keyframes.sort((a,b) => a.time-b.time);
    return found;
  }
  function movePoint(project, time, name, index, x, y) {
    if (!names.includes(name)) throw Error('Unknown shape');
    const frame = ensureKeyframe(project, time);
    if (!frame.shapes[name][index]) throw Error('Unknown point');
    frame.shapes[name][index] = [round(clamp(x,0,32)),round(clamp(y,0,16))];
  }
  function addPoint(project, time, name, index) {
    if (!names.includes(name)) throw Error('Unknown shape');
    const current = sample(project,time)[name];
    if (current.length >= 32 || index < 0 || index >= current.length)
      throw Error('At most 32 points per shape');
    ensureKeyframe(project,time);
    for (const frame of project.keyframes) {
      const path = frame.shapes[name], a = path[index], b = path[(index+1)%path.length];
      path.splice(index+1,0,[round((a[0]+b[0])/2),round((a[1]+b[1])/2)]);
    }
  }
  function removePoint(project, name, index) {
    if (!names.includes(name) || index < 0 || index >= project.keyframes[0].shapes[name].length ||
        project.keyframes[0].shapes[name].length <= 3) throw Error('Keep at least three points');
    for (const frame of project.keyframes) frame.shapes[name].splice(index,1);
  }
  function inside(path, x, y) {
    let hit = false;
    for (let i = 0, j = path.length-1; i < path.length; j=i++) {
      const a=path[i],b=path[j];
      if ((a[1]>y)!==(b[1]>y) &&
          x < (b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0]) hit=!hit;
    }
    return hit;
  }
  const profileSize = profile => ({
    ws16:[16,16],ws32:[32,16],hub64:[64,32],hub128:[128,32]
  })[profile];
  function raster(project, time, profile=project.profile) {
    const dims = profileSize(profile);
    if (!dims) throw Error('Unknown display profile');
    const [width,height] = dims, shapes=sample(project,time);
    const bytes = new Uint8Array(width*height*3);
    const colors = Object.fromEntries(['eye','mouth'].map(key =>
      [key,[0,2,4].map(i=>parseInt(project.colors[key].slice(i,i+2),16))]));
    for (let y=0;y<height;y++) for(let x=0;x<width;x++) {
      const px=(x+0.5)*32/width,py=(y+0.5)*16/height;
      const color=project.layers.mouth.enabled && inside(shapes.mouth,px,py) ?
        colors.mouth : project.layers.eyes.enabled &&
        (inside(shapes.leftEye,px,py)||inside(shapes.rightEye,px,py)) ?
        colors.eye : null;
      if (color) bytes.set(color,(y*width+x)*3);
    }
    return {width,height,bytes};
  }
  const cFloat = n => `${Number(n).toFixed(3)}f`;
  function generateCpp(project) {
    project = validateProject(project);
    const lengths = names.map(name => project.keyframes[0].shapes[name].length);
    const formatPoints = points => `{${points.map(([x,y]) =>
      `{${cFloat(x)}, ${cFloat(y)}}`).join(', ')}}`;
    const frameRows = project.keyframes.map(frame =>
      `  {${cFloat(frame.time)}, ${names.map(name=>formatPoints(frame.shapes[name])).join(', ')}}`).join(',\n');
    return `#pragma once
#include <stdint.h>
#include <math.h>
// Muzzle Motion standalone Studio export. Include this in ESP32 firmware and
// call pixelAt(x,y,width,height,timeMs) from the render loop; it does not
// install itself or replace the existing FaceSimulation automatically.
namespace muzzle_studio {
struct Point { float x, y; };
static const int LeftCount = ${lengths[0]}, RightCount = ${lengths[1]}, MouthCount = ${lengths[2]};
static const int FrameCount = ${project.keyframes.length};
static const float DurationMs = ${cFloat(project.duration)};
static const uint32_t EyeColor = 0x${project.colors.eye}u, MouthColor = 0x${project.colors.mouth}u;
static const bool EyesEnabled = ${project.layers.eyes.enabled}, MouthEnabled = ${project.layers.mouth.enabled};
struct Frame { float time; Point left[LeftCount], right[RightCount], mouth[MouthCount]; };
static const Frame Frames[FrameCount] = {
${frameRows}
};
inline bool inside(const Point* path, int count, float x, float y) {
  bool hit = false;
  for (int i=0,j=count-1;i<count;j=i++) {
    const Point& a=path[i]; const Point& b=path[j];
    if ((a.y>y)!=(b.y>y) && x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x) hit=!hit;
  }
  return hit;
}
inline void points(const Point* a,const Point* b,Point* out,int count,float alpha) {
  for (int i=0;i<count;i++) {
    out[i].x=a[i].x+(b[i].x-a[i].x)*alpha;
    out[i].y=a[i].y+(b[i].y-a[i].y)*alpha;
  }
}
inline uint32_t pixel(float x,float y,float timeMs) {
  float t=fmodf(timeMs,DurationMs); if (t<0) t+=DurationMs;
  ${project.loop ? '' : 'if (timeMs<=0) t=0; else if (timeMs>=Frames[FrameCount-1].time) t=Frames[FrameCount-1].time;'}
  int next=0; while(next<FrameCount && Frames[next].time<=t) ++next;
  int a=next>0?next-1:FrameCount-1, b=next<FrameCount?next:0;
  float end=b==0?DurationMs:Frames[b].time;
  float alpha=end==Frames[a].time?0:(t-Frames[a].time)/(end-Frames[a].time);
  ${project.easing === 'smooth' ? 'alpha=alpha*alpha*(3-2*alpha);' : ''}
  Point left[LeftCount],right[RightCount],mouth[MouthCount];
  points(Frames[a].left,Frames[b].left,left,LeftCount,alpha);
  points(Frames[a].right,Frames[b].right,right,RightCount,alpha);
  points(Frames[a].mouth,Frames[b].mouth,mouth,MouthCount,alpha);
   if (MouthEnabled && inside(mouth,MouthCount,x,y)) return MouthColor;
   if (EyesEnabled && (inside(left,LeftCount,x,y)||inside(right,RightCount,x,y))) return EyeColor;
  return 0;
}
inline uint32_t pixelAt(int x,int y,int width,int height,float timeMs) {
  return pixel((x+0.5f)*32.0f/width,(y+0.5f)*16.0f/height,timeMs);
}
} // namespace muzzle_studio
`;
  }
  return {createProject,validateProject,loadLayer,sample,ensureKeyframe,movePoint,addPoint,
    removePoint,inside,profileSize,raster,generateCpp,clone,names,presets};
});
