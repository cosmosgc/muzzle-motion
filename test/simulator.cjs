// Dependency-free API regression suite for both browser-only display profiles.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const code = fs.readFileSync(path.join(__dirname, '../simulator/sim-api.js'), 'utf8');
const studio=require('../studio/model.js');

async function check(kind, panelWidth, height) {
  const store = new Map();
  let time = 2000;
  const window = {FaceStudioModel:studio,
    fetch: () => { throw Error('Simulator must not call the real API'); }};
  const context = vm.createContext({
    window, Response, Uint8Array, Math, performance: {now: () => time},
    localStorage: {
      getItem: key => store.get(key) || null,
      setItem: (key, value) => store.set(key, value)
    },
    document: {
      currentScript: {dataset: {kind}},
      addEventListener() {}
    }
  });
  vm.runInContext(code, context);
  const get = async route => {
    const response = await window.fetch('/api/' + route);
    assert.equal(response.status, 200, route);
    return response.json();
  };
  const post = (route, value) => window.fetch('/api/' + route, {
    method: 'POST', body: JSON.stringify(value)
  });
  assert.equal((await get('capabilities')).width, panelWidth * (kind === 'hub75' ? 2 : 1));
  const frame = () => window.fetch('/api/frame').then(r => r.arrayBuffer());
  assert.equal((await frame()).byteLength, panelWidth * height * (kind === 'hub75' ? 2 : 1) * 3);
  const state = await get('state');
  assert.equal(state.panels, kind === 'hub75' ? 2 : 1);
  let response = await post('state', {face:'sad',shader:1,panels:1,brightness:10});
  assert.equal(response.status, 200);
  assert.equal((await get('capabilities')).width, panelWidth);
  assert.equal((await frame()).byteLength, panelWidth * height * 3);
  response = await post('custom', ['ff0000']);
  assert.equal(response.status, 400);
  response = await post('custom', Array(panelWidth * height).fill('00ff00'));
  assert.equal(response.status, 200);
  assert.equal((await get('custom')).length, panelWidth * height);
  response = await post('disabled', [0, panelWidth * height - 1]);
  assert.equal(response.status, 200);
  assert.equal((await get('disabled')).length, 2);
  time += 1500;
  const bytes = new Uint8Array(await frame());
  assert.equal(bytes[0], 0, 'masked output must be black');
  assert.equal(bytes[1], 0, 'masked output must be black');
  assert.equal(bytes[2], 0, 'masked output must be black');
  response = await post('state', {audioMode:4});
  assert.equal(response.status, 200);
  response = await post('audio', Array(16).fill(35));
  assert.equal(response.status, 200);
  response = await post('audio', [101]);
  assert.equal(response.status, 400);
  response = await post('diagnostics', {mode:'corners'});
  assert.equal(response.status, 200);
  assert.equal((await get('state')).activeFace, 'diagnostic');
  const diagnosticFrame=new Uint8Array(await frame());
  assert.equal(diagnosticFrame[0],255,'diagnostics override masked pixels and audio');
  await post('state',{blackout:true});
  assert(new Uint8Array(await frame()).every(v=>v===0),'blackout is the final override');
  await post('state',{blackout:false});
  response = await post('text', {message:'HELLO',active:true});
  assert.equal(response.status, 200);
  assert.equal((await get('state')).activeFace, 'text');
  assert.equal((await post('save', {})).status, 200);
  assert(store.has('muzzle-motion-simulator-' + kind));
  assert.equal((await get('network')).ip, 'browser simulation');
  response=await post('expressions',{slot:2,name:'Blade',eyeOpen:105,eyeTilt:-30,
    eyeWing:75,jawCurve:50,jawOpen:20,jawJag:90});
  assert.equal(response.status,200);
  assert.equal((await get('expressions')).slots[2].name,'Blade');
  await post('state',{face:'sculpt',expressionSlot:2});
  assert.equal((await get('state')).eyeWing,75);
  assert.equal((await post('expressions',{slot:1,name:'bad',eyeOpen:100})).status,400);
  await post('state',{audioMode:1,demoLevel:50,sensitivity:200,bassBoost:200,
    smoothing:0,barPlacement:1});
  time+=2000;
  await frame();
  assert.equal(window.muzzleSimulator.state.barPlacement,1);
  await post('state',{face:'sculpt',panels:2,shader:0,audioMode:0,
    transitionMs:0,autoLook:false,blink:false,eyeOpen:140,eyeWing:100,
    jawOpen:65,jawJag:100});
  time+=1000;
  const sculptOpen=new Uint8Array(await frame());
  await post('state',{eyeOpen:10,eyeWing:0,jawOpen:0,jawJag:0});
  time+=50;
  const sculptClosed=new Uint8Array(await frame());
  assert(sculptOpen.reduce((n,v,i)=>n+(v!==sculptClosed[i]),0)>30,
    'editor settings alter rendered eyes and jaw on both profiles');
  await post('state',{face:'neutral'});
  time+=50;
  const neutralPixels=new Uint8Array(await frame());
  await post('state',{face:'angry'});
  time+=50;
  const angryPixels=new Uint8Array(await frame());
  assert(neutralPixels.reduce((n,v,i)=>n+(v!==angryPixels[i]),0)>30,
    'rounded neutral and sharp angry eyes render differently');
  await post('state',{face:'surprised'});
  time+=50;
  const surprisedPixels=new Uint8Array(await frame());
  assert(neutralPixels.reduce((n,v,i)=>n+(v!==surprisedPixels[i]),0)>30,
    'surprised mood has a distinct eye and mouth silhouette');
  if (kind === 'ws2812') {
    time += 2000; // finish startup reveal
    await post('state', {face:'neutral',panels:2,shader:0,audioMode:0,
      transitionMs:0,autoLook:false,blink:false});
    const face = new Uint8Array(await frame());
    for (const x of [8,23]) {
      const i = (5 * 32 + x) * 3;
      assert(face[i]+face[i+1]+face[i+2]>250, 'visor eyes have no pupil cutouts');
      assert(face[i+1]<=211 && face[i+2]<=238, 'no white eye catchlight');
    }
  }
  for(const route of ['blink','boop','startup'])
    assert.equal((await post(route, {})).status, 200);
  const previous=(await get('state')).face;
  const project=studio.createProject();
  project.profile=kind==='hub75'?'hub128':'ws32';
  assert.equal((await post('studio',{...project,version:3})).status,400);
  assert.equal((await post('studio',project)).status,200);
  const rejected=studio.clone(project);
  rejected.profile=kind==='hub75'?'ws32':'hub128';
  assert.equal((await post('studio',rejected)).status,400);
  assert.equal((await get('studio')).profile,project.profile,
    'invalid upload retains the previously active project');
  assert.equal((await get('state')).face,previous,'upload is not automatic activation');
  await post('state',{face:'studio',overlay:'none',audioMode:0,blackout:false});
  time+=2000;
  const both=new Uint8Array(await frame());
  const noEyes=studio.clone(project);noEyes.layers.eyes.enabled=false;
  assert.equal((await post('studio',noEyes)).status,200);
  const onlyMouth=new Uint8Array(await frame());
  assert(both.some((value,i)=>value!==onlyMouth[i]),
    'eye layer toggle changes Studio device-frame preview');
  await post('state',{overlay:'rain'});
  time+=200;
  const rain=new Uint8Array(await frame());
  assert(rain.some((value,i)=>value!==onlyMouth[i]),'procedural rain modifies output');
  for(const overlay of ['scanline','sparkles','embers']){
    assert.equal((await post('state',{overlay})).status,200);
    time+=200;
    const composited=new Uint8Array(await frame());
    assert(composited.some((value,i)=>value!==onlyMouth[i]),
      `${overlay} modifies device-frame preview`);
  }
  assert.equal((await post('state',{overlay:'unbounded'})).status,400);
  assert.equal((await get('state')).overlay,'embers','invalid overlay is atomic');
  await post('diagnostics',{mode:'corners'});
  assert.equal(new Uint8Array(await frame())[0],255,'diagnostics override particles');
  await post('state',{face:'neutral',overlay:'none',autoLook:false,blink:false,
    transitionMs:0,boopBlush:false,autoMood:false});
  time+=5000;
  const beforeBoop=new Uint8Array(await frame());
  await post('boop',{});
  const heartEyes=new Uint8Array(await frame());
  const jawStart=Math.floor(height*10/16)*panelWidth*2*3;
  assert.deepEqual(heartEyes.slice(jawStart),beforeBoop.slice(jawStart),
    'boop keeps the current mouth');
  assert(heartEyes.slice(0,jawStart).some((v,i)=>v!==beforeBoop[i]),'boop changes the eyes');
  time+=2000;
  await frame();
  for(const overlay of ['blush','energy','electric','circuit']){
    assert.equal((await post('state',{overlay,overlayIntensity:100})).status,200);
    const visible=new Uint8Array(await frame());
    await post('state',{overlayIntensity:0});
    const hidden=new Uint8Array(await frame());
    assert(visible.some((v,i)=>v!==hidden[i]),`${overlay} visible and opacity zero hides it`);
  }
  for(const patch of [{moodWeights:[0,0,0,0,0,0,0,0]}, {moodWeights:[1]},
    {moodWeights:[1,1,1,1,1,1,1,101]}, {moodMinSeconds:60,moodMaxSeconds:5},
    {autoMood:'yes'}, {mouthStyle:4}, {overlayIntensity:101}, {boopDurationMs:499},
    {audioMode:3}])
    assert.equal((await post('state',patch)).status,400,JSON.stringify(patch));
  await post('state',{face:'neutral',autoMood:true,moodMinSeconds:5,moodMaxSeconds:5,
    moodWeights:[0,0,0,100,0,0,0,0],moodAvoidRepeat:true,overlay:'none'});
  time+=4999;await frame();
  assert.equal((await get('state')).face,'neutral');
  await post('state',{blackout:true});
  time+=20000;await frame();
  assert.equal((await get('state')).moodRemainingMs,1,'blackout pauses remaining time');
  await post('state',{blackout:false});
  time+=1;await frame();
  assert.equal((await get('state')).face,'sad');
  assert.equal((await get('state')).moodRemainingMs,5000);
  await post('state',{face:'happy'});
  time+=2000;await frame();
  assert.equal((await get('state')).moodRemainingMs,3000,'manual face restarts dwell');
  await post('boop',{});
  time+=500;await frame();
  assert.equal((await get('state')).moodRemainingMs,3000,'boop pauses cycle');
  await post('state',{face:'sculpt'});
  time+=10000;await frame();
  assert.equal((await get('state')).face,'sculpt','editing is not interrupted');
  assert.equal((await get('state')).moodPaused,true);
  await post('save',{});
  const persisted=JSON.parse(store.get('muzzle-motion-simulator-'+kind));
  assert.equal(persisted.state.autoMood,true);
  assert.deepEqual(persisted.state.moodWeights,[0,0,0,100,0,0,0,0]);
  await post('state',{face:'studio',autoMood:false,overlay:'none',boopBlush:false});
  const studioBefore=new Uint8Array(await frame());
  await post('boop',{});
  const studioBoop=new Uint8Array(await frame());
  assert.deepEqual(studioBoop.slice(jawStart),studioBefore.slice(jawStart),
    'heart-eye reaction preserves uploaded Studio mouth');
  assert(studioBoop.slice(0,jawStart).some((v,i)=>v!==studioBefore[i]));
  assert.equal((await window.fetch('/api/studio',{method:'DELETE'})).status,200);
  assert.equal((await get('state')).studioLoaded,false);
  assert.equal((await get('state')).face,'happy');
  assert.equal((await window.fetch('/api/studio')).status,404);
  assert.equal(JSON.parse(store.get('muzzle-motion-simulator-'+kind)).studioProject,null,
    'project removal persists');
}

(async () => {
  await check('ws2812', 16, 16);
  await check('hub75', 64, 32);
  console.log('PASS: WS2812B/HUB75 frames, weighted dwell/pause/manual restart, settings validation, heart-eye boops preserve procedural/Studio mouths, eight overlays and opacity, persistence, Studio removal');
})().catch(error => { console.error(error); process.exitCode = 1; });
