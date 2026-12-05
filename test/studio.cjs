// Run with: node test/studio.cjs. Tests browser model and generated C++ when c++ is available.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const studio = require('../studio/model.js');

const project = studio.validateProject(studio.createProject());
assert.equal(project.version,2);
assert.deepEqual(project.layers,{eyes:{enabled:true},mouth:{enabled:true}});
assert.deepEqual(studio.createProject(),studio.createProject('default'));
assert.deepEqual(studio.createProject(),studio.createProject('rounded'),
  'the existing starter face remains the default');
assert.equal(project.keyframes.length,2);
assert.equal(project.keyframes[0].time,0);
assert.deepEqual(studio.sample(project,1800),studio.sample(project,0));
const start=studio.sample(project,0).leftEye[0][1];
const end=studio.sample(project,900).leftEye[0][1];
assert(Math.abs(studio.sample(project,450).leftEye[0][1]-(start+end)/2)<0.002);
const still=studio.clone(project);
still.loop=false;
assert.deepEqual(studio.sample(still,still.duration),
  still.keyframes.at(-1).shapes);

const editing=studio.clone(project);
studio.addPoint(editing,450,'leftEye',2);
assert.equal(editing.keyframes.length,3);
assert(editing.keyframes.every(frame=>frame.shapes.leftEye.length===9));
studio.movePoint(editing,450,'leftEye',3,4.25,2.75);
assert.deepEqual(editing.keyframes[1].shapes.leftEye[3],[4.25,2.75]);
studio.removePoint(editing,'leftEye',3);
assert(editing.keyframes.every(frame=>frame.shapes.leftEye.length===8));
studio.validateProject(editing);

const legacy=studio.clone(project);
legacy.version=1; delete legacy.layers;
assert.deepEqual(studio.validateProject(legacy),project,
  'version 1 projects import with both layers visible');
const invalidLayer=studio.clone(project);
invalidLayer.layers.eyes.enabled='yes';
assert.throws(()=>studio.validateProject(invalidLayer),/layer/);
const mixed=studio.clone(project);
studio.ensureKeyframe(mixed,450);
const originalMouth=mixed.keyframes.map(frame=>studio.clone(frame.shapes.mouth));
studio.loadLayer(mixed,'eyes','heart');
assert.deepEqual(mixed.keyframes.map(frame=>frame.shapes.mouth),originalMouth);
assert.deepEqual(mixed.keyframes[0].shapes.leftEye,
  studio.createProject('heart').keyframes[0].shapes.leftEye);
assert(mixed.keyframes.every(frame=>frame.shapes.leftEye.length===10));
const mixedEyes=mixed.keyframes.map(frame=>studio.clone(frame.shapes.leftEye));
studio.loadLayer(mixed,'mouth','angry');
assert.deepEqual(mixed.keyframes.map(frame=>frame.shapes.leftEye),mixedEyes);
assert.notDeepEqual(mixed.keyframes[0].shapes.mouth,originalMouth[0]);
assert.equal(mixed.keyframes.length,3,'mixing does not erase animation keyframes');
assert.equal(mixed.duration,project.duration);
assert.throws(()=>studio.loadLayer(mixed,'overlay','happy'),/layer/);
studio.validateProject(mixed);
const eyesOnly=studio.clone(mixed);
eyesOnly.layers.mouth.enabled=false;
const mouthOnly=studio.clone(mixed);
mouthOnly.layers.eyes.enabled=false;
const blank=studio.clone(mouthOnly);
blank.layers.mouth.enabled=false;
const pixelCount=p=>studio.raster(p,0).bytes.filter(v=>v!==0).length;
assert(pixelCount(eyesOnly)>0&&pixelCount(mouthOnly)>0);
assert.equal(pixelCount(blank),0);
assert(pixelCount(mixed)>pixelCount(eyesOnly));
assert(pixelCount(mixed)>pixelCount(mouthOnly));
const overlap=studio.clone(project);
for(const frame of overlap.keyframes)
  frame.shapes.mouth.forEach(point=>{point[1]-=7});
const overlapShapes=studio.sample(overlap,0);
assert(studio.inside(overlapShapes.leftEye,7,5)&&
  studio.inside(overlapShapes.mouth,7,5));
const overlapPixel=(5*32+7)*3;
assert.deepEqual([...studio.raster(overlap,0).bytes.slice(overlapPixel,overlapPixel+3)],
  [0xf4,0x72,0xb6],'mouth overlays eyes at intersecting pixels');
assert(studio.generateCpp(overlap).indexOf('if (MouthEnabled && inside') <
  studio.generateCpp(overlap).indexOf('if (EyesEnabled &&'),
  'advanced C++ export uses the same mouth-over-eyes order');
assert.match(studio.generateCpp(eyesOnly),/MouthEnabled = false/);
assert.match(studio.generateCpp(mouthOnly),/EyesEnabled = false/);

for(const profile of ['ws16','ws32','hub64','hub128']){
  const {width,height,bytes}=studio.raster(project,0,profile);
  assert.equal(bytes.length,width*height*3);
  assert(bytes.some(value=>value!==0),`${profile} should show a face`);
}
const signatures=new Set();
for(const name of studio.presets){
  const preset=studio.validateProject(studio.createProject(name));
  const frame=studio.raster(preset,0);
  assert(frame.bytes.some(v=>v!==0),`${name} should produce a face`);
  signatures.add(Buffer.from(frame.bytes).toString('base64'));
}
assert.equal(signatures.size,studio.presets.length,'each mood should have a distinct preview');
assert.equal(studio.createProject('heart').keyframes[0].shapes.leftEye.length,10);
assert.deepEqual(studio.createProject('sharp'),studio.createProject('angry'));
assert.throws(()=>studio.createProject('unknown'),/preset/);
const broken=studio.clone(project);
broken.keyframes[1].shapes.rightEye.pop();
assert.throws(()=>studio.validateProject(broken),/matching/);
const invalid=studio.clone(project);
invalid.keyframes[0].shapes.leftEye[0]=[33,4];
assert.throws(()=>studio.validateProject(invalid),/32×16/);
const outOfOrder=studio.clone(project);
outOfOrder.keyframes[1].time=0;
assert.throws(()=>studio.validateProject(outOfOrder),/keyframe/);
assert.throws(()=>studio.validateProject({...project,version:3}),/version/);

const header=studio.generateCpp(project);
assert.match(header,/inline uint32_t pixelAt\(int x,int y,int width,int height,float timeMs\)/);
assert.match(header,/static const Frame Frames\[FrameCount\]/);
assert.match(header,/EyeColor = 0x22d3eeu/);
const script=fs.readFileSync(path.join(__dirname,'../studio/page.php'),'utf8');
assert.match(script,/id="pathCanvas"/);
assert.match(script,/id="scrub"/);
assert.match(script,/id="exportCode"/);
const presetChoices=script.match(/<select id="preset">([\s\S]*?)<\/select>/)[1];
assert.deepEqual([...presetChoices.matchAll(/<option value="([^"]+)"/g)].map(m=>m[1]),
  studio.presets,'preset selector and model stay in sync');
assert.match(script,/id="loadPreset"/);
for(const id of ['eyesEnabled','mouthEnabled','loadEyes','loadMouth'])
  assert.match(script,new RegExp(`id="${id}"`));
assert.match(fs.readFileSync(path.join(__dirname,'../web-root/studio/index.php'),'utf8'),
  /protogen\/studio\/page\.php/);
assert.match(fs.readFileSync(path.join(__dirname,'../site/nav.php'),'utf8'),
  /'studio' => \['studio\/'/);

const native=spawnSync('c++',['--version'],{encoding:'utf8'}).status===0;
const embedded=path.join(os.homedir(),'.platformio','packages','toolchain-xtensa-esp32',
  'bin',process.platform==='win32'?'xtensa-esp32-elf-g++.exe':'xtensa-esp32-elf-g++');
const compiler=native?'c++':fs.existsSync(embedded)?embedded:null;
if(compiler){
  const base=process.env.LOCALAPPDATA ?
    path.join(process.env.LOCALAPPDATA,'Temp','opencode') : os.tmpdir();
  const dir=fs.mkdtempSync(path.join(base,'muzzle-studio-'));
  try{
    fs.writeFileSync(path.join(dir,'face.h'),header);
    const cases=[
      [8,5,32,16,0],[24,5,32,16,0],[16,12,32,16,0],
      [8,5,32,16,450],[16,12,32,16,900],[4,3,16,16,400],
      [20,10,64,32,1200]
    ];
    const source='#include "face.h"\n#include <stdio.h>\nint main(){\n'+
      cases.map(([x,y,w,h,t])=>`printf("%06lx\\n",(unsigned long)muzzle_studio::pixelAt(${x},${y},${w},${h},${t}.0f));`).join('\n')+
      '\n}\n';
    fs.writeFileSync(path.join(dir,'main.cpp'),source);
    const exe=path.join(dir,process.platform==='win32'?'studio-test.exe':'studio-test');
    const build=spawnSync(compiler,['-std=c++11','-Wall','-Wextra','-pedantic',
      ...(native?[]:['-fsyntax-only']),path.join(dir,'main.cpp'),
      ...(native?['-o',exe]:[])],{encoding:'utf8'});
    assert.equal(build.status,0,build.stderr||build.stdout);
    if(native){
      const run=spawnSync(exe,[],{encoding:'utf8'});
      assert.equal(run.status,0,run.stderr);
      const cpp=run.stdout.trim().split(/\s+/);
      const js=cases.map(([x,y,w,h,t])=>{
        const profile=w===16?'ws16':w===64?'hub64':'ws32';
        const bytes=studio.raster(project,t,profile).bytes;
        return Array.from(bytes.slice((y*w+x)*3,(y*w+x)*3+3))
          .map(v=>v.toString(16).padStart(2,'0')).join('');
      });
      assert.deepEqual(cpp,js,'generated C++ must rasterize the same pixels as Studio');
    }
    for(const [name,candidate] of [['eyes',eyesOnly],['mouth',mouthOnly]]){
      const h=path.join(dir,`${name}.h`),cpp=path.join(dir,`${name}.cpp`);
      fs.writeFileSync(h,studio.generateCpp(candidate));
      fs.writeFileSync(cpp,`#include "${name}.h"\n#include <stdio.h>\nint main(){`+
        'printf("%06lx\\n",(unsigned long)muzzle_studio::pixelAt(8,5,32,16,0));'+
        'printf("%06lx\\n",(unsigned long)muzzle_studio::pixelAt(16,12,32,16,0));}\n');
      const output=path.join(dir,`${name}${process.platform==='win32'?'.exe':''}`);
      const result=spawnSync(compiler,['-std=c++11','-Wall','-Wextra','-pedantic',
        ...(native?[]:['-fsyntax-only']),cpp,...(native?['-o',output]:[])],
      {encoding:'utf8'});
      assert.equal(result.status,0,result.stderr||result.stdout);
      if(native){
        const actual=spawnSync(output,[],{encoding:'utf8'});
        assert.equal(actual.status,0,actual.stderr);
        const bytes=studio.raster(candidate,0).bytes;
        const expected=[[8,5],[16,12]].map(([x,y])=>
          Array.from(bytes.slice((y*32+x)*3,(y*32+x)*3+3))
            .map(v=>v.toString(16).padStart(2,'0')).join(''));
        assert.deepEqual(actual.stdout.trim().split(/\s+/),expected,
          `C++ ${name}-only layer preview must match Studio`);
      }
    }
  }finally{fs.rmSync(dir,{recursive:true,force:true})}
}
console.log('PASS: Studio shapes, keyframes, profiles, validation, route'+
  (native?', C++ pixel parity':compiler?', ESP32 C++ syntax':' (C++ compiler unavailable locally)'));
