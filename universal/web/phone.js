'use strict';
const $=id=>document.getElementById(id);
const all=s=>[...document.querySelectorAll(s)];
const text=(id,t)=>{ if($(id).textContent!==String(t)) $(id).textContent=t; };
let page='home', state={}, socket, token='', units='metric', blocked=false;
let retry, beat, lastData=0, notifyTimer, request, requestedAction, requestTime, stopped=false;
let prev, prevAt, trip=0, peak=0, trail=[];
try {
  token=sessionStorage.getItem('universal-once')||localStorage.getItem('universal-key')||'';
  if(localStorage.getItem('vp-unit')==='imperial') units='imperial';
  blocked=localStorage.getItem('vp-locked')==='1';
} catch {}
if(location.hash) history.replaceState(null,'','/');
function toast(t,duration=1650){
  text('toast', t); $('toast').hidden=false;
  clearTimeout(notifyTimer); notifyTimer=setTimeout(()=>$('toast').hidden=true,duration);
}
function show(next){
  if(next!=='home'){stopLaunch();matching=false}
  clearTimeout(notifyTimer);$('toast').hidden=true;
  if(next!=='remote'){panel=null;buildPanel()}
  page=next;
  all('main>section').forEach(section=>section.hidden=section.id!==page);
  $('remote').hidden=page!=='remote';
  document.querySelector('footer').hidden=page==='home';
  document.body.classList.toggle('app',page!=='home');
  window.scrollTo(0,0); update();
}
function navigate(next){
  if(page==='home'&&next!=='home') history.pushState({page:next},'','/');
  else if(next==='home'&&history.state?.page){history.back();return}
  show(next);
}
// Browser Back and the on-screen return buttons use the same path.
// Restore the history entry until the PC acknowledges, so a failed return is retryable.
window.onpopstate=ev=>{
  if(!ev.state?.page&&panel){
    history.pushState({page:'remote'},'','/');returnApps();return;
  }
  show(ev.state?.page||'home');
};
all('[data-page]').forEach(b=>b.onclick=()=>{
  if(b.dataset.page==='home'&&panel){returnApps();return}
  navigate(b.dataset.page);
});
function unit(){return units==='metric'?'km/h':'mph'}
function speed(s){return Math.round(Math.max(0,s)*(units==='metric'?3.6:2.236936))}
function distance(m){
  if(units==='metric')return m<1000?Math.round(m)+' m':(m/1000).toFixed(1)+' km';
  return m<160.94?Math.round(m*3.28084)+' ft':(m/1609.344).toFixed(1)+' mi';
}
const angle=(deg)=>(deg%360+360)%360;
const direction=deg=>['N','NE','E','SE','S','SW','W','NW'][Math.round(angle(deg)/45)%8];
const finite=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
function record(d){
  const t=performance.now();
  if(d.live&&finite(d.pos)){
    const gap=(t-prevAt)/1000;
    let dist=prev?Math.hypot(d.pos[0]-prev[0],d.pos[1]-prev[1]):0;
    if(prev&&(gap>2||dist>Math.max(4,Math.min(190,d.speed+20)*gap*1.6))){
      trail=[];dist=0;
    }
    trip+=dist;
    if(Number.isFinite(d.speed))peak=Math.max(peak,d.speed);
    let tail=trail.at(-1);
    if(!tail||Math.hypot(d.pos[0]-tail[0],d.pos[1]-tail[1])>=2)trail.push(d.pos);
    if(trail.length>700)trail.shift();
    prev=d.pos; prevAt=t;
  } else {prev=null;trail=[]}
}
$('reset').onclick=()=>{peak=trip=0;trail=[];prev=null;update();toast('Trip reset')};
function map(pos,heading,wp,range){
  const c=document.querySelector('canvas').getContext('2d');
  c.setTransform(1,0,0,1,320,320);c.clearRect(-320,-320,640,640);
  c.lineWidth=2;c.strokeStyle='#cabef02a';c.fillStyle='#efe4ff';c.font='500 24px sans-serif';c.textAlign='center';
  for(let i=1;i<=3;i++){c.beginPath();c.arc(0,0,88*i,0,Math.PI*2);c.stroke()}
  c.beginPath();c.moveTo(-265,0);c.lineTo(265,0);c.moveTo(0,-265);c.lineTo(0,265);c.stroke();
  c.fillText('N',0,-282);c.fillText('E',291,9);c.fillText('S',0,300);c.fillText('W',-291,9);
  if(!pos)return;
  const scale=245/Math.max(range,160);
  const x=p=>(p[0]-pos[0])*scale,y=p=>(pos[1]-p[1])*scale;
  c.lineCap='round';c.lineJoin='round';c.lineWidth=6;c.strokeStyle='#83e5ff';
  c.beginPath();for(const p of trail)c.lineTo(x(p),y(p));c.stroke();
  if(wp){
    c.strokeStyle='#ffc894';c.lineWidth=4;c.setLineDash([9,12]);c.beginPath();
    c.moveTo(0,0);c.lineTo(x(wp),y(wp));c.stroke();c.setLineDash([]);
    c.fillStyle='#ffae74';c.beginPath();c.arc(x(wp),y(wp),13,0,Math.PI*2);c.fill();c.stroke();
  }
  c.rotate(heading*Math.PI/180);c.beginPath();c.moveTo(0,-25);c.lineTo(18,18);
  c.lineTo(0,10);c.lineTo(-18,18);c.closePath();c.fillStyle='#e6feff';c.fill();c.strokeStyle='#35355d';c.stroke();
}
function can(cmd) {
  if(state.uiBusy&&!['answer','decline'].includes(cmd))return false;
  if(!state.live||!state.controls||blocked||!state.focus||!finite(state.pos))return false;
  if(['tabLeft','tabRight','extra','options'].includes(cmd)&&!state.menuControls)return false;
  if(cmd==='open')return state.phone===false;
  if(cmd==='answer')return state.call==null||state.call==='ringing';
  if(['accept','decline'].includes(cmd))return true;
  return state.phone===true;
}
// The first ten profiles seed the manual layout. New tiles are never assumed unlocked.
const profiles={
  chat:['WhatUp','chat'],
  phone:['Contacts','phoneIcon'],
  camera:['Camera','camIcon'],
  fitness:['Fitness','feedIcon'],
  photos:['Gallery','albumIcon'],
  snapmatic:['Snapmatic','heartIcon'],
  news:['News','pressIcon'],
  weather:['Weather','weatherIcon'],
  waink:['WAiNK','reminderIcon'],
  settings:['Settings','gameGear'],
  ryde:['RydeMe','rideIcon'],
  buck:['BuckMe','moneyIcon'],
  scooter:['Scooter Bros','scooterIcon'],
  estate:['Vice City Real Estate','estateIcon'],
  other:['App','display']
};
const reminderPanel={type:'reminders',name:'Reminders'};
const defaults=()=>Object.keys(profiles).slice(0,10).map(type=>({type,name:profiles[type][0]}));
let slots=defaults(),remember=false,cursor=0,route=null,panel=null;
let gridAt=0,nextInput=0,unknown=false,matching=false,returning=null;
let panelAt=0,seenApp=false,backUnconfirmed=false;
const gridKey='vp-grid-021';
try{
  // Preserve custom order and edits. The old profile IDs followed the artwork.
  const current=localStorage.getItem(gridKey);
  let saved=JSON.parse(current??localStorage.getItem('vp-slots'));
  if(!current&&Array.isArray(saved)){
    const old={phone:['phone','Phone'],feed:['fitness','Feed'],photos:['photos','Photos'],
      fitness:['snapmatic','Fitness'],reminders:['waink','Reminders']};
    saved=saved.map(s=>{
      if(!Object.hasOwn(old,s.type))return s;
      const [type,original]=old[s.type];
      return {type,name:s.name===original?profiles[type][0]:s.name};
    });
  }
  if(Array.isArray(saved)&&saved.length&&saved.length<=16&&saved.every(s=>Object.hasOwn(profiles,s.type)&&typeof s.name==='string'&&s.name.length<=24)){
    slots=saved;localStorage.setItem(gridKey,JSON.stringify(slots));
  }
  remember=localStorage.getItem('vp-remember')==='1';
}catch{}
// Keep live edits separate so connecting to a different host cannot alter the manual layout.
const liveStore='vp-tiles-v1';
let manual=slots,keys=null,labels={},liveFocus=false;
try{
  $('syncGrid').checked=localStorage.getItem('vp-sync')!=='0';
  const saved=JSON.parse(localStorage.getItem(liveStore));
  if(saved&&typeof saved==='object'&&!Array.isArray(saved))labels=saved;
}catch{}
function liveMode(){return !!(state.gridAvailable||keys)&&$('syncGrid').checked}
function storeLayout(){
  try{
    if(keys){
      keys.forEach((key,i)=>labels[key]={...slots[i]});
      localStorage.setItem(liveStore,JSON.stringify(labels));
    }else{
      manual=slots;localStorage.setItem(gridKey,JSON.stringify(slots));
    }
  }catch{}
}
function detachGrid(){
  liveFocus=false;
  if(!keys)return;
  keys=null;slots=manual;cursor=0;unknown=!!state.phone;matching=false;
  paintIcons();editLayout();
}
function syncSelection(){
  const d=state,t=d.tiles;
  liveFocus=false;
  if(!$('syncGrid').checked||!d.live){detachGrid();return}
  if(d.phone!==true||d.grid!==true||!Array.isArray(t)||!t.length||t.length>16||
     !t.every(k=>typeof k==='string'&&/^[0-9a-f]{16}$/.test(k))||new Set(t).size!==t.length||
     !Number.isInteger(d.selected)||d.selected<0||d.selected>=t.length)return;
  if(!keys||keys.join()!==t.join()){
    const first=!Object.keys(labels).length;
    keys=t.slice();
    slots=keys.map((k,i)=>{
      const s=labels[k]??(first?manual[i]:null);
      return s&&Object.hasOwn(profiles,s.type)&&typeof s.name==='string'&&s.name.length<=24
        ?{type:s.type,name:s.name}:{type:'other',name:'App '+(i+1)};
    });
    storeLayout();paintIcons();editLayout();
    if(route&&route.goal!==null){
      if((route.key&&route.key!==keys[route.goal])||slots[route.goal]?.type!==route.target.type||
          slots[route.goal]?.name!==route.target.name)stopLaunch('App list changed. Tap the app again.');
      else route.key=keys[route.goal];
    }
  }
  liveFocus=true;cursor=d.selected;unknown=false;matching=false;
}
$('syncGrid').onchange=()=>{
  try{localStorage.setItem('vp-sync',$('syncGrid').checked?'1':'0')}catch{}
  syncSelection();update();
};
$('remember').checked=remember;
$('remember').onchange=()=>{
  remember=$('remember').checked;
  try{localStorage.setItem('vp-remember',remember?'1':'0')}catch{}
};
function saveSlots(){
  storeLayout();
  if(!keys){cursor=0;unknown=!!state.phone}
  matching=false;panel=null;paintIcons();editLayout();paintSelection();
}
function editLayout(){
  const root=$('editSlots');root.replaceChildren();
  root.classList.toggle('live',!!keys);
  $('addApp').parentElement.hidden=!!keys;
  text('layoutHelp',keys?'The game supplies positions. Check the names and choose the right controls once for each icon.':'Match the order on your PC. Choose the controls for each position.');
  slots.forEach((s,i)=>{
    const row=document.createElement('div'),select=document.createElement('select'),name=document.createElement('input');
    const label='Position '+(i+1);
    row.className='slot';select.setAttribute('aria-label',label+' controls');
    for(const [k,v] of Object.entries(profiles))select.add(new Option(v[0],k));
    select.value=s.type;select.onchange=()=>{s.type=select.value;s.name=profiles[s.type][0];saveSlots()};
    name.type='text';name.maxLength=24;name.value=s.name;name.setAttribute('aria-label',label+' name');
    name.onchange=()=>{s.name=name.value.trim()||profiles[s.type][0];name.value=s.name;paintIcons();paintSelection();storeLayout()};
    if(keys){row.append(String(i+1),select,name);root.append(row);return}
    function tool(text,label,disabled,f){
      const b=document.createElement('button');b.textContent=text;b.setAttribute('aria-label',label);b.disabled=disabled;
      b.onclick=()=>{f();saveSlots()};return b;
    }
    const move=tool('↑','Move '+label+' up',i===0,()=>{[slots[i-1],slots[i]]=[slots[i],slots[i-1]]});
    const del=tool('×','Remove '+label,slots.length<2,()=>slots.splice(i,1));
    row.append(String(i+1),select,name,move,del);root.append(row);
  });
  $('addApp').disabled=slots.length>=16;
}
$('addApp').onclick=()=>{if(slots.length<16){slots.push({type:'other',name:'App '+(slots.length+1)});saveSlots()}};
$('defaults').onclick=()=>{slots=defaults();saveSlots()};
function align(i){
  if(route||request!=null||!state.phone)return;
  cursor=i;unknown=false;matching=false;paintSelection();
  toast('Matched '+slots[i].name+'. Tap the app you want.');
}
$('match').onclick=()=>{
  if(route||request!=null)return;
  matching=!matching;
  paintSelection();
};
function paintIcons(){
  const root=$('apps');root.replaceChildren();
  slots.forEach((slot,i)=>{
    const b=document.createElement('button');
    b.className='shortcut';b.setAttribute('aria-label',slot.name);b.title=slot.name;
    const glyph=profiles[slot.type][1];
    b.innerHTML='<span class="icon '+slot.type+'"><svg aria-hidden="true"><use href="#'+glyph+'"/></svg></span>';
    b.onclick=()=>matching?align(i):launch(i);
    root.append(b);
  });
}
function paintSelection(){
  if(!slots[cursor])cursor=0;
  const open=state.phone===true;
  [...$('apps').children].forEach((el,i)=>{
    el.classList.toggle('picked',cursor===i&&!unknown&&!matching&&(!liveMode()||liveFocus));
    el.classList.toggle('goal',route?.goal===i);
    el.classList.toggle('unread',liveFocus&&!!(state.unreadTiles&(1<<i)));
    el.disabled=liveFocus&&Number.isInteger(state.enabledTiles)&&!(state.enabledTiles&(1<<i));
  });
  const title=matching?'Match the white ring':unknown?'Check selection':slots[cursor].name;
  text('appName',route?'Opening '+route.target.name+'…':liveMode()&&!liveFocus?(open?'Waiting for app grid':'Apps'):title);
  text('syncHint',matching?'Tap the icon highlighted on your PC':unknown?'Match the PC before opening an app':open?'Different icon on PC?':'');
  text('match',matching?'Cancel':'Match PC');
  $('match').setAttribute('aria-pressed',String(matching));
  $('matching').hidden=!open||!!route||liveMode();
  $('match').disabled=request!=null;
  $('shortcutCancel').hidden=!route;$('openPhone').hidden=!!route;
  $('openPhone').disabled=matching||!can(open?'select':'open');
  $('reminderBar').disabled=matching||!!route||!can(open?'reminders':'open');
  if($('openPhone').dataset.mode!==String(open)){
    $('openPhone').dataset.mode=String(open);
    $('openPhone').innerHTML=open?'<svg><use href="#check"/></svg>OK':'<svg><use href="#display"/></svg>Open phone';
  }
}
function stopLaunch(reason){
  if(!route)return;
  if(route.started&&state.phone!==false&&!liveFocus)unknown=true;
  route=null;paintSelection();
  if(reason)toast(reason,2200);
}
$('shortcutCancel').onclick=()=>stopLaunch('Shortcut cancelled');
$('openPhone').onclick=()=>manualInput(state.phone?'select':'open');
$('reminderBar').onclick=()=>launch(null);
function launch(i){
  if(route||request!=null||matching||returning)return;
  if(state.phone==null||!can(state.phone?'select':'open')){
    toast(!state.live?'Waiting for game':blocked||!state.controls?'Controls unavailable':!state.focus?'Focus the game on your PC':'Phone status unavailable');return;
  }
  if(i!==null&&unknown&&!liveMode()){
    if(state.phone){matching=true;paintSelection()}
    else {manualInput('open');toast('Match the highlighted icon when the phone opens.')}
    return;
  }
  const now=performance.now();
  route={goal:i,target:i===null?reminderPanel:slots[i],begin:now,opened:state.phone,opening:false,started:false,
         live:liveMode(),key:keys?.[i]};
  paintSelection();advance();
}
function nextMove(here,goal){
  const dy=Math.floor(goal/4)-Math.floor(here/4),dx=goal%4-here%4;
  if(dy<0)return ['up',-4];
  if(dx)return dx<0?['left',-1]:['right',1];
  if(dy)return ['down',4];
  return ['select',0];
}
function advance(){
  if(!route)return;
  const now=performance.now();
  if(state.uiBusy&&state.live&&now-route.begin<=10000)return;
  if(!can('accept')||state.call==='ringing'||state.phone==null||document.hidden||page!=='home'||now-route.begin>10000){
    stopLaunch('Shortcut stopped. Check the game.');return;
  }
  if(route.opened&&!state.phone){stopLaunch('Phone closed');return}
  if(request!=null||now<nextInput)return;
  if(!route.opened){
    if(state.phone){route.opened=true;return}
    if(state.opening&&!route.opening)return;
    if(route.opening){
      if(now-route.begin>3600)stopLaunch('The game didn’t open its phone.');
      return;
    }
    route.opening=true;command('open');return;
  }
  // Wait once after bringing up the handset. The HUD is visible during the animation.
  if(now<gridAt)return;
  if(route.goal===null){command('reminders');return}
  // An input acknowledgment alone doesn't prove the game moved its highlight.
  if(liveMode())route.live=true;
  if(route.live){
    if(!liveFocus||(route.expected!=null&&route.expected!==cursor)){
      route.waitSince??=now;
      if(now-route.waitSince>1400)stopLaunch('Selection not confirmed. Check the game.');
      return;
    }
    route.waitSince=null;
    if(Number.isInteger(state.enabledTiles)&&!(state.enabledTiles&(1<<route.goal))){
      stopLaunch('This app is disabled in the game.');return;
    }
  }
  const [cmd,step]=nextMove(cursor,route.goal);
  if(route.live)route.expected=cursor+step;
  const checkGrid=route.live||(!state.gridAvailable&&state.screenFeedback);
  route.step=step;route.started=true;command(cmd==='select'&&checkGrid?'gridSelect':cmd);
}
function stepDone(cmd){
  if(!route||cmd==='open')return;
  if(cmd==='select'||cmd==='gridSelect'||cmd==='reminders'){
    panel=route.target;panelAt=performance.now();seenApp=false;backUnconfirmed=false;
    route=null;paintSelection();buildPanel();navigate('remote');return;
  }
  if(!route.live&&!liveMode())cursor+=route.step;
  paintSelection();
}
function finishReturn(match=false){
  returning=null;panel=null;seenApp=false;backUnconfirmed=false;
  matching=match&&state.phone===true&&!liveMode();
  navigate('home');
}
function returnApps(){
  if(returning||!panel)return;
  if(state.phone===false||onGrid()){finishReturn();return}
  if(!can('back')){toast('Focus the game or use the PC grid shortcut.');return}
  // Never send repeated blind backs. A second one at the grid closes the phone.
  returning={sent:false,begin:performance.now()};
  checkReturn();
}
// A sample belonging to the launch animation may still show the old grid.
function onGrid(){
  return state.phone===true&&(liveMode()?liveFocus:state.grid===true)&&(seenApp||performance.now()-panelAt>=900);
}
function checkReturn(){
  if(!panel)return;
  if(state.grid===false){seenApp=true;backUnconfirmed=false}
  if(state.phone===false||onGrid()){finishReturn();return}
  if(!returning)return;
  if(returning.acked){
    // An input receipt cannot tell a submenu from the app grid. A timeout
    // only unlocks the controls. Keep the panel until the PC confirms home.
    if(performance.now()-returning.acked >= (state.grid===false?480:750)){
      returning=null;
      backUnconfirmed=state.grid==null&&!liveMode();
    }
    return;
  }
  if(!can('back')||document.hidden||performance.now()-returning.begin>2300){
    returning=null;toast('Return stopped. Check the game.');return;
  }
  if(returning.sent||request!=null||performance.now()<nextInput)return;
  returning.sent=true;command('back');
}
$('alreadyHome').onclick=()=>{
  if(request==null&&!returning)finishReturn(!backUnconfirmed);
};
function manualInput(cmd){
  if(route){stopLaunch('Shortcut cancelled');if(cmd!=='answer')return}
  if(request!=null||returning)return;
  if(panel&&cmd==='back'){returnApps();return}
  if(panel)backUnconfirmed=false;
  if(page==='home'&&cmd==='select'&&!unknown){launch(cursor);return}
  if(page==='remote'&&!panel&&['left','right','up','down','select'].includes(cmd))unknown=true;
  if(cmd==='back')matching=false;
  command(cmd);
}
let axes=[0,0,0],motion,aimPointer,zoomPointer;
function cameraAllowed(){
  return page==='remote'&&!document.hidden&&state.lens!=null&&can('photo')&&
    (!panel||panel.type==='camera')&&!returning&&state.grid!==true;
}
function pose(){
  if(socket?.readyState===1&&socket.bufferedAmount<1024)socket.send('cam:'+axes.join(','));
}
function move(){
  if(!cameraAllowed()){stopMotion();return}
  pose();
  if(!motion)motion=setInterval(move,50);
}
function stopMotion(){
  aimPointer=zoomPointer=null;axes=[0,0,0];
  if(motion){clearInterval(motion);motion=null;pose()}
  $('aim').classList.remove('moving');
}
function cameraPanel(open){
  if(!open)stopMotion();
  $('touchCamera').hidden=!open;
  $('lensOpen').setAttribute('aria-expanded',String(open));
  $('lensOpen').querySelector('small').textContent=open?'Close':'Open';
}
$('lensOpen').onclick=()=>cameraPanel($('touchCamera').hidden);
const aim=$('aim');
let startX,startY;
aim.onpointerdown=e=>{
  if(aimPointer!=null||!cameraAllowed())return;
  aimPointer=e.pointerId;aim.setPointerCapture(e.pointerId);
  startX=e.clientX;startY=e.clientY;aim.classList.add('moving');
};
aim.onpointermove=e=>{
  if(e.pointerId!==aimPointer)return;
  const scale=v=>Math.max(-1000,Math.min(1000,Math.round(v*10)));
  axes[0]=scale(e.clientX-startX);axes[1]=scale(e.clientY-startY);move();
};
for(const id of ['zoomIn','zoomOut'])$(id).onpointerdown=e=>{
  if(zoomPointer!=null||!cameraAllowed())return;
  zoomPointer=e.pointerId;$(id).setPointerCapture(e.pointerId);
  axes[2]=id==='zoomIn'?750:-750;move();
};
for(const el of [aim,$('zoomIn'),$('zoomOut')]){
  el.onpointercancel=el.onlostpointercapture=el.onpointerup=e=>{
    if(e.pointerId===aimPointer||e.pointerId===zoomPointer)stopMotion();
  };
  el.oncontextmenu=e=>e.preventDefault();
}
window.addEventListener('blur',stopMotion);
function buildPanel(){
  text('currentApp',panel?.name||'Controls');
  cameraPanel(false);
  $('padPhoto').hidden=!!panel&&panel.type!=='camera';
  $('padReply').hidden=panel?.type!=='chat';
  $('alreadyHome').hidden=!panel;
  $('prompts').hidden=!!panel&&panel.type!=='phone';
}
paintIcons();paintSelection();editLayout();buildPanel();

function update(){
  $('lensOpen').hidden=!cameraAllowed();
  if($('lensOpen').hidden&&!$('touchCamera').hidden)cameraPanel(false);
  paintSelection();
  const s=state,pos=s.live&&finite(s.pos)?s.pos:null,wp=pos&&finite(s.waypoint)?s.waypoint:null;
  const moving=pos?(s.vehicle?'In vehicle':'On foot'):'Waiting for player';
  const hdg=angle(-s.heading||0);
  const range=wp?Math.hypot(wp[0]-pos[0],wp[1]-pos[1]):0;
  const dir=wp?angle(Math.atan2(wp[0]-pos[0],wp[1]-pos[1])*180/Math.PI):hdg;
  const label=wp?distance(range)+' · '+direction(dir):'No waypoint';
  const hud=!s.live||s.phone==null?'Unknown':s.phone?'Open':'Closed';
  $('callBanner').hidden=!s.live||!['ringing','connected'].includes(s.call);
  text('callText',s.call==='connected'?'Call in progress':'In-game call');
  $('answerCall').hidden=s.call!=='ringing';
  $('syncSetting').hidden=!s.gridAvailable&&!keys;
  $('remember').parentElement.hidden=$('manualHelp').hidden=liveMode();
  text('feedback',!s.live?'—':liveFocus?'Live selection':liveMode()?'Waiting for grid':
    s.uiWatch?'Phone connected':s.call!=null?'VISE calls':s.viseHome!=null?'VISE home':'Manual selection');
  const hour=Number(s.time?.slice(0,2));
  text('clock',s.time?(hour%12||12)+s.time.slice(2)+(hour>=12?' pm':' am'):'--:--');text('context',s.live?moving:'Waiting for game');
  text('target',wp?'Waypoint':'Navigate');text('distance',label);
  $('mini').setAttribute('transform','rotate('+(wp?angle(dir-hdg):0)+')');
  for(const id of ['speed','velocity'])text(id,pos?speed(s.speed):'—');
  all('.unit').forEach(u=>u.textContent=unit());
  text('peak',speed(peak)+' '+unit());text('trip',distance(trip));text('travel',moving);
  text('driveTarget',label);
  text('destination',wp?'Waypoint · '+label:'No waypoint');
  text('bearing',!pos?'Waiting for player':wp?'Direct distance · North up':'Set a waypoint on the in-game map.');
  text('position',pos?pos.map(Math.round).join(', '):'—');
  text('heading',pos?Math.round(hdg)%360+'° '+direction(hdg):'—');
  if(page==='navigate')map(pos,hdg,wp,range);
  text('phoneState',s.phone?'Phone open':s.phone===false?'Phone closed':'Phone status unknown');
  const menus=s.phone===true&&s.menuControls===true;
  $('tabBar').hidden=$('menuActions').hidden=!menus;
  $('phoneState').classList.toggle('srOnly',menus);
  text('help',!s.live?'Waiting for the game.':!s.controls?'Read-only session.':blocked?'Controls are off in Options.':
    !s.focus?'Return to the game on your PC.':!pos?'Waiting for player.':s.phone?'Swipe the pad to move. Tap OK to select. Shutter works inside the camera app.':
    s.phone===false?'Open the phone to enable the controls.':'Phone visibility is unavailable. Menu actions are locked.');
  if(s.phone&&can('back')){
    if(returning)text('help','Going back…');
    else if(panel&&backUnconfirmed)text('help','Use Show apps here only if the PC shows its app icons.');
    else if(!menus)text('help','Update Vice Phone on the PC and restart the game for tabs and options.');
    else if(panel)text('help',panel.type==='snapmatic'?'Tap OK to view the selected video or post.':'');
    else text('help','Swipe the pad to move. Tap OK to select.');
  }
  $('help').hidden=!$('help').textContent;
  document.querySelector('footer').hidden=page==='home'||(!!panel&&backUnconfirmed);
  document.querySelector('footer button').disabled=!!returning;
  $('alreadyHome').disabled=!!returning||request!=null;
  $('alreadyHome').hidden=!panel||liveMode();
  text('alreadyHome',backUnconfirmed?'Show apps here':'Match PC grid');
  text('focus',!s.live?'—':s.focus?'Focused':'Background');text('hud',hud);
  $('lock').disabled=!s.controls;$('lock').checked=!!s.controls&&!blocked;
  text('permission',s.controls?'Allow taps on this device to send in-game phone actions.':'Controls are unavailable in this session.');
  for(const mode of ['metric','imperial']){
    $(mode).classList.toggle('chosen',mode===units);
    $(mode).setAttribute('aria-pressed',mode===units?'true':'false');
  }
  all('[data-cmd]').forEach(b=>b.disabled=!!returning||!can(b.dataset.cmd));
}
for(const mode of ['metric','imperial'])$(mode).onclick=()=>{
  units=mode;try{localStorage.setItem('vp-unit',units)}catch{}update()
};
$('lock').onchange=()=>{
  blocked=!$('lock').checked;

  try{localStorage.setItem('vp-locked',blocked?'1':'0')}catch{}update()
};
function command(name){
  if(!can(name)||socket?.readyState!==1||request!=null)return;
  request=-1;requestedAction=name;requestTime=performance.now();nextInput=requestTime+(name==='back'?530:310);socket.send(name);
}
let swipe, suppressUntil=0;
all('[data-cmd]').forEach(b=>b.onclick=()=>{if(performance.now()>suppressUntil)manualInput(b.dataset.cmd)});
const pad=document.querySelector('.pad');
pad.onpointerdown=e=>{swipe=[e.clientX,e.clientY]};
pad.onpointercancel=()=>{swipe=null};
pad.onpointerup=e=>{
  if(!swipe)return;
  const x=e.clientX-swipe[0],y=e.clientY-swipe[1];swipe=null;
  if(Math.max(Math.abs(x),Math.abs(y))<25)return;
  suppressUntil=performance.now()+240;
  manualInput(Math.abs(x)>Math.abs(y)?(x<0?'left':'right'):(y<0?'up':'down'));
};
function message(title,explanation,canRetry=false){
  cameraPanel(false);
  $('pairing').hidden=true;$('newCode').hidden=!canRetry;
  $('message').hidden=false;document.body.classList.add('lost');
  text('reason',title);text('detail',explanation);$('retry').hidden=!canRetry;
  state={};stopLaunch();returning=null;matching=false;request=null;requestedAction=null;backUnconfirmed=false;
  $('callBanner').hidden=true;detachGrid();
  $('status').classList.remove('live');text('status','Offline');
}
function clearKey(){
  token='';
  try{sessionStorage.removeItem('universal-once');localStorage.removeItem('universal-key')}catch{}
}
function pairScreen(detail='Enter the eight digits shown in the game. Press Alt + Home on your PC to show the code.'){
  stopped=true;clearTimeout(retry);clearInterval(beat);socket?.close();
  message('Pair with your PC',detail);
  $('code').value='';$('pairNow').disabled=true;$('pairing').hidden=false;
}
const resetInfo='On your PC press Alt + Shift + Home to forget the previous browser, then Alt + Home to show a new code.';
$('disconnect').onclick=$('newCode').onclick=()=>{clearKey();pairScreen(resetInfo)};
$('code').oninput=()=>{
  const field=$('code');
  field.value=field.value.replace(/[^0-9]/g,'').slice(0,8);
  $('pairNow').disabled=field.value.length!==8;
};
$('code').onkeydown=e=>{if(e.key==='Enter')$('pairNow').click()};
$('pairNow').onclick=()=>{
  const code=$('code').value;
  if(!/^[0-9]{8}$/.test(code))return;
  $('code').blur();$('code').value='';
  connect(($('saveBrowser').checked?'save:':'once:')+code);
};
function receive(payload){
    const d=JSON.parse(payload);lastData=Date.now();
    if(d.updates){
      const changed=d.version!==$('webVersion').textContent;
      $('updateChannel').value=d.channel;
      $('updateChannel').disabled=d.busy;
      $('checkUpdate').disabled=d.busy||d.channel==='off';
      $('reloadUpdate').hidden=!changed;
      text('updateState',changed?'Available on reload · '+d.version:d.status);
      if(changed&&!d.busy)toast('Web update ready · '+d.version);
      return;
    }
    if(d.key){
      clearKey();token=d.key;
      try{
        (d.saved?localStorage:sessionStorage).setItem(d.saved?'universal-key':'universal-once',token);
        text('savedHint',d.saved?'This browser will reconnect when the game starts.':'Paired for this game session.');
      }catch{text('savedHint','Storage is unavailable. Keep this page open.')}
      return;
    }
    if(d.pair===false){
      clearKey();
      pairScreen(({wrong:'Incorrect code. Check the eight digits on your PC.',locked:'Too many tries. Switch off with Alt + Home, then press it again for a new code.',paired:resetInfo,expired:'Pair again using the new code on your PC. If no code is visible, '+resetInfo})[d.reason]||'Enter a new code.');
      return;
    }
    if(d.busy){stopped=true;message('Phone in use','Close the other tab or phone and reconnect.',true);return}
    if('request' in d){
      if(request!==-1)return;
      request=d.request;
      if(request==null){stopLaunch();returning=null;toast('Action unavailable');requestedAction=null}
      return;
    }
    const previous=state;state=d;
    syncSelection();
    if(d.phone===false){
      matching=false;
      if(!remember){cursor=0;unknown=false}
    }
    if(d.phone===false)gridAt=0;
    if(previous.phone===false&&d.phone===true){
      gridAt=performance.now()+3000;
    }
    // A confirmed VISE grid or fresh Enter + R hints beat the animation timer.
    if(d.phone&&d.gridReady&&!previous.gridReady){
      gridAt=Math.min(gridAt,performance.now()+280);
    }
    if(request!=null&&request!==-1&&d.ack===request&&d.result!==0){
      const sent=requestedAction;request=null;requestedAction=null;
      if(d.result!==1){
        stopLaunch();returning=null;toast(d.result===3?'Game declined input':'Action unavailable');
      }else if(route)stepDone(sent);
      else if(returning?.sent&&sent==='back'){
        returning.acked=performance.now();
      }else if(['answer','respond','accept','decline'].includes(sent)){
        const label={answer:'Answer',respond:'Respond',accept:'Accept alert',decline:'Decline'}[sent];
        toast(label+' input sent. Check the game for the result.',2300);
      }else if(sent==='open')toast('Open requested');
    }else if(request!=null&&performance.now()-requestTime>1400){
      request=null;requestedAction=null;stopLaunch();returning=null;toast('No confirmation')
    }
    document.body.classList.remove('lost');$('message').hidden=true;
    text('status',d.connecting?'Connecting':d.preview?'Preview':d.live?'Connected':'Paired');
    $('status').classList.toggle('live',d.live);
    record(d);checkReturn();update();advance();
}
function connect(code){
  clearTimeout(retry);clearInterval(beat);
  if(!code&&!token){pairScreen();return}
  stopped=false;request=null;
  socket?.close();
  message('Connecting','Waiting for your PC…');
  const ws=new WebSocket('ws://'+location.host+'/link');socket=ws;
  ws.onopen=()=>{
    if(ws!==socket||stopped){ws.close();return}
    ws.send(code||'resume:'+token);code=null;lastData=Date.now();
    beat=setInterval(()=>{if(ws.readyState===1)ws.send('ping');if(Date.now()-lastData>6000)ws.close()},3000)
  };
  ws.onmessage=e=>{
    if(ws===socket&&!stopped&&typeof e.data==='string')receive(e.data);
  };
  ws.onclose=()=>{
    if(ws!==socket)return;
    clearInterval(beat);if(stopped)return;
    state={};prev=null;trail=[];update();
    if(!token){pairScreen('Connection lost. Check your Wi-Fi and the code on the PC.');return}
    message('Waiting for your PC','Launch Vice Phone Universal on the same network. This page will reconnect automatically.',true);
    if(!document.hidden)retry=setTimeout(()=>connect(),2500);
  };
}
$('retry').onclick=()=>connect();
function pause(){
  clearTimeout(retry);stopMotion();stopLaunch();returning=null;matching=false;
  socket?.close();
}
function resume(){
  if(!stopped&&(!socket||socket.readyState>=2))connect();
}
document.addEventListener('visibilitychange',()=>document.hidden?pause():resume());
window.addEventListener('pagehide',pause);
window.addEventListener('pageshow',resume);
show(history.state?.page||'home');
connect();

function updateCommand(cmd){
  if(socket?.readyState===1)socket.send('updates:'+cmd);
}
$('updateChannel').onchange=e=>updateCommand(e.target.value);
$('checkUpdate').onclick=()=>updateCommand('check');
$('reloadUpdate').onclick=()=>location.reload();
