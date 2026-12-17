// Run with: node test/dashboard.cjs (no dependencies or ESP32 required).
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '../data/index.html'), 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];
// <output> is labelable too: an implicit label binds to it before the slider.
for(const [,attributes,body] of html.matchAll(/<label([^>]*)>([\s\S]*?)<\/label>/g)){
  const slider=body.match(/<input id="([^"]+)" type="range"/);
  if(slider)assert(attributes.includes(`for="${slider[1]}"`),`accessible slider label: ${slider[1]}`);
}
assert.match(html, /<aside class="live-panel"[\s\S]*?id="preview"[\s\S]*?<\/aside>/,
  'live face stays outside the tab panels');
assert.match(html, /\.live-panel\{grid-column:2;grid-row:1;position:sticky;top:12px/,
  'desktop preview remains visible while scrolling');
assert.match(html, /grid-template-columns:minmax\(0,1fr\) 208px/,
  'desktop preview uses a narrow side column');
assert.match(html, /\.controller-content\{grid-column:1;grid-row:1/);
assert.match(html, /\.live-panel\{grid-column:2;grid-row:1/,
  'the live face occupies the narrow right column, not the main content column');
assert.match(html, /<section data-panel="face" role="tabpanel">[\s\S]*?id="repairPanel"[\s\S]*?<\/section>/,
  'repair controls live in the Face tab, not above every tab');
assert.match(html, /@media\(max-width:900px\)\{[\s\S]*?\.live-panel\{top:0;z-index:3/,
  'small screens keep a compact sticky preview');
const studioModel=require('../studio/model.js');
const elements = new Map(), all = [], calls = [], timers = [];
function element(attributes = '') {
  const attrs = Object.fromEntries([...attributes.matchAll(/([\w-]+)="([^"]*)"/g)].map(m => [m[1], m[2]]));
  const classes = new Set();
  const context = {
    colors: [], fillStyle: '', clearRect(){}, beginPath(){}, moveTo(){}, lineTo(){}, stroke(){},
    fillRect(){ this.colors.push(this.fillStyle); }
  };
  const el = {
    value: attrs.value || '', width: Number(attrs.width)||0,height:Number(attrs.height)||0,
    checked: false, hidden:attrs.hidden!==undefined, dataset: {}, textContent: '', children: [],
    classList: { toggle(name, on){ if(on) classes.add(name); else classes.delete(name); } },
    getContext(){ return context; },
    setAttribute(){}, append(child){ this.children.push(child); },
    replaceChildren(){ this.children=[]; },
    addEventListener(name, fn){ this['on'+name]=fn; },
    getBoundingClientRect(){ return {left:0,top:0,width:256,height:256}; },
    setPointerCapture(){}, click(){}, context
  };
  for(const [key,value] of Object.entries(attrs))
    if(key.startsWith('data-'))el.dataset[key.slice(5)]=value;
  if(attrs.id) elements.set(attrs.id, el);
  all.push(el);
  return el;
}
for(const tag of html.matchAll(/<(?:input|button|canvas|div|p|span|small|output|select|section|textarea)\b([^>]*)>/g))element(tag[1]);
const document = {
  hidden: false, activeElement: null,
  getElementById(id){ assert(elements.has(id), `Missing element ${id}`); return elements.get(id); },
  querySelectorAll(selector){
    const key=selector.match(/^\[data-([\w-]+)\]$/)?.[1];
    assert(key, `Unexpected selector ${selector}`);
    return all.filter(el=>el.dataset[key]!==undefined);
  },
  createElement(){ return element(); }
};
const state = {
  face:'happy',activeFace:'happy',color:'22d3ee',accent:'f472b6',brightness:20,speed:100,
  transitionMs:650,antialias:true,multicolor:true,mirrorX:true,autoLook:true,lookX:0,lookY:0,
  blink:true,blackout:false,reactions:true,textActive:false,message:'HELLO!',textSpeed:12,textRepeat:false,
  panels:1,layout:0,aaMode:1,aaThreshold:0,shader:0,audioMode:0,demoLevel:0,
  sensitivity:100,bassBoost:100,smoothing:72,barPlacement:0,expressionSlot:0,
  eyeOpen:90,eyeTilt:0,eyeWing:50,jawCurve:70,jawOpen:0,jawJag:65,
  eyeMood:'follow',mouthMood:'follow',eyeSpeed:100,mouthSpeed:100,
  overlay:'none',overlaySpeed:100,studioLoaded:false,studioCompatible:false,
  overlayIntensity:100,mouthStyle:0,mouthWidth:100,mouthThickness:100,boopDurationMs:1500,
  boopBlush:true,autoMood:false,moodMinSeconds:15,moodMaxSeconds:45,moodAvoidRepeat:true,
  moodWeights:[35,30,4,3,10,5,10,3],moodRemainingMs:15000,moodPaused:false
};
let failMask = false, failCustomOnce = false, frameSize = 768;
let custom = Array(256).fill('ff0000'), masked = [];
let expressionSlots=Array.from({length:4},(_,slot)=>({
  slot,name:'Preset '+(slot+1),eyeOpen:90,eyeTilt:0,eyeWing:50,jawCurve:70,jawOpen:0,jawJag:65
}));
const downloaded=[];
let network={ssid:'',mode:'hotspot',hotspot:'Protogen-ABCD',ip:'192.168.4.1',bluetooth:'off'};
const sandbox = vm.createContext({
  document, console, Uint8Array, AbortController, TextEncoder, Blob,
  URL:{createObjectURL(blob){downloaded.push(blob);return 'blob:test'},revokeObjectURL(){}},
  confirm(){return true},
  setTimeout(fn){ timers.push(fn); return timers.length; }, clearTimeout(){}, setInterval(){},
  fetch: async(url,options={})=>{
    const endpoint=url.split('/').pop(),body=options.body===undefined?undefined:JSON.parse(options.body);
    calls.push({endpoint,body});
    if(endpoint==='disabled'&&body&&failMask)
      return {ok:false,text:async()=> 'Storage failed'};
    if(endpoint==='custom'&&body&&failCustomOnce){
      failCustomOnce=false;
      return {ok:false,text:async()=> 'Storage failed'};
    }
    let data;
    if(endpoint==='capabilities') data={width:16*state.panels,height:16,panelWidth:16,driver:'ws2812b',sensorPin:-1,studioVersion:2,studioMaxFrames:4,studioMaxEyePoints:16,studioMaxMouthPoints:32,expressions:['happy','neutral','custom','sculpt','studio']};
    else if(endpoint==='state'){
      if(body?.expressionSlot!==undefined&&body.expressionSlot!==state.expressionSlot)
        Object.assign(state,expressionSlots[body.expressionSlot]);
      if(body){
        const {message,textSpeed,textRepeat,textActive,...settings}=body;
        Object.assign(state,settings);
        if(body.aaMode!==undefined)state.antialias=body.aaMode!==0;
        else if(body.antialias!==undefined)state.aaMode=body.antialias?1:0;
        if(body.face!==undefined)state.textActive=false;
      }
      data={...state};
    }else if(endpoint==='status')data={ip:'192.168.4.1',uptimeMs:3000,freeHeap:150000,clients:1,sensorActive:false,fps:30,renderMs:3};
    else if(endpoint==='network'){
      if(body?.forget)network={...network,ssid:'',mode:'hotspot'};
      else if(body)network={...network,ssid:body.ssid,mode:'connecting'};
      data={...network};
    }
    else if(endpoint==='custom'){
      if(body){custom=body;state.face='custom'}
      data=custom.length===256*state.panels?custom:Array(256*state.panels).fill('000000');
    }
    else if(endpoint==='disabled'){if(body)masked=body;data=masked}
    else if(endpoint==='expressions'){
      if(body)expressionSlots[body.slot]=body;
      data={slots:expressionSlots};
    }
    else if(endpoint==='studio'){
      if(options.method==='DELETE'){
        state.studioLoaded=state.studioCompatible=false;data={...state};
      }else{
        if(body)state.studioLoaded=state.studioCompatible=true;
        data=body??studioModel.createProject();
      }
    }
    else if(endpoint==='text'){
      if(body.message!==undefined)state.message=body.message;
      if(body.speed!==undefined)state.textSpeed=body.speed;
      if(body.repeat!==undefined)state.textRepeat=body.repeat;
      state.textActive=body.active;
      state.activeFace=body.active?'text':state.face;
      data={...state};
    }else if(endpoint==='blink'||endpoint==='startup'||endpoint==='boop')data={...state};
    else if(endpoint==='save')data='Saved';
    else if(endpoint!=='frame')throw Error(`Unexpected endpoint ${endpoint}`);
    return {ok:true,json:async()=>data,text:async()=>data,
      arrayBuffer:async()=>new Uint8Array(frameSize).fill(7).buffer};
  }
});
vm.runInContext(script,sandbox);
const el=id=>elements.get(id);
const run=code=>vm.runInContext(code,sandbox);
const flush=async()=>{for(let i=0;i<15;i++)await new Promise(resolve=>setImmediate(resolve));};
(async()=>{
  await flush();
  assert.equal(run('ready'),true);
  assert.equal(el('faces').children.length,5);
  assert.equal(document.querySelectorAll('[data-tab]').length,7);
  el('autoMood').checked=true;el('autoMood').onchange();await run('queue');
  assert.equal(state.autoMood,true);
  assert.match(el('moodTimer').textContent,/Next in 15s/);
  el('weight7').value='1';el('weight7').oninput();await run('refresh()');
  assert.equal(el('weight7').value,'1','refresh preserves weight drafts');
  el('moodMinSeconds').value='10';el('moodMinSeconds').oninput();
  el('moodMaxSeconds').value='20';el('moodMaxSeconds').oninput();
  el('applyMoodCycle').onclick();await run('queue');
  assert.equal(state.moodWeights[7],1);
  assert.equal(state.moodMinSeconds,10);
  assert.equal(state.moodMaxSeconds,20);
  for(let i=0;i<8;i++)el('weight'+i).value='0';
  const beforeBadCycle=calls.length;
  el('applyMoodCycle').onclick();await run('queue');
  assert.equal(calls.length,beforeBadCycle,'invalid weights never sent');
  el('moodsCalm').onclick();await run('queue');
  assert.equal(state.moodWeights[1],55);assert.equal(state.moodWeights[2],0);
  el('mouthStyle').value='1';el('mouthStyle').onchange();await run('queue');
  el('mouthWidth').value='85';el('mouthWidth').onchange();await run('queue');
  el('overlayIntensity').value='60';el('overlayIntensity').onchange();await run('queue');
  assert.equal(state.mouthStyle,1);assert.equal(state.mouthWidth,85);assert.equal(state.overlayIntensity,60);
  for(const mode of ['blush','energy','electric','circuit']){
    el('overlay').value=mode;el('overlay').onchange();await run('queue');assert.equal(state.overlay,mode);
  }
  el('boopFace').onclick();await run('queue');
  assert(calls.some(c=>c.endpoint==='boop'));
  el('openStudio').onclick();
  assert.equal(document.querySelectorAll('[data-panel]').find(p=>p.dataset.panel==='studio').hidden,false);
  assert.equal(document.querySelectorAll('[data-panel]').find(p=>p.dataset.panel==='face').hidden,true);
  el('previewExpression').onclick();await run('queue');
  assert.equal(state.face,'sculpt');
  document.querySelectorAll('[data-tab]').find(b=>b.dataset.tab==='network').onclick();
  assert.equal(document.querySelectorAll('[data-panel]').find(p=>p.dataset.panel==='network').hidden,false);
  assert.equal(document.querySelectorAll('[data-panel]').find(p=>p.dataset.panel==='face').hidden,true);
  el('networkSsid').value='My LAN';el('networkPassword').value='secretPass';
  el('networkConnect').onclick();await run('queue');
  assert.deepEqual(calls.filter(c=>c.endpoint==='network'&&c.body).at(-1).body,{ssid:'My LAN',password:'secretPass'});
  assert.equal(el('networkPassword').value,'');
  el('networkForget').onclick();await run('queue');
  assert.equal(calls.filter(c=>c.endpoint==='network'&&c.body).at(-1).body.forget,true);
  // Polling does not erase a typed text draft.
  el('message').value='MY DRAFT';
  await run('refresh()');
  assert.equal(el('message').value,'MY DRAFT');
  el('textSpeed').value='17';el('textRepeat').checked=false;
  el('textStart').onclick();await run('queue');
  assert.deepEqual(calls.filter(c=>c.endpoint==='text').at(-1).body,{
    message:'MY DRAFT',speed:17,repeat:false,active:true
  });
  assert.match(el('textStatus').textContent,/running/);
  el('textStop').onclick();await run('queue');
  assert.equal(state.textActive,false);
  let count=calls.length;
  el('message').value='🐾';el('textStart').onclick();await flush();
  assert.equal(calls.length,count);assert.match(el('textStatus').textContent,/ASCII/);
  document.querySelectorAll('[data-x]')[0].onclick();await run('queue');
  assert.equal(state.autoLook,false);assert.equal(state.lookX,-1);assert.equal(state.lookY,-1);
  document.querySelectorAll('[data-primary]')[1].onclick();await run('queue');
  assert.equal(state.color,'fbbf24');assert.equal(state.accent,'ef4444');
  el('antialias').checked=false;el('antialias').onchange();await run('queue');
  assert.equal(state.antialias,false);
  el('shader').value='1';el('shader').onchange();await run('queue');
  assert.equal(state.shader,1);
  el('aaMode').value='2';el('aaMode').onchange();await run('queue');
  assert.equal(state.aaMode,2);
  el('audioMode').value='1';el('audioMode').onchange();await run('queue');
  assert.equal(state.audioMode,1);
  assert.equal([...el('audioMode').children].some(option=>option.value==='3'),false,
    'A2DP playback routing mode has been removed');
  el('audioMode').value='4';el('audioMode').onchange();await run('queue');
  assert.equal(state.audioMode,4);
  el('startup').onclick();await run('queue');
  assert(calls.some(c=>c.endpoint==='startup'));
  el('eyeMood').value='angry';el('eyeMood').onchange();await run('queue');
  assert.equal(state.eyeMood,'angry');
  el('mouthMood').value='happy';el('mouthMood').onchange();await run('queue');
  assert.equal(state.mouthMood,'happy');
  el('overlay').value='rain';el('overlay').onchange();await run('queue');
  assert.equal(state.overlay,'rain');
  for(const mode of ['scanline','sparkles','embers']){
    el('overlay').value=mode;el('overlay').onchange();await run('queue');
    assert.equal(state.overlay,mode);
  }
  el('overlaySpeed').value='175';el('overlaySpeed').onchange();await run('queue');
  assert.equal(state.overlaySpeed,175);

  // Device pixels, not the unsent red artwork, are used in preview.
  el('openStudio').onclick();
  await run('previewLoop()');
  assert.equal(el('preview').context.colors.at(-1),'rgb(7,7,7)');
  assert.equal(el('studioPreview').context.colors.at(-1),'rgb(7,7,7)');
  assert.match(el('pathSummary').textContent,/256 \/ 256 lit pixels · 64 boundary lines/);
  assert.match(el('pathLines').value,/y=00: x=0\.\.15/);
  const traced=run('(()=>{const frame=new Uint8Array(4*3*3);'+
    'frame[(1*4+1)*3]=255;frame[(1*4+2)*3]=255;'+
    'return traceLedPaths(frame,4,3)})()');
  assert.equal(traced.active,2);
  assert.equal(traced.segments.length,6,'two adjacent lit pixels share no interior boundary');
  assert.equal(traced.runs[1][0].start,1);
  assert.equal(traced.runs[1][0].end,2);
  const hubPaths=run('traceLedPaths(new Uint8Array(128*32*3).fill(1),128,32)');
  assert.equal(hubPaths.active,4096);
  assert.equal(hubPaths.segments.length,320,'HUB75-sized frame outlines its outer boundary');
  assert.equal(hubPaths.runs[31][0].end,127);
  el('pathPreview').onpointerdown({clientX:20,clientY:20});
  assert.match(el('pixelDetail').textContent,/LED \(1, 1\): #070707 · lit row path x=0\.\.15/);
  frameSize=5;await run('previewLoop()');
  assert.match(el('previewStatus').textContent,/Frame size mismatch/);
  assert.match(el('pathSummary').textContent,/Path preview disconnected: Frame size mismatch/);
  frameSize=768;
  // Mask writes roll back on errors and cannot race with a second tap.
  el('maskMode').onclick();failMask=true;
  const tap={clientX:20,clientY:20,preventDefault(){}};
  el('preview').onpointerdown(tap);
  el('preview').onpointerdown(tap);
  await run('queue');
  assert.equal(run('disabled.size'),0);assert.match(el('maskStatus').textContent,/Save failed/);
  failMask=false;el('preview').onpointerdown(tap);await run('queue');
  assert.equal(run('disabled.has(17)'),true);
  el('panels').value='2';el('panels').onchange();await run('queue');await flush();
  assert.equal(state.panels,2);
  assert.equal(run('dimensions.width'),32);
  assert.equal(el('preview').width,512);
  assert.equal(el('pathPreview').width,512);
  const deviceProject=studioModel.createProject();
  const contents=JSON.stringify(deviceProject);
  el('studioFile').files=[{size:contents.length,text:async()=>contents}];
  const faceBefore=state.face;
  el('uploadStudio').onclick();await run('queue');
  assert.equal(calls.filter(c=>c.endpoint==='studio'&&c.body).length,1);
  assert.equal(state.face,faceBefore,'upload does not activate without explicit selection');
  assert.equal(state.studioLoaded,true);
  el('showStudio').onclick();await run('queue');
  assert.equal(state.face,'studio');
  const badProject={...deviceProject,keyframes:deviceProject.keyframes.concat(
    Array.from({length:3},(_,i)=>({...deviceProject.keyframes[0],time:1000+i*100})))};
  assert.throws(()=>run(`validateStudioUpload(${JSON.stringify(badProject)},capabilitiesInfo)`),
    /Invalid Studio|keyframe/);
  assert.equal(run('pixels.length'),512);
  el('expressionSlot').value='1';el('expressionSlot').onchange();await run('queue');
  assert.equal(state.expressionSlot,1);
  el('eyeWing').value='90';el('eyeWing').onchange();await run('queue');
  assert.equal(state.face,'sculpt');assert.equal(state.eyeWing,90);
  el('expressionName').value='Kite';
  el('saveExpression').onclick();await run('queue');
  assert.equal(expressionSlots[1].name,'Kite');
  el('expressionName').value='Moon Face';el('expressionName').oninput();
  await run('refresh()');
  assert.equal(el('expressionName').value,'Moon Face','polling preserves the draft expression name');
  el('eyeWing').value='82';el('eyeWing').onchange();await run('queue');
  el('jawCurve').value='-35';el('jawCurve').onchange();await run('queue');
  const beforeCode=calls.length;
  el('generateFaceCode').onclick();
  const generated=el('faceCode').value;
  assert.match(generated,/Studio_Moon_FacePose\[ParameterCount\]/);
  assert.match(generated,/0\.18f\s+\/\/ EyeRoundness/);
  assert.match(generated,/-0\.35f,\s+\/\/ Smile/);
  assert.match(generated,/Studio_Moon_FaceWing = 0\.82f/);
  assert.match(generated,/Studio_Moon_FacePrimary = 0xfbbf24u/);
  assert.equal(calls.length,beforeCode,'code generation is local, not a firmware upload');
  el('downloadFaceCode').onclick();
  assert.equal(await downloaded.at(-1).text(),generated);
  assert.match(el('codeStatus').textContent,/does not flash/);
  el('expressionName').value='';el('generateFaceCode').onclick();
  assert.match(el('codeStatus').textContent,/expression name/);
  assert.equal(calls.length,beforeCode);
  el('expressionName').value='Moon Face';
  el('sensitivity').value='140';el('sensitivity').onchange();await run('queue');
  el('bassBoost').value='175';el('bassBoost').onchange();await run('queue');
  el('barPlacement').value='2';el('barPlacement').onchange();await run('queue');
  assert.equal(state.sensitivity,140);assert.equal(state.bassBoost,175);
  assert.equal(state.barPlacement,2);
  el('setupNext').onclick();el('setupRun').onclick();await run('queue');
  assert(calls.some(c=>c.endpoint==='diagnostics'&&c.body?.mode==='corners'));
  el('setupNext').onclick();el('setupRun').onclick();await run('queue');
  assert(calls.some(c=>c.endpoint==='diagnostics'&&c.body?.mode==='chase'));
  el('setupStop').onclick();await run('queue');
  assert.equal(calls.filter(c=>c.endpoint==='diagnostics').at(-1).body.mode,'none');
  // Backups contain no Wi-Fi password, and invalid data never reaches the device.
  const backup=await run('captureBackup()');
  assert.equal(backup.artwork.length,512);
  assert.equal(backup.state.moodWeights[1],55);
  assert.equal(backup.state.mouthWidth,85);
  assert.equal(backup.state.overlayIntensity,60);
  assert.equal(backup.studio.version,2);
  sandbox.legacyBackup=JSON.parse(JSON.stringify(backup));
  for(const key of ['autoMood','moodWeights','moodMinSeconds','moodMaxSeconds','moodAvoidRepeat','mouthWidth'])
    delete sandbox.legacyBackup.state[key];
  assert.equal(run('validateBackup(legacyBackup,capabilitiesInfo).state.autoMood'),false);
  assert.equal(JSON.stringify(backup).includes('secretPass'),false);
  const beforeInvalid=calls.length;
  assert.throws(()=>run('validateBackup({version:1,profile:\"ws2812b\"},capabilitiesInfo)'));
  sandbox.badBackup={...backup,profile:'hub75'};
  assert.throws(()=>run('validateBackup(badBackup,capabilitiesInfo)'),/profile/);
  assert.equal(calls.length,beforeInvalid);
  el('backupExport').onclick();await run('queue');
  assert.match(await downloaded.at(-1).text(),/\"version\":1/);
  const savedBackup=JSON.parse(JSON.stringify(backup));
  savedBackup.state.color='00ff00';
  savedBackup.state.message='RESTORED';
  savedBackup.state.textSpeed=23;
  savedBackup.state.textRepeat=true;
  savedBackup.state.antialias=false;
  savedBackup.state.aaMode=0;
  savedBackup.artwork[4]='123456';
  savedBackup.disabled=[5];
  el('backupImport').files=[{size:JSON.stringify(savedBackup).length,text:async()=>JSON.stringify(savedBackup)}];
  el('backupImport').onchange();await run('queue');
  assert.equal(state.color,'00ff00');
  assert.equal(state.message,'RESTORED');
  assert.equal(state.textSpeed,23);
  assert.equal(state.textRepeat,true);
  assert.equal(state.antialias,false);
  assert.equal(custom[4],'123456');
  assert.deepEqual(masked,[5]);
  assert.equal(el('backupStatus').textContent.includes('restored'),true);
  const prior=JSON.parse(JSON.stringify(await run('captureBackup()')));
  failCustomOnce=true;
  sandbox.oldBackup=backup;sandbox.priorBackup=prior;
  await assert.rejects(run('applyBackup(oldBackup).catch(async e=>{await applyBackup(priorBackup);throw e})'),/Storage failed/);
  assert.equal(state.color,prior.state.color);
  assert.equal(custom[4],prior.artwork[4]);
  assert.deepEqual(masked,prior.disabled);
  const legacyFace=Array(512).fill('654321');
  el('faceImport').files=[{size:JSON.stringify(legacyFace).length,text:async()=>JSON.stringify(legacyFace)}];
  const beforeFaceImport=calls.length;
  el('faceImport').onchange();await run('queue');
  assert.equal(run('pixels[4]'),'654321');
  assert.equal(calls.length,beforeFaceImport,'legacy drawing import is local until sent');
  sandbox.croppedBackup=JSON.parse(JSON.stringify(backup));
  sandbox.croppedBackup.state.face='happy';
  sandbox.croppedBackup.studio.profile='ws16';
  run('validateBackup(croppedBackup,capabilitiesInfo)');
  const beforeCropped=calls.length;
  await run('applyBackup(croppedBackup)');
  const restoreCalls=calls.slice(beforeCropped);
  const uploadIndex=restoreCalls.findIndex(c=>c.endpoint==='studio'&&c.body?.profile==='ws16');
  assert(restoreCalls.slice(0,uploadIndex).some(c=>c.endpoint==='state'&&c.body?.panels===1),
    'restore switches to the original Studio profile before uploading');
  assert(restoreCalls.slice(uploadIndex+1).some(c=>c.endpoint==='state'&&c.body?.panels===2),
    'restore returns to the requested panel count');
  sandbox.noStudioBackup=JSON.parse(JSON.stringify(backup));
  sandbox.noStudioBackup.studio=null;sandbox.noStudioBackup.state.face='happy';
  await run('applyBackup(noStudioBackup)');
  assert.equal(state.studioLoaded,false,'restoring a backup without a project removes the old upload');
  console.log('PASS: mood drafts/weights, overlays, mouth controls, Studio preview, backup/rollback/profile switching/removal, audio, setup, mask recovery');
})().catch(e=>{console.error(e);process.exitCode=1;});
