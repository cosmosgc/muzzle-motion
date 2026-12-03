// Run with: node test/dashboard.cjs (no dependencies or ESP32 required).
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '../data/index.html'), 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];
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
for(const tag of html.matchAll(/<(?:input|button|canvas|div|p|span|small|output|select|section)\b([^>]*)>/g))element(tag[1]);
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
  transitionMs:650,antialias:true,multicolor:true,autoLook:true,lookX:0,lookY:0,
  blink:true,blackout:false,reactions:true,textActive:false,message:'HELLO!',textSpeed:12,textRepeat:false,
  panels:1,layout:0,aaMode:1,aaThreshold:0,shader:0,audioMode:0,demoLevel:0
};
let failMask = false, frameSize = 768;
let network={ssid:'',mode:'hotspot',hotspot:'Protogen-ABCD',ip:'192.168.4.1',bluetooth:'off'};
const sandbox = vm.createContext({
  document, console, Uint8Array, AbortController, TextEncoder,
  setTimeout(fn){ timers.push(fn); return timers.length; }, clearTimeout(){}, setInterval(){},
  fetch: async(url,options={})=>{
    const endpoint=url.split('/').pop(),body=options.body===undefined?undefined:JSON.parse(options.body);
    calls.push({endpoint,body});
    if(endpoint==='disabled'&&body&&failMask)
      return {ok:false,text:async()=> 'Storage failed'};
    let data;
    if(endpoint==='capabilities') data={width:16*state.panels,height:16,driver:'ws2812b',sensorPin:-1,expressions:['happy','neutral','custom']};
    else if(endpoint==='state'){
      if(body)Object.assign(state,body);
      data={...state};
    }else if(endpoint==='status')data={ip:'192.168.4.1',uptimeMs:3000,freeHeap:150000,clients:1,sensorActive:false,fps:30,renderMs:3};
    else if(endpoint==='network'){
      if(body?.forget)network={...network,ssid:'',mode:'hotspot'};
      else if(body)network={...network,ssid:body.ssid,mode:'connecting'};
      data={...network};
    }
    else if(endpoint==='custom')data=Array(256*state.panels).fill('ff0000');
    else if(endpoint==='disabled')data=body||[];
    else if(endpoint==='text'){
      state.textActive=body.active;
      state.activeFace=body.active?'text':state.face;
      data={...state};
    }else if(endpoint==='blink'||endpoint==='startup')data={...state};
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
  assert.equal(el('faces').children.length,3);
  assert.equal(document.querySelectorAll('[data-tab]').length,6);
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
  el('audioMode').value='3';el('audioMode').onchange();await run('queue');
  assert.equal(state.audioMode,3);
  el('audioMode').value='4';el('audioMode').onchange();await run('queue');
  assert.equal(state.audioMode,4);
  el('startup').onclick();await run('queue');
  assert(calls.some(c=>c.endpoint==='startup'));

  // Device pixels, not the unsent red artwork, are used in preview.
  await run('previewLoop()');
  assert.equal(el('preview').context.colors.at(-1),'rgb(7,7,7)');
  frameSize=5;await run('previewLoop()');
  assert.match(el('previewStatus').textContent,/Frame size mismatch/);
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
  assert.equal(run('pixels.length'),512);
  console.log('PASS: tab navigation, network credentials/forget, audio controls, text, gaze, preview, mask recovery');
})().catch(e=>{console.error(e);process.exitCode=1;});
