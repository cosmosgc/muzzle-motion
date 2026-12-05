(() => {
  'use strict';
  const model = window.FaceStudioModel;
  const $ = id => document.getElementById(id);
  const storageKey = 'muzzle-motion-face-studio-v1';
  let project;
  try { project=model.validateProject(JSON.parse(localStorage.getItem(storageKey))); }
  catch { project=model.createProject(); }
  let time=0,playing=false,lastTick=0,lastDraw=0,selected=null,drag=null,selectedPixel=null;
  const undo=[],redo=[];
  const canvas=$('pathCanvas'),ctx=canvas.getContext('2d');
  const led=$('ledCanvas'),ledCtx=led.getContext('2d');
  const contour=$('contourCanvas'),contourCtx=contour.getContext('2d');
  const clamp=(v,min,max)=>Math.max(min,Math.min(max,v));
  const layerFor=name=>name==='mouth'?'mouth':'eyes';
  const visible=name=>project.layers[layerFor(name)].enabled;
  const message=text=>{$('status').textContent=text};
  const remember=()=>{try{localStorage.setItem(storageKey,JSON.stringify(project))}
    catch{message('Browser storage unavailable. Download the project JSON to keep your work.')}};
  function saveUndo(){
    undo.push(JSON.stringify(project));
    if(undo.length>40)undo.shift();
    redo.length=0;
  }
  function stop(){playing=false;$('play').textContent='Play'}
  function syncControls(){
    $('duration').value=project.duration;$('fps').value=project.fps;
    $('easing').value=project.easing;$('loop').checked=project.loop;
    $('profile').value=project.profile;
    $('eyeColor').value='#'+project.colors.eye;
    $('mouthColor').value='#'+project.colors.mouth;
    $('eyesEnabled').checked=project.layers.eyes.enabled;
    $('mouthEnabled').checked=project.layers.mouth.enabled;
    syncLayerControls();
    $('scrub').max=String(project.duration-1);
    renderKeyframes();
    render();
  }
  function goTo(ms){
    stop();time=clamp(Math.round(ms),0,project.duration-1);
    selected=null;render();
  }
  function renderKeyframes(){
    $('keyframes').replaceChildren();
    for(const frame of project.keyframes){
      const button=document.createElement('button');
      button.textContent=frame.time+' ms';
      button.dataset.time=frame.time;
      button.onclick=()=>goTo(frame.time);
      $('keyframes').append(button);
    }
    markKeyframes();
  }
  function markKeyframes(){
    for(const button of $('keyframes').children)
      button.classList.toggle('active',Number(button.dataset.time)===Math.round(time));
  }
  function shapePath(context,points,scaleX,scaleY){
    context.beginPath();
    context.moveTo(points[0][0]*scaleX,points[0][1]*scaleY);
    for(let i=1;i<points.length;i++)
      context.lineTo(points[i][0]*scaleX,points[i][1]*scaleY);
    context.closePath();
  }
  function syncLayerControls(){
    for(const option of $('shape').options) option.disabled=!visible(option.value);
    if(!visible($('shape').value)){
      selected=null;
      if(project.layers.eyes.enabled)$('shape').value='leftEye';
      else if(project.layers.mouth.enabled)$('shape').value='mouth';
    }
    $('mirrorEye').disabled=!project.layers.eyes.enabled;
  }
  function drawDesign(shapes){
    const sx=canvas.width/32,sy=canvas.height/16;
    ctx.clearRect(0,0,canvas.width,canvas.height);
    ctx.fillStyle='#050911';ctx.fillRect(0,0,canvas.width,canvas.height);
    if($('grid').checked){
      ctx.beginPath();
      for(let x=0;x<=32;x++){ctx.moveTo(x*sx,0);ctx.lineTo(x*sx,canvas.height)}
      for(let y=0;y<=16;y++){ctx.moveTo(0,y*sy);ctx.lineTo(canvas.width,y*sy)}
      ctx.strokeStyle='#22384a';ctx.lineWidth=1;ctx.stroke();
    }
    if($('onion').checked&&project.keyframes.length>1){
      const before=project.keyframes.filter(frame=>frame.time<time).at(-1)||
        project.keyframes.at(-1);
      const after=project.keyframes.find(frame=>frame.time>time)||
        project.keyframes[0];
      ctx.setLineDash([7,7]);ctx.lineWidth=2;
      for(const frame of [before,after])for(const name of model.names){
        if(!visible(name))continue;
        shapePath(ctx,frame.shapes[name],sx,sy);
        ctx.strokeStyle=frame===before?'#738395':'#a981ba';ctx.stroke();
      }
      ctx.setLineDash([]);
    }
    for(const name of model.names){
      if(!visible(name))continue;
      shapePath(ctx,shapes[name],sx,sy);
      const color=name==='mouth'?project.colors.mouth:project.colors.eye;
      ctx.fillStyle='#'+color+'66';
      ctx.fill();
      ctx.strokeStyle=name===$('shape').value?'#ffffff':'#'+color;
      ctx.lineWidth=name===$('shape').value?3:2;
      ctx.stroke();
    }
    const current=shapes[$('shape').value];
    for(let i=0;visible($('shape').value)&&i<current.length;i++){
      const [x,y]=current[i];
      ctx.beginPath();
      ctx.arc(x*sx,y*sy,i===selected?.index&&selected.name===$('shape').value?8:6,
        0,Math.PI*2);
      ctx.fillStyle=i===selected?.index&&selected.name===$('shape').value?'#fbbf24':'#f8fafc';
      ctx.fill();
      ctx.strokeStyle='#0b1420';ctx.lineWidth=2;ctx.stroke();
    }
    $('pointInfo').textContent=!visible($('shape').value)?
      'Turn on an eyes or mouth layer to edit it.':selected?
      `${selected.name} · point ${selected.index+1} · (${current[selected.index][0].toFixed(2)}, ${current[selected.index][1].toFixed(2)})`:
      'Select a control point or double-click an edge to add one.';
    $('deletePoint').disabled=!selected||!visible($('shape').value)||current.length<=3;
  }
  function outlinePixels(frame){
    const {width:w,height:h,bytes}=frame,lit=new Uint8Array(w*h);
    let count=0,lines=0;
    for(let i=0;i<w*h;i++){
      lit[i]=bytes[i*3]||bytes[i*3+1]||bytes[i*3+2] ? 1:0;
      count+=lit[i];
    }
    const cw=contour.width/w,ch=contour.height/h;
    contourCtx.clearRect(0,0,contour.width,contour.height);
    contourCtx.fillStyle='#050911';
    contourCtx.fillRect(0,0,contour.width,contour.height);
    contourCtx.beginPath();
    contourCtx.strokeStyle='#203646';contourCtx.lineWidth=1;
    for(let x=0;x<=w;x++){contourCtx.moveTo(x*cw,0);contourCtx.lineTo(x*cw,contour.height)}
    for(let y=0;y<=h;y++){contourCtx.moveTo(0,y*ch);contourCtx.lineTo(contour.width,y*ch)}
    contourCtx.stroke();
    contourCtx.beginPath();
    contourCtx.strokeStyle='#fbbf24';contourCtx.lineWidth=Math.max(1,cw*0.1);
    const edge=(x1,y1,x2,y2)=>{
      contourCtx.moveTo(x1*cw,y1*ch);contourCtx.lineTo(x2*cw,y2*ch);lines++;
    };
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const i=y*w+x;
      if(!lit[i])continue;
      if(!y||!lit[i-w])edge(x,y,x+1,y);
      if(x===w-1||!lit[i+1])edge(x+1,y,x+1,y+1);
      if(y===h-1||!lit[i+w])edge(x+1,y+1,x,y+1);
      if(!x||!lit[i-1])edge(x,y+1,x,y);
    }
    contourCtx.stroke();
    $('pathInfo').textContent=`${count} lit pixels · ${lines} outline segments`;
  }
  function drawLED(timeMs){
    const frame=model.raster(project,timeMs),{width:w,height:h,bytes}=frame;
    led.width=contour.width=w*12;
    led.height=contour.height=h*12;
    ledCtx.fillStyle='#050911';ledCtx.fillRect(0,0,led.width,led.height);
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const i=(y*w+x)*3;
      if(bytes[i]||bytes[i+1]||bytes[i+2]){
        ledCtx.fillStyle=`rgb(${bytes[i]},${bytes[i+1]},${bytes[i+2]})`;
        ledCtx.fillRect(x*12,y*12,12,12);
      }
    }
    ledCtx.beginPath();ledCtx.strokeStyle='#213749';ledCtx.lineWidth=0.7;
    for(let x=0;x<=w;x++){ledCtx.moveTo(x*12,0);ledCtx.lineTo(x*12,led.height)}
    for(let y=0;y<=h;y++){ledCtx.moveTo(0,y*12);ledCtx.lineTo(led.width,y*12)}
    ledCtx.stroke();
    if(selectedPixel&&selectedPixel.x<w&&selectedPixel.y<h){
      const {x,y}=selectedPixel,i=(y*w+x)*3;
      ledCtx.strokeStyle='#ffffff';ledCtx.lineWidth=2;
      ledCtx.strokeRect(x*12+1,y*12+1,10,10);
      $('pixelInfo').textContent=`Pixel (${x}, ${y}) · #`+
        [bytes[i],bytes[i+1],bytes[i+2]].map(v=>v.toString(16).padStart(2,'0')).join('');
    }else{
      selectedPixel=null;
      $('pixelInfo').textContent=`${w}×${h} browser raster · tap a pixel for its RGB value.`;
    }
    outlinePixels(frame);
  }
  function render(){
    const shapes=model.sample(project,time);
    drawDesign(shapes);drawLED(time);
    const compatible=project.keyframes.length<=4 &&
      project.keyframes[0].shapes.leftEye.length<=16 &&
      project.keyframes[0].shapes.rightEye.length<=16 &&
      JSON.stringify(project).length<=8192;
    $('deviceCompatibility').textContent=compatible?
      'Device-ready v2 JSON. Download it, then explicitly upload it in the ESP32 controller Studio tab after selecting the matching display profile.':
      'Browser-only until simplified: device upload allows ≤4 keyframes, ≤16 points per eye, ≤32 mouth points and ≤8 KB JSON.';
    $('clock').textContent=Math.round(time)+' ms';
    $('scrub').value=String(Math.round(time));
    markKeyframes();
  }
  function position(event){
    const rect=canvas.getBoundingClientRect();
    return [clamp((event.clientX-rect.left)*32/rect.width,0,32),
      clamp((event.clientY-rect.top)*16/rect.height,0,16)];
  }
  function nearestPoint(x,y,shapes){
    let best=null,distance=0.75*0.75;
    for(const name of model.names){
      if(!visible(name))continue;
      shapes[name].forEach(([px,py],index)=>{
        const d=(px-x)**2+(py-y)**2;
        if(d<distance){distance=d;best={name,index}}
      });
    }
    return best;
  }
  function edgeDistance(px,py,a,b){
    const vx=b[0]-a[0],vy=b[1]-a[1];
    const alpha=clamp(((px-a[0])*vx+(py-a[1])*vy)/(vx*vx+vy*vy||1),0,1);
    return Math.hypot(px-a[0]-alpha*vx,py-a[1]-alpha*vy);
  }
  function pointerPixel(event){
    const rect=event.currentTarget.getBoundingClientRect();
    const [w,h]=model.profileSize(project.profile);
    const x=Math.floor((event.clientX-rect.left)*w/rect.width);
    const y=Math.floor((event.clientY-rect.top)*h/rect.height);
    if(x>=0&&x<w&&y>=0&&y<h){selectedPixel={x,y};render()}
  }
  canvas.addEventListener('pointerdown',event=>{
    if(event.button!==0)return;
    const [x,y]=position(event);
    const shapes=model.sample(project,time);
    selected=nearestPoint(x,y,shapes);
    if(selected){
      stop();
      drag={...selected,moved:false};
      canvas.setPointerCapture(event.pointerId);
      $('shape').value=selected.name;
    }else{
      const chosen=model.names.find(name=>visible(name)&&model.inside(shapes[name],x,y));
      if(chosen)$('shape').value=chosen;
    }
    render();
  });
  canvas.addEventListener('pointermove',event=>{
    if(!drag)return;
    const [x,y]=position(event);
    const p=model.sample(project,time)[drag.name][drag.index];
    if(Math.hypot(x-p[0],y-p[1])<0.04)return;
    if(!drag.moved && !project.keyframes.some(frame=>frame.time===Math.round(time)) &&
        project.keyframes.length>=16){
      message('At most 16 keyframes. Delete one before editing at this time.');return;
    }
    if(!drag.moved){saveUndo();drag.moved=true}
    try{model.movePoint(project,Math.round(time),drag.name,drag.index,x,y);render()}
    catch(e){if(drag.moved){undo.pop();drag.moved=false}message(e.message)}
  });
  function endDrag(){
    if(drag?.moved){renderKeyframes();remember();message('Point moved; animation keyframe updated.')}
    drag=null;
  }
  canvas.addEventListener('pointerup',endDrag);
  canvas.addEventListener('pointercancel',endDrag);
  canvas.addEventListener('dblclick',event=>{
    stop();
    const [x,y]=position(event),shapes=model.sample(project,time);
    let best=null,distance=0.85;
    for(const name of model.names){
      if(!visible(name))continue;
      const points=shapes[name];
      for(let i=0;i<points.length;i++){
        const d=edgeDistance(x,y,points[i],points[(i+1)%points.length]);
        if(d<distance){best={name,index:i};distance=d}
      }
    }
    if(!best){message('Double-click closer to an outline to add a point.');return}
    try{
      saveUndo();
      model.addPoint(project,Math.round(time),best.name,best.index);
      model.movePoint(project,Math.round(time),best.name,best.index+1,x,y);
      selected={name:best.name,index:best.index+1};
      $('shape').value=best.name;
      renderKeyframes();render();remember();message('Point added across all keyframes.');
    }catch(e){undo.pop();message(e.message)}
  });
  for(const c of [led,contour])c.addEventListener('pointerdown',pointerPixel);
  $('shape').onchange=()=>{selected=null;render()};
  $('grid').onchange=$('onion').onchange=render;
  for(const [id,layer] of [['eyesEnabled','eyes'],['mouthEnabled','mouth']])
    $(id).onchange=()=>{
      saveUndo();stop();
      project.layers[layer].enabled=$(id).checked;
      syncLayerControls();render();remember();
      message(`${layer==='eyes'?'Eyes':'Mouth'} layer ${$(id).checked?'shown':'hidden'}.`);
    };
  for(const [id,layer] of [['loadEyes','eyes'],['loadMouth','mouth']])
    $(id).onclick=()=>{
      stop();saveUndo();
      model.loadLayer(project,layer,$('preset').value);
      selected=null;syncControls();remember();
      message(`${layer==='eyes'?'Eyes':'Mouth'} layer loaded from ${$('preset').selectedOptions[0].textContent}.`);
    };
  $('mirrorEye').onclick=()=>{
    stop();saveUndo();
    for(const frame of project.keyframes)
      frame.shapes.rightEye=frame.shapes.leftEye.map(([x,y])=>[32-x,y]).reverse();
    selected=null;render();remember();message('Mirrored left eye across every keyframe.');
  };
  $('deletePoint').onclick=()=>{
    if(!selected)return;
    try{stop();saveUndo();model.removePoint(project,selected.name,selected.index);
      selected=null;render();remember();message('Point removed from every keyframe.')}
    catch(e){undo.pop();message(e.message)}
  };
  $('loadPreset').onclick=()=>{
    if(!confirm('Replace this project with the selected preset? Download your project JSON first if needed.'))return;
    saveUndo();stop();project=model.createProject($('preset').value);
    time=0;selected=null;selectedPixel=null;
    syncControls();remember();message('Preset loaded. Undo is available.');
  };
  for(const [id,key] of [['eyeColor','eye'],['mouthColor','mouth']])
    $(id).onchange=()=>{saveUndo();project.colors[key]=$(id).value.slice(1);render();remember()};
  $('profile').onchange=()=>{
    saveUndo();project.profile=$('profile').value;
    selectedPixel=null;render();remember();
  };
  $('scrub').oninput=()=>goTo(Number($('scrub').value));
  $('play').onclick=()=>{
    if(playing){stop();message('Animation paused.');return}
    if(!project.loop&&time>=project.duration)time=0;
    playing=true;lastTick=0;lastDraw=0;
    $('play').textContent='Pause';message('Animation playing.');
  };
  $('addFrame').onclick=()=>{
    try{stop();saveUndo();model.ensureKeyframe(project,Math.round(time));
      renderKeyframes();render();remember();message('Keyframe added at '+Math.round(time)+' ms.')}
    catch(e){undo.pop();message(e.message)}
  };
  $('deleteFrame').onclick=()=>{
    const i=project.keyframes.findIndex(frame=>frame.time===Math.round(time));
    if(i<=0){message('Select a keyframe after 0 ms to delete it.');return}
    saveUndo();stop();project.keyframes.splice(i,1);
    renderKeyframes();render();remember();message('Keyframe removed.');
  };
  $('duration').onchange=()=>{
    const n=Number($('duration').value);
    const minimum=project.keyframes.at(-1).time+1;
    if(!Number.isInteger(n)||n<Math.max(200,minimum)||n>12000){
      $('duration').value=project.duration;
      message(`Duration must be ${Math.max(200,minimum)}–12000 ms.`);return;
    }
    saveUndo();project.duration=n;time=Math.min(time,n);
    syncControls();remember();
  };
  $('fps').onchange=()=>{
    const n=Number($('fps').value);
    if(!Number.isInteger(n)||n<5||n>60){
      $('fps').value=project.fps;message('FPS must be 5–60.');return;
    }
    saveUndo();project.fps=n;remember();
  };
  $('easing').onchange=()=>{
    saveUndo();project.easing=$('easing').value;render();remember();
  };
  $('loop').onchange=()=>{
    saveUndo();project.loop=$('loop').checked;render();remember();
  };
  function restore(from,to){
    if(!from.length)return;
    stop();to.push(JSON.stringify(project));
    project=model.validateProject(JSON.parse(from.pop()));
    time=Math.min(time,project.duration);selected=null;selectedPixel=null;
    syncControls();remember();
  }
  $('undo').onclick=()=>restore(undo,redo);
  $('redo').onclick=()=>restore(redo,undo);
  document.addEventListener('keydown',event=>{
    if(!(event.ctrlKey||event.metaKey))return;
    const key=event.key.toLowerCase();
    if(key==='z'||key==='y'){
      event.preventDefault();
      if(key==='y'||event.shiftKey)restore(redo,undo);
      else restore(undo,redo);
    }
  });
  function download(content,filename,type){
    const url=URL.createObjectURL(new Blob([content],{type}));
    const a=document.createElement('a');
    a.href=url;a.download=filename;a.click();
    setTimeout(()=>URL.revokeObjectURL(url),1000);
  }
  $('saveProject').onclick=()=>{
    try{download(JSON.stringify(model.validateProject(project),null,2),
      'muzzle-face-project.json','application/json');message('Studio project JSON downloaded.')}
    catch(e){message(e.message)}
  };
  $('openProject').onchange=async event=>{
    const file=event.target.files?.[0];
    if(!file)return;
    try{
      if(file.size>200000)throw Error('Project exceeds 200 KB');
      const loaded=model.validateProject(JSON.parse(await file.text()));
      if(!confirm('Replace your current Studio project? Download a copy first if needed.'))return;
      saveUndo();stop();project=loaded;time=0;selected=null;selectedPixel=null;
      syncControls();remember();message('Project loaded. Undo is available.');
    }catch(e){message('Import rejected: '+e.message)}
    finally{event.target.value=''}
  };
  $('exportCode').onclick=()=>{
    try{
      download(model.generateCpp(project),'muzzle-studio-face.h','text/plain');
      message('C++ renderer downloaded. Integrate it in firmware and rebuild; this does not flash the ESP32.');
    }catch(e){message('Cannot generate C++: '+e.message)}
  };
  function tick(stamp){
    if(playing){
      if(lastTick){
        time+=Math.min(100,stamp-lastTick);
        if(time>=project.duration){
          if(project.loop)time%=project.duration;
          else {time=project.duration;stop()}
        }
      }
      lastTick=stamp;
      if(stamp-lastDraw>=1000/project.fps||!playing){render();lastDraw=stamp}
    }
    requestAnimationFrame(tick);
  }
  syncControls();requestAnimationFrame(tick);
})();
