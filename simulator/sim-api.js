(() => {
  'use strict';
  const kind = document.currentScript.dataset.kind;
  const panelWidth = kind === 'hub75' ? 64 : 16;
  const height = kind === 'hub75' ? 32 : 16;
  const storageKey = 'muzzle-motion-simulator-' + kind;
  const names = ['happy','neutral','angry','sad','sleepy','surprised','wink','heart','custom','sculpt','studio'];
  const overlayNames=['none','rain','scanline','sparkles','embers','blush','energy','electric','circuit'];
  const expressionFields=['eyeOpen','eyeTilt','eyeWing','jawCurve','jawOpen','jawJag'];
  const defaultSlots=[
    {slot:0,name:'Visor',eyeOpen:90,eyeTilt:0,eyeWing:50,jawCurve:70,jawOpen:0,jawJag:65},
    {slot:1,name:'Sharp',eyeOpen:75,eyeTilt:65,eyeWing:85,jawCurve:-35,jawOpen:0,jawJag:85},
    {slot:2,name:'Soft',eyeOpen:105,eyeTilt:-30,eyeWing:20,jawCurve:60,jawOpen:5,jawJag:35},
    {slot:3,name:'Fangs',eyeOpen:100,eyeTilt:25,eyeWing:65,jawCurve:20,jawOpen:45,jawJag:100}
  ];
  const targets = [
    [.82,1,0,0,0,0,.6,.72], [1,.1,0,0,0,0,0,.95], [.65,-.7,1,0,0,0,0,.05],
    [.75,-1,-.7,0,0,0,.2,.78], [.22,0,0,0,0,0,0,.85], [1.2,0,0,1,0,0,0,1],
    [.9,.8,0,0,1,0,.7,.8], [.85,1,0,0,0,1,.7,.9]
  ];
  const defaults = {
    face:'happy',color:'22d3ee',accent:'f472b6',brightness:20,speed:100,
    blink:true,blackout:false,reactions:true,multicolor:true,antialias:true,mirrorX:true,
    panels:kind==='hub75'?2:1,layout:0,aaMode:1,aaThreshold:0,shader:0,audioMode:0,
    demoLevel:0,sensitivity:100,bassBoost:100,smoothing:72,barPlacement:0,
    expressionSlot:0,eyeOpen:90,eyeTilt:0,eyeWing:50,jawCurve:70,jawOpen:0,jawJag:65,
    autoLook:true,lookX:0,lookY:0,transitionMs:650,
    eyeMood:'follow',mouthMood:'follow',eyeSpeed:100,mouthSpeed:100,
    overlay:'none',overlaySpeed:100,studioLoaded:false,studioCompatible:false,
    overlayIntensity:100,mouthStyle:0,mouthWidth:100,mouthThickness:100,
    boopDurationMs:1500,boopBlush:true,autoMood:false,moodMinSeconds:15,moodMaxSeconds:45,
    moodAvoidRepeat:true,moodWeights:[35,30,4,3,10,5,10,3],
    textActive:false,message:'HELLO!',textSpeed:12,textRepeat:false,diagnostic:'none'
  };
  let saved;
  try { saved=JSON.parse(localStorage.getItem(storageKey)||'null'); } catch { saved=null; }
  let state={...defaults,...(saved?.state||{})};
  // audioMode 3 was the retired A2DP sink, which could reroute phone playback.
  if(state.audioMode===3)state.audioMode=0;
  if(!validCycle(state))for(const k of ['autoMood','moodMinSeconds','moodMaxSeconds','moodAvoidRepeat','moodWeights'])
    state[k]=defaults[k];
  let studioProject=null;
  try{
    if(saved?.studioProject&&window.FaceStudioModel)
      studioProject=window.FaceStudioModel.validateProject(saved.studioProject);
  }catch{}
  state.studioLoaded=!!studioProject;
  state.studioCompatible=!!studioProject &&
    studioProject.profile===(kind==='hub75'?(state.panels===2?'hub128':'hub64'):
      (state.panels===2?'ws32':'ws16'));
  let expressionSlots=Array.isArray(saved?.expressionSlots)&&saved.expressionSlots.length===4?
    saved.expressionSlots:defaultSlots.map(s=>({...s}));
  state.panels=state.panels===2?2:1;
  const count=()=>panelWidth*state.panels*height, width=()=>panelWidth*state.panels;
  let artwork=Array.isArray(saved?.artwork)?saved.artwork.slice(0,count()):[];
  let disabled=new Set(Array.isArray(saved?.disabled)?saved.disabled:[]);
  let simulatedSsid=saved?.ssid||'';
  let pose=targets[0].slice(),mouthPose=targets[0].slice(),gaze=[0,0],gazeTarget=[0,0],head=0;
  let studioEyesClock=0,studioMouthClock=0;
  let rainHeads=Array(128).fill(0).map((_,i)=>-(i*13%25+1)),rainCarry=0;
  let scanRow=0,scanCarry=0,particleCarry=0,particleSeed=1473;
  let overlayClock=0,moodRemaining=0;
  let particles=Array.from({length:12},()=>({x:0,y:0,age:0}));
  let lastTick=performance.now(),blinkAge=1,nextBlink=3,attention=0,now=lastTick;
  let textPosition=width(),boopUntil=0,diagUntil=0,openingUntil=now+1300;
  let bandValues=Array(16).fill(0),externalBands=Array(16).fill(0),externalAt=0;
  let microphone=null, analyser=null, microphoneBytes=null, audioContext=null;
  const originalFetch=window.fetch.bind(window);
  const clamp=(x,lo=0,hi=1)=>Math.max(lo,Math.min(hi,x)),mix=(a,b,t)=>a+(b-a)*t;
  const rgb=s=>[0,2,4].map(i=>parseInt(s.slice(i,i+2),16)||0);
  const blend=(a,b,t)=>a.map((v,i)=>mix(v,b[i],t));
  function particleRandom(){
    particleSeed^=particleSeed<<13;
    particleSeed^=particleSeed>>>17;
    particleSeed^=particleSeed<<5;
    return particleSeed>>>0;
  }
  function spawnParticle(p,staggered){
    p.x=particleRandom()%width();
    p.y=state.overlay==='embers'?
      (staggered?particleRandom()%height:height-1):particleRandom()%height;
    p.age=staggered&&state.overlay==='sparkles'?particleRandom()%9:0;
  }
  function resetOverlay(){
    overlayClock=0;
    if(state.overlay==='rain'){
      rainHeads=rainHeads.map((_,i)=>-(i*13%25+1));
      rainCarry=0;
    }else if(state.overlay==='scanline'){scanRow=scanCarry=0}
    else if(state.overlay==='sparkles'||state.overlay==='embers'){
      particleSeed=1473;particleCarry=0;
      for(const p of particles)spawnParticle(p,true);
    }
  }
  function validCycle(s){
    return typeof s.autoMood==='boolean'&&typeof s.moodAvoidRepeat==='boolean'&&
      Number.isInteger(s.moodMinSeconds)&&Number.isInteger(s.moodMaxSeconds)&&
      s.moodMinSeconds>=5&&s.moodMaxSeconds<=3600&&s.moodMinSeconds<=s.moodMaxSeconds&&
      Array.isArray(s.moodWeights)&&s.moodWeights.length===8&&
      s.moodWeights.every(w=>Number.isInteger(w)&&w>=0&&w<=100)&&s.moodWeights.some(w=>w>0);
  }
  function restartCycle(){
    moodRemaining=1000*(state.moodMinSeconds+
      Math.floor(Math.random()*(state.moodMaxSeconds-state.moodMinSeconds+1)));
  }
  const cyclePaused=()=>state.blackout||state.diagnostic!=='none'||state.textActive||
    now<boopUntil||!names.slice(0,8).includes(state.face);
  function advanceCycle(elapsed){
    if(!state.autoMood||cyclePaused())return;
    moodRemaining-=elapsed;
    if(moodRemaining>0)return;
    const current=names.indexOf(state.face);
    const alternatives=state.moodWeights.some((w,i)=>i!==current&&w>0);
    const weights=state.moodWeights.map((w,i)=>
      state.moodAvoidRepeat&&alternatives&&i===current?0:w);
    let ticket=Math.floor(Math.random()*weights.reduce((a,b)=>a+b,0));
    for(let i=0;i<8;i++){
      if(ticket<weights[i]){state.face=names[i];break}
      ticket-=weights[i];
    }
    restartCycle();
  }
  const activeFace=()=>state.blackout?'blackout':state.diagnostic!=='none'?'diagnostic':
    now<boopUntil?'boop':state.textActive?'text':state.face;
  const stateCopy=()=>({...state,activeFace:activeFace(),moodPaused:cyclePaused(),moodRemainingMs:moodRemaining});
  const persist=()=>localStorage.setItem(storageKey,JSON.stringify({
    state,artwork,disabled:[...disabled],ssid:simulatedSsid,expressionSlots,studioProject
  }));
  const glyphs=[
    [14,17,17,31,17,17,17],[30,17,17,30,17,17,30],[14,17,16,16,16,17,14],
    [30,17,17,17,17,17,30],[31,16,16,30,16,16,31],[31,16,16,30,16,16,16],
    [14,17,16,23,17,17,14],[17,17,17,31,17,17,17],[14,4,4,4,4,4,14],
    [7,2,2,2,2,18,12],[17,18,20,24,20,18,17],[16,16,16,16,16,16,31],
    [17,27,21,21,17,17,17],[17,25,21,19,17,17,17],[14,17,17,17,17,17,14],
    [30,17,17,30,16,16,16],[14,17,17,17,21,18,13],[30,17,17,30,20,18,17],
    [15,16,16,14,1,1,30],[31,4,4,4,4,4,4],[17,17,17,17,17,17,14],
    [17,17,17,17,17,10,4],[17,17,17,21,21,21,10],[17,17,10,4,10,17,17],
    [17,17,10,4,4,4,4],[31,1,2,4,8,16,31],
    [14,17,19,21,25,17,14],[4,12,4,4,4,4,14],[14,17,1,2,4,8,31],
    [30,1,1,14,1,1,30],[2,6,10,18,31,2,2],[31,16,16,30,1,1,30],
    [14,16,16,30,17,17,14],[31,1,2,4,8,8,8],[14,17,17,14,17,17,14],
    [14,17,17,15,1,1,14],
    [14,17,1,2,4,0,4],[4,4,4,4,4,0,4],[0,0,0,0,0,0,4],
    [0,0,4,0,4,0,0],[0,0,0,31,0,0,0],[0,4,4,31,4,4,0],
    [2,4,8,8,8,4,2],[8,4,2,2,2,4,8],[0,0,0,0,4,4,8],
    [1,2,2,4,8,8,16],[0,0,0,0,0,0,31],[4,4,8,0,0,0,0]
  ];
  const glyphRow=(char,y)=>{
    if(y<0||y>=7||char===' ')return 0;
    const c=char.toUpperCase(),letter=c.charCodeAt(0)-65,digit=c.charCodeAt(0)-48;
    if(letter>=0&&letter<26)return glyphs[letter][y];
    if(digit>=0&&digit<10)return glyphs[26+digit][y];
    return glyphs[36+Math.max(0,"?!.:-+(),/_'".indexOf(c))][y];
  };
  const lit=(text,x,y)=>x>=0&&x<text.length*6&&x%6<5&&
    Boolean(glyphRow(text[Math.floor(x/6)],y)&(1<<(4-x%6)));
  const textCoverage=(x,y)=>{
    const source=x-textPosition,ix=Math.floor(source);
    if(!state.aaMode)return lit(state.message,Math.floor(source+.5),y)?1:0;
    return (lit(state.message,ix,y)?1-(source-ix):0)+
      (lit(state.message,ix+1,y)?source-ix:0);
  };
  function sample(x,y,primary,accent,eyesOnly=false){
    const trim=state.multicolor?accent:primary;
    let result=[0,0,0], yy=y-head,shut=blinkAge<.075?clamp(blinkAge/.075):
      clamp(1-(blinkAge-.075)/.16);
    for(let eye=0;eye<2;eye++){
      const cx=eye?24.2:7.8,dx=x-cx-gaze[0]*.65,outward=eye?dx:-dx;
      if(Math.abs(dx)>5.5)continue;
      const open=pose[0]*(1-shut)*(eye?1-pose[4]:1);
      const wing=state.face==='sculpt'?state.eyeWing/100:.5;
      const top=3.5+Math.max(0,-outward)*.24-
        Math.max(0,outward)*(.05+.16*wing+.06*pose[1])+
        pose[2]*(-outward)*.18+gaze[0]*dx*.16+gaze[1]*.35;
      const taper=clamp((5.8-outward)/9.5,.17,1);
      const thickness=.22+2.6*open*taper;
      const wedge=Math.min(1-Math.abs(dx)/5.45,
        (yy-top)/1.5,(top+thickness-yy)/1.5);
      const ovalWidth=3.25-.7*clamp(open-.85),ovalHeight=.10+2*open;
      const ovalY=yy-(5.2-.20*pose[1]+pose[2]*(-outward)*.13+gaze[1]*.35);
      const oval=1-dx*dx/(ovalWidth*ovalWidth)-ovalY*ovalY/(ovalHeight*ovalHeight);
      const ink=state.multicolor?blend(accent,primary,clamp((outward+4.8)/10)):primary;
      const ordinary=mix(wedge,oval,clamp(pose[7]))>0;
      const hx=dx/2.65,hy=-(yy-5.35-gaze[1]*.35)/2.5,a=hx*hx+hy*hy-1;
      const heart=a*a*a-hx*hx*hy*hy*hy<=0;
      const hearts=now<boopUntil?1:pose[5];
      const eyeColor=blend(ordinary?ink:[0,0,0],heart?ink:[0,0,0],hearts);
      result=result.map((v,i)=>v+eyeColor[i]);
    }
    if(eyesOnly)return result;
    const mx=x-16,span=11.3-mouthPose[3]*1.7;
    if(state.mouthStyle!==3){
      const ax=Math.abs(mx/(state.mouthWidth/100));
      if(ax<11.2){
        const corner=clamp((ax-7)/4.2);
        const jag=state.face==='sculpt'?state.jawJag/100:.65;
        const tooth=1-Math.abs(ax%4-2);
        const edge=12.1-mouthPose[1]*corner*1.5+(state.mouthStyle===2?0:tooth*jag*.55);
        const gap=mouthPose[3]*1.9*(1-corner*.65),thickness=.48*state.mouthThickness/100;
        const lip=Math.abs(yy-edge)<thickness,lower=gap>.5&&Math.abs(yy-edge-gap)<thickness;
        const caps=gap>.5&&ax>10.2&&yy>=edge&&yy<=edge+gap;
        const fang=state.mouthStyle===1&&Math.abs(ax-7.7)<.65&&yy>edge&&yy<edge+1.8;
        if(lip||lower||caps||fang)result=state.multicolor?blend(primary,accent,clamp((x-4)/24)):primary;
      }
    }else if(Math.abs(mx)<span){
      const corner=Math.abs(mx)/span;
      const jaw=12.6-mouthPose[1]*(corner-.25)*1.35-gaze[0]*mx*.055;
      const step=Math.floor((x-4)/2.3);
      const jag=state.face==='sculpt'?state.jawJag/100:.65;
      const notch=(step%3===0?1.30:step%3===2?-1:0)*jag;
      const edge=jaw+notch,gap=mouthPose[3]*(1.4+1.4*(1-corner));
      const lip=Math.abs(yy-edge)<.68;
      const fang=step%3===1&&jag>.15&&mouthPose[3]<.65&&Math.abs(yy-edge-1.1)<.52;
      const lower=gap>.4&&corner<.86&&Math.abs(yy-edge-gap)<.55;
      if(lip||fang||lower)
        result=state.multicolor?blend(primary,accent,clamp((x-4)/24)):primary;
    }
    if((x<3.5||x>28.5)&&
       Math.abs(yy-(10.1-(x<16?x-2.5:29.5-x)*.6))<.55)
      result=blend(result,trim,pose[6]*.55);
    return result;
  }
  function tick(){
    now=performance.now();
    const elapsed=now-lastTick,dt=clamp(elapsed/1000,0,.1);lastTick=now;
    if(state.diagnostic!=='none'&&now>diagUntil)state.diagnostic='none';
    advanceCycle(elapsed);
    if(state.blackout||state.diagnostic!=='none')return;
    const index=names.indexOf(state.face),mood=index>=0&&index<8?index:1;
    const target=state.face==='sculpt'?
      [state.eyeOpen/100,state.jawCurve/100,state.eyeTilt/100,state.jawOpen/100,
        0,0,.35,1-state.eyeWing/100]:
      targets[Math.min(7,mood)];
    const eyeTarget=state.eyeMood==='follow'?target:
      targets[Math.max(0,names.indexOf(state.eyeMood))];
    const mouthTarget=state.mouthMood==='follow'?target:
      targets[Math.max(0,names.indexOf(state.mouthMood))];
    const alpha=state.transitionMs===0?1:1-Math.exp(-dt*3000/state.transitionMs);
    for(let i=0;i<8;i++){
      pose[i]=mix(pose[i],eyeTarget[i],alpha);
      mouthPose[i]=mix(mouthPose[i],mouthTarget[i],alpha);
    }
    studioEyesClock+=dt*1000*state.speed*state.eyeSpeed/10000;
    studioMouthClock+=dt*1000*state.speed*state.mouthSpeed/10000;
    if(studioProject?.loop){
      studioEyesClock%=studioProject.duration;
      studioMouthClock%=studioProject.duration;
    }
    const overlayMs=dt*1000*state.overlaySpeed/100;
    if(!state.blackout&&state.diagnostic==='none')overlayClock=(overlayClock+overlayMs)%240000;
    if(!state.blackout&&state.diagnostic==='none'&&state.overlay==='rain'){
      rainCarry+=overlayMs;
      while(rainCarry>=85){
        rainCarry-=85;
        for(let x=0;x<width();x++){
          if(++rainHeads[x]>height+7)rainHeads[x]=-(x*13+Math.floor(now/85)*7)%(height+12)-1;
        }
      }
    }else if(!state.blackout&&state.diagnostic==='none'&&state.overlay==='scanline'){
      scanCarry+=overlayMs;
      while(scanCarry>=55){scanCarry-=55;scanRow=(scanRow+1)%height}
    }else if(!state.blackout&&state.diagnostic==='none'&&
             (state.overlay==='sparkles'||state.overlay==='embers')){
      particleCarry+=overlayMs;
      const step=state.overlay==='sparkles'?65:90;
      while(particleCarry>=step){
        particleCarry-=step;
        for(const p of particles){
          if(state.overlay==='sparkles'){
            if(++p.age>8)spawnParticle(p,false);
          }else if(--p.y<0)spawnParticle(p,false);
          else p.x=clamp(p.x+(particleRandom()%3-1),0,width()-1);
        }
      }
    }
    if(state.autoLook){
      attention-=dt*state.speed/100;
      if(attention<=0){
        attention=.7+Math.random()*3.2;
        gazeTarget=[(Math.random()*2-1)*.7,(Math.random()*2-1)*.6];
      }
    }else gazeTarget=[state.lookX,state.lookY];
    const spring=1-Math.exp(-dt*8*state.speed/100);
    gaze[0]=mix(gaze[0],gazeTarget[0],spring);
    gaze[1]=mix(gaze[1],gazeTarget[1],spring);
    head=state.autoLook?Math.sin(now/900)*.15:0;
    blinkAge=Math.min(1,blinkAge+dt*state.speed/100);
    nextBlink-=dt*state.speed/100;
    if(state.blink&&nextBlink<=0){blinkAge=0;nextBlink=2.8+Math.random()*4}
    if(state.diagnostic!=='none'&&now>diagUntil)state.diagnostic='none';
    if(state.textActive&&!state.blackout&&state.diagnostic==='none'&&now>=boopUntil){
      textPosition-=dt*state.textSpeed;
      if(textPosition<-state.message.length*6){
        if(state.textRepeat)textPosition=width();
        else state.textActive=false;
      }
    }
  }
  function effect(c,x,y){
    const strength=Math.max(...c)/255;
    if(state.shader===1&&strength>.005){
      let hue=(x/32+y/32+now/2500)%1;
      return [clamp(Math.abs(hue*6-3)-1),clamp(2-Math.abs(hue*6-2)),
        clamp(2-Math.abs(hue*6-4))].map(v=>v*255*strength);
    }
    if(state.shader===2){
      const noise=((x*1664525+y*1013904223+Math.floor(now/110)*69069)>>>0);
      if(noise%157===0)return [255*strength,255*strength,255*strength];
      if(noise%19===0)return blend(c,[c[2],c[0],c[1]],.75);
    }
    if(state.shader===3)return c.map(v=>v*(.75-.25*Math.sin(now/290+x*.38)));
    return c;
  }
  function visorOverlay(mode,x,y){
    const side=x<16?x:32-x,phase=Math.floor(overlayClock/12)%200;
    const pulse=phase<100?phase:200-phase;
    if(mode==='blush'){
      if(y<8.2||y>10.7)return null;
      const slant=side+(y-9.4)*.45;
      if([4.3,6.1,7.9].some(v=>Math.abs(slant-v)<.38))return [[255,65,130],110+pulse];
    }else if(mode==='energy'){
      if(side<1.4&&y>2&&y<14){
        const packet=(Math.floor(y*2)+Math.floor(overlayClock/75))%24;
        return [[45,210,255],packet<5?210:45+Math.floor(pulse/2)];
      }
      if((y<1.1||y>14.9)&&side>2&&side<13)return [[80,110,255],55+pulse];
    }else if(mode==='electric'){
      if(y<2||y>13)return null;
      const step=Math.floor(y-2),tick=Math.floor(overlayClock/160);
      const bolt=1.6+((step*17+tick*13)%4)*.65;
      if(Math.abs(side-bolt)<.5)return [[170,210,255],110+(tick%3)*45];
      if(step===5&&side>bolt&&side<bolt+2.5&&Math.abs(y-7.5)<.4)return [[85,110,255],120];
    }else if(mode==='circuit'){
      const track=(Math.abs(y-1.5)<.3&&side>3&&side<13)||
        (Math.abs(side-3)<.55&&y>=1.5&&y<=8)||(Math.abs(y-8)<.55&&side>=1&&side<=3)||
        (Math.abs(side-1)<.55&&y>=8&&y<=14)||(Math.abs(y-14)<.55&&side>=1&&side<11);
      const node=3+Math.floor(overlayClock/80)%10;
      const pad=(Math.abs(side-node)<.65&&Math.abs(y-1.5)<.65)||
        (Math.abs(side-(12-node))<.65&&Math.abs(y-14)<.65);
      if(pad)return [[155,255,205],230];
      if(track)return [[30,185,120],95];
    }
    return null;
  }
  function bandLevels(){
    if(state.audioMode===0){bandValues.fill(0);return}
    if(state.audioMode===4&&analyser){
      analyser.getByteFrequencyData(microphoneBytes);
      for(let b=0;b<16;b++){
        const start=Math.max(1,Math.floor(Math.pow(microphoneBytes.length,b/16)));
        const end=Math.max(start+1,Math.floor(Math.pow(microphoneBytes.length,(b+1)/16)));
        let peak=0;
        for(let i=start;i<end&&i<microphoneBytes.length;i++)peak=Math.max(peak,microphoneBytes[i]);
        externalBands[b]=Math.floor(peak*100/255);
      }
      externalAt=now;
    }
    for(let b=0;b<16;b++){
      let level=0;
      if(state.audioMode===1)level=state.demoLevel*(16-b)/16;
      else if(state.audioMode===4&&now-externalAt<500)level=externalBands[b];
      else if(state.audioMode===2)
        level=(Math.sin(now/260+b*.9)+1)*16+(Math.sin(now/670-b*.5)+1)*18;
      const weight=b<8?state.bassBoost+(100-state.bassBoost)*b/8:100;
      level=Math.min(100,Math.floor(level*state.sensitivity*weight/10000));
      bandValues[b]=Math.max(level,Math.floor(bandValues[b]*state.smoothing/100));
    }
  }
  function frame(){
    tick();bandLevels();
    const w=width(),n=count(),bytes=new Uint8Array(n*3);
    const primary=rgb(state.color),accent=rgb(state.accent);
    const model=window.FaceStudioModel,studioActive=!!studioProject&&state.face==='studio';
    const samples=studioActive?1:state.aaMode?3:1;
    const eyeShapes=studioActive?model.sample(studioProject,studioEyesClock):null;
    const mouthShapes=studioActive?model.sample(studioProject,studioMouthClock):null;
    const studioEye=studioActive?rgb(studioProject.colors.eye):null;
    const studioMouth=studioActive?rgb(studioProject.colors.mouth):null;
    const deposits=new Map();
    if(!state.blackout&&state.diagnostic==='none'&&
       (state.overlay==='sparkles'||state.overlay==='embers')){
      const sparkle=state.overlay==='sparkles';
      const paint=(x,y,color,alpha)=>{
        if(x<0||x>=w||y<0||y>=height||!alpha)return;
        const i=y*w+x;
        if(!deposits.has(i))deposits.set(i,[]);
        deposits.get(i).push([color,alpha/255]);
      };
      for(const p of particles){
        const alpha=sparkle?(p.age<=4?p.age*55:(8-p.age)*55):
          70+Math.floor(150*p.y/height);
        paint(p.x,p.y,sparkle?[255,220,255]:[255,100,18],alpha);
        if(alpha>80)for(const [dx,dy] of [[-1,0],[1,0],[0,-1],[0,1]])
          paint(p.x+dx,p.y+dy,sparkle?[130,55,220]:[180,35,0],Math.floor(alpha/5));
      }
    }
    for(let y=0;y<height;y++)for(let x=0;x<w;x++){
      const i=y*w+x;
      let c=[0,0,0];
      if(!state.blackout){
        if(state.diagnostic!=='none'){
          if(state.diagnostic==='corners'){
            if(x===0&&y===0)c=[255,0,0];
            if(x===w-1&&y===0)c=[0,255,0];
            if(x===0&&y===height-1)c=[0,0,255];
            if(x===w-1&&y===height-1)c=[255,255,255];
          }else if(state.diagnostic==='chase'){
            if(i===Math.floor(now/150)%n)c=[255,0,0];
          }else if(state.diagnostic==='rgb'){
            c=[[255,0,0],[0,255,0],[0,0,255]][Math.floor(now/750)%3];
          }
        }else if(now<boopUntil||state.face!=='custom'){
          for(let sy=0;sy<samples;sy++)for(let sx=0;sx<samples;sx++){
            let visorX=(x+(sx+.5)/samples)*(state.panels===1&&state.layout?16:32)/w+
              (state.panels===1&&state.layout===2?16:0);
            const visorY=(y+(sy+.5)/samples)*16/height;
            let p;
            if(studioActive){
              p=[0,0,0];
              if(now<boopUntil)p=sample(visorX,visorY,primary,accent,true);
              else if(studioProject.layers.eyes.enabled&&
                (model.inside(eyeShapes.leftEye,visorX,visorY)||
                 model.inside(eyeShapes.rightEye,visorX,visorY)))p=studioEye;
              if(studioProject.layers.mouth.enabled&&
                 model.inside(mouthShapes.mouth,visorX,visorY))p=studioMouth;
            }else p=sample(visorX,visorY,primary,accent);
            c=c.map((v,k)=>v+p[k]/(samples*samples));
          }
          if(state.aaMode&&Math.max(...c)/255<=state.aaThreshold/100)c=[0,0,0];
          else if(state.aaMode===2){
            const cov=Math.max(...c)/255;
            if(cov)c=c.map(v=>v/cov);
          }
          c=effect(c,x,y);
        }else c=rgb(artwork[i]||'000000');
        if(state.overlay==='rain'&&state.diagnostic==='none'){
          const trail=rainHeads[x]-y;
          if(trail>=0&&trail<=6){
            const alpha=(trail===0?230:140-trail*20)/255;
            c=blend(c,trail===0?[170,255,190]:[0,190,75],alpha*state.overlayIntensity/100);
          }
        }
        if(state.overlay==='scanline'&&state.diagnostic==='none'){
          const trail=(scanRow-y+height)%height;
          const alpha=trail===0?190:trail===1?100:trail===2?40:0;
          if(alpha)c=blend(c,[60,180,255],alpha/255*state.overlayIntensity/100);
        }
        for(const [color,alpha] of deposits.get(i)||[])c=blend(c,color,alpha*state.overlayIntensity/100);
        if(state.diagnostic==='none'){
          const px=(x+.5)*(state.panels===1&&state.layout?16:32)/w+
            (state.panels===1&&state.layout===2?16:0),py=(y+.5)*16/height;
          const ink=visorOverlay(state.overlay,px,py);
          if(ink)c=blend(c,ink[0],ink[1]/255*
            (state.overlay==='blush'&&now<boopUntil&&state.boopBlush?1:state.overlayIntensity/100));
          if(now<boopUntil&&state.boopBlush&&state.overlay!=='blush'){
            const blush=visorOverlay('blush',px,py);
            if(blush)c=blend(c,blush[0],blush[1]/255);
          }
        }
        if(state.textActive&&state.diagnostic==='none'&&now>=boopUntil){
          const coverage=textCoverage(x,y-Math.floor((height-7)/2));
          if(coverage>0)c=blend(c,effect(state.multicolor?
            blend(primary,accent,x/(w-1)):primary,x,y),coverage);
        }
        if(state.audioMode&&state.diagnostic==='none'){
          const bar=Math.ceil(bandValues[Math.floor(x*16/w)]*(height/2)/100);
          const fromBottom=height-1-y,fromTop=y;
          if((state.barPlacement!==1&&fromBottom<bar)||
             (state.barPlacement!==0&&fromTop<bar)){
            const distance=state.barPlacement===1?fromTop:
              state.barPlacement===0?fromBottom:Math.min(fromTop,fromBottom);
            c=distance<4?[30,220,240]:[255,80,140];
          }
        }
        if(now<openingUntil&&state.diagnostic==='none'){
          const progress=clamp(1-(openingUntil-now)/1300);
          if(Math.abs(x+.5-w/2)>progress*w/2||Math.abs(y+.5-height/2)>progress*height/2)c=[0,0,0];
        }
      }
      if(disabled.has(i)&&!state.blackout&&state.diagnostic==='none')c=[0,0,0];
      for(let channel=0;channel<3;channel++)bytes[i*3+channel]=clamp(Math.round(c[channel]),0,255);
    }
    return bytes;
  }
  const reply=(payload,code=200,binary=false)=>new Response(binary?payload:
    typeof payload==='string'?payload:JSON.stringify(payload),{status:code,headers:{
      'Content-Type':binary?'application/octet-stream':typeof payload==='string'?
        'text/plain':'application/json','Cache-Control':'no-store'
    }});
  const failure=(message,code=400)=>reply(message,code);
  async function simulatedFetch(input,options={}){
    const path=typeof input==='string'?input:input.url;
    if(!path.startsWith('/api/'))return originalFetch(input,options);
    const route=path.slice(5),post=options.method==='POST';
    let payload;
    try{payload=post?JSON.parse(options.body):undefined}catch{return failure('Invalid JSON')}
    switch(route){
      case 'capabilities':return reply({width:width(),height,
        driver:kind==='hub75'?'hub75 (browser preview)':'ws2812b (browser preview)',
        panelWidth,maxPanels:2,sensorPin:-1,expressions:names,frameFormat:'rgb888',
         audioBands:16,renderer:'procedural-2d',studioVersion:2,
         studioMaxFrames:4,studioMaxEyePoints:16,studioMaxMouthPoints:32});
      case 'state':
        if(post){
          if(!payload||Array.isArray(payload)||typeof payload!=='object')return failure('Invalid state');
          if(payload.panels!==undefined&&![1,2].includes(payload.panels))return failure('Invalid panels');
          if(payload.face!==undefined&&!names.includes(payload.face))return failure('Invalid face');
          if(payload.face==='studio'&&(!studioProject||
             studioProject.profile!==(kind==='hub75'?
               (state.panels===2?'hub128':'hub64'):(state.panels===2?'ws32':'ws16'))||
             payload.panels!==undefined&&payload.panels!==state.panels))
            return failure('Upload a Studio project for the current display profile first');
          if(payload.audioMode!==undefined&&(payload.audioMode<0||payload.audioMode>4||payload.audioMode===3))
            return failure('Bluetooth audio input has been removed; BLE is controls only');
          if(['eyeMood','mouthMood'].some(key=>payload[key]!==undefined&&
             payload[key]!=='follow'&&!names.slice(0,8).includes(payload[key]))||
             payload.overlay!==undefined&&
               !overlayNames.includes(payload.overlay))
            return failure('Invalid face layer or overlay');
          const ranges={sensitivity:[25,300],bassBoost:[0,200],smoothing:[0,95],
            barPlacement:[0,2],expressionSlot:[0,3],eyeOpen:[10,140],
            eyeTilt:[-100,100],eyeWing:[0,100],jawCurve:[-100,100],
            jawOpen:[0,100],jawJag:[0,100],eyeSpeed:[25,300],
             mouthSpeed:[25,300],overlaySpeed:[25,300],overlayIntensity:[0,100],
             mouthStyle:[0,3],mouthWidth:[65,120],mouthThickness:[50,150],boopDurationMs:[500,5000],
             moodMinSeconds:[5,3600],moodMaxSeconds:[5,3600]};
          if(Object.entries(ranges).some(([k,[lo,hi]])=>payload[k]!==undefined&&
             (!Number.isInteger(payload[k])||payload[k]<lo||payload[k]>hi)))
             return failure('Invalid audio or expression setting');
          for(const key of ['autoMood','moodAvoidRepeat','boopBlush'])
            if(payload[key]!==undefined&&typeof payload[key]!=='boolean')return failure('Expected boolean');
          if(!validCycle({...state,...payload}))return failure('Invalid mood cycle settings or weights');
          const resized=payload.panels!==undefined&&payload.panels!==state.panels;
          const changedOverlay=payload.overlay!==undefined&&payload.overlay!==state.overlay;
          const changedCycle=['face','autoMood','moodMinSeconds','moodMaxSeconds','moodWeights','moodAvoidRepeat']
            .some(k=>payload[k]!==undefined);
          if(payload.expressionSlot!==undefined&&payload.expressionSlot!==state.expressionSlot)
            Object.assign(state,Object.fromEntries(expressionFields.map(k=>
              [k,expressionSlots[payload.expressionSlot][k]])));
          if(payload.face==='studio'&&state.face!=='studio')studioEyesClock=studioMouthClock=0;
          Object.assign(state,payload);
          state.studioLoaded=!!studioProject;
          state.studioCompatible=!!studioProject &&
            studioProject.profile===(kind==='hub75'?(state.panels===2?'hub128':'hub64'):
              (state.panels===2?'ws32':'ws16'));
          if(payload.face!==undefined){state.textActive=false;state.diagnostic='none';boopUntil=0}
          if(resized){textPosition=width();artwork.length=count();disabled=new Set([...disabled].filter(i=>i<count()))}
          if(resized||changedOverlay)resetOverlay();
          if(changedCycle){restartCycle();lastTick=performance.now()}
          if(state.blackout||!state.reactions)boopUntil=0;
        }
        return reply(stateCopy());
      case 'studio':
        if(options.method==='DELETE'){
          studioProject=null;state.studioLoaded=state.studioCompatible=false;
          if(state.face==='studio'){state.face='happy';restartCycle()}
          studioEyesClock=studioMouthClock=0;
          persist();return reply(stateCopy());
        }
        if(post){
          const expected=kind==='hub75'?(width()===128?'hub128':'hub64'):
            (width()===32?'ws32':'ws16');
          try{
            if(!window.FaceStudioModel||options.body.length>8192||
               payload?.version!==2||payload.profile!==expected||
               payload.keyframes?.length>4||
               payload.keyframes?.some(f=>f.shapes.leftEye.length>16||
                 f.shapes.rightEye.length>16||f.shapes.mouth.length>32))
              return failure('Invalid Studio v2 project or display profile');
            studioProject=window.FaceStudioModel.validateProject(payload);
          }catch{return failure('Invalid Studio project')}
          state.studioLoaded=state.studioCompatible=true;
          studioEyesClock=studioMouthClock=0;
          persist();
        }
        return studioProject?reply(studioProject):failure('No Studio project uploaded',404);
      case 'status':return reply({ip:'browser simulation',fps:30,renderMs:0,
         uptimeMs:Math.floor(now),freeHeap:0,clients:1,sensorActive:false,
         minFreeHeap:0,studioLoaded:!!studioProject,
        audioLevel:Math.max(...bandValues)/100,phoneMicActive:!!microphone});
      case 'network':
        if(post){
          if(payload?.forget)simulatedSsid='';
          else if(typeof payload?.ssid==='string')simulatedSsid=payload.ssid;
          else return failure('Invalid simulator network');
        }
        return reply({ssid:simulatedSsid,mode:simulatedSsid?'station':'hotspot',
          ip:'browser simulation',hotspot:'simulator (no radio)',bluetooth:'simulated'});
      case 'frame':return reply(frame(),200,true);
      case 'custom':
        if(post){
          if(!Array.isArray(payload)||payload.length!==count()||
            !payload.every(c=>typeof c==='string'&&/^[0-9a-f]{6}$/i.test(c)))
            return failure('Expected one RGB color per pixel');
          artwork=payload.slice();state.face='custom';state.textActive=false;
        }
        return reply(Array.from({length:count()},(_,i)=>artwork[i]||'000000'));
      case 'expressions':
        if(post){
          const ranges={eyeOpen:[10,140],eyeTilt:[-100,100],eyeWing:[0,100],
            jawCurve:[-100,100],jawOpen:[0,100],jawJag:[0,100]};
          if(!payload||!Number.isInteger(payload.slot)||payload.slot<0||payload.slot>3||
             typeof payload.name!=='string'||!payload.name.match(/^[\x20-\x7e]{1,16}$/)||
             Object.entries(ranges).some(([k,[lo,hi]])=>!Number.isInteger(payload[k])||
               payload[k]<lo||payload[k]>hi))return failure('Invalid expression preset');
          expressionSlots[payload.slot]={slot:payload.slot,name:payload.name,
            ...Object.fromEntries(expressionFields.map(k=>[k,payload[k]]))};
          if(payload.slot===state.expressionSlot)
            Object.assign(state,Object.fromEntries(expressionFields.map(k=>[k,payload[k]])));
          persist();
        }
        return reply({slots:expressionSlots.map(s=>({...s}))});
      case 'disabled':
        if(post){
          if(!Array.isArray(payload)||!payload.every(i=>Number.isInteger(i)&&i>=0&&i<count()))
            return failure('Invalid pixel indices');
          disabled=new Set(payload);
          persist();
        }
        return reply([...disabled]);
      case 'save':persist();return reply('Saved in this browser');
      case 'blink':blinkAge=0;return reply(stateCopy());
      case 'boop':
        now=performance.now();
        if(state.reactions&&!state.blackout&&state.diagnostic==='none'){
          boopUntil=now+state.boopDurationMs;
        }
        return reply(stateCopy());
      case 'startup':openingUntil=performance.now()+1300;return reply(stateCopy());
      case 'diagnostics':
        if(!['none','corners','chase','rgb'].includes(payload?.mode))return failure('Invalid diagnostic');
        state.diagnostic=payload.mode;diagUntil=performance.now()+10000;
        return reply(stateCopy());
      case 'text':
        if(typeof payload?.message==='string')state.message=payload.message;
        if(payload?.speed!==undefined)state.textSpeed=payload.speed;
        if(payload?.repeat!==undefined)state.textRepeat=payload.repeat;
        state.textActive=payload?.active!==false;
        if(state.textActive){textPosition=width();boopUntil=0;state.diagnostic='none'}
        return reply(stateCopy());
      case 'audio':
        if(!Array.isArray(payload)||payload.length!==16||!payload.every(v=>
          Number.isInteger(v)&&v>=0&&v<=100))return failure('Invalid audio bands');
        externalBands=payload.slice();externalAt=performance.now();
        return reply({ok:true});
      default:return failure('No such simulated endpoint',404);
    }
  }
  window.fetch=simulatedFetch;
  resetOverlay();restartCycle();
  window.muzzleSimulator={kind,get frame(){return frame()},get state(){return stateCopy()}};
  document.addEventListener('DOMContentLoaded',()=>{
    const panelOptions=document.getElementById('panels').options;
    panelOptions[0].textContent=kind==='hub75'?'One 64×32 panel':'One 16×16 panel';
    panelOptions[1].textContent=kind==='hub75'?'Two 64×32 panels (128×32)':'Two 16×16 panels (32×16)';
    // Never encourage typing a real Wi-Fi password into a browser-only preview.
    document.getElementById('networkPassword').disabled=true;
    document.getElementById('networkPassword').placeholder='Unavailable in simulator';
    document.getElementById('networkConnect').disabled=true;
    document.getElementById('networkSsid').disabled=true;
    document.getElementById('networkForget').disabled=true;
    const section=document.querySelector('[data-panel="effects"]');
    if(!section)return;
    const hint=document.createElement('p');
    hint.className='hint';
    hint.textContent='Simulation: analog and Bluetooth sources use generated test bands, not hardware audio.';
    section.append(hint);
    if(!navigator.mediaDevices?.getUserMedia)return;
    const button=document.createElement('button');
    button.textContent='Use this computer’s microphone in simulator';
    button.onclick=async()=>{
      if(microphone){
        microphone.getTracks().forEach(t=>t.stop());microphone=null;
        audioContext?.close();audioContext=null;analyser=null;
        button.textContent='Use this computer’s microphone in simulator';
        return;
      }
      try{
        microphone=await navigator.mediaDevices.getUserMedia({audio:true});
        audioContext=new AudioContext();
        analyser=audioContext.createAnalyser();analyser.fftSize=512;
        audioContext.createMediaStreamSource(microphone).connect(analyser);
        microphoneBytes=new Uint8Array(analyser.frequencyBinCount);
        state.audioMode=4;
        document.getElementById('audioMode').value='4';
        button.textContent='Stop simulator microphone';
      }catch(e){hint.textContent='Microphone unavailable: '+e.message}
    };
    section.append(button);
  });
})();
