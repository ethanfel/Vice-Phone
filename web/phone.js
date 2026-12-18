'use strict';
const $=id=>document.getElementById(id);
const all=s=>[...document.querySelectorAll(s)];
const text=(id,t)=>{ if($(id).textContent!==String(t)) $(id).textContent=t; };
let page='home', state={}, socket, token=location.hash.slice(1), units='metric', blocked=false;
let retry, beat, lastData=0, notifyTimer, request, requestedAction, requestTime, stopped=false;
let prev, prevAt, trip=0, peak=0, trail=[];
try {
  if(token) sessionStorage.setItem('vp-link',token);
  else token=sessionStorage.getItem('vp-link');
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
  if(next!=='remote'){panel=null;trackingRemote=false;buildPanel()}
  page=next;
  all('main>section').forEach(section=>section.hidden=section.id!==page);
  $('remote').hidden=page!=='remote';
  document.querySelector('footer').hidden=page==='home';
  document.body.classList.toggle('app',page!=='home');
  window.scrollTo(0,0); update();
}
function navigate(next){
  // Android routes system Back through vpBack. Commit the destination
  // synchronously before removing a native reader from above the WebView.
  if(window.ViceAndroid?.readerHome){
    history.replaceState(next==='home'?null:{page:next},'','/');
    show(next);return;
  }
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
// The low half of each live tile key is the game's label hash. It stays
// with the icon when an unlock or a character switch changes the order.
const tileProfiles=new Map([
  ['26aeb1e5','chat'],['b4af4fad','phone'],['4dba207f','camera'],
  ['33ca3f19','fitness'],['82ee0db3','photos'],['34b5a344','snapmatic'],
  ['50f26d82','news'],['6d09e55d','weather'],['037d2f90','waink'],
  ['5f4b6e6f','settings'],
  ...['2aa4beb8','603d2dcf','78bd0218'].map(k=>[k,'ryde']),
  ...['07560abe','507d7316','657d1c6d','7ff52330','cd5a5627','e7149948'].map(k=>[k,'buck'])
]);
const reminderPanel={type:'reminders',name:'Reminders'};
const defaults=()=>Object.keys(profiles).slice(0,10).map(type=>({type,name:profiles[type][0]}));
let slots=defaults(),remember=false,cursor=0,route=null,panel=null;
let gridAt=0,nextInput=0,unknown=false,matching=false,returning=null;
let seenApp=false,backUnconfirmed=false,trackingRemote=false;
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
    const types=t.map(k=>tileProfiles.get(k.slice(8)));
    const first=!Object.keys(labels).length&&!types.some(Boolean);
    keys=t.slice();
    // Older builds seeded a fresh 12-icon grid with the first ten defaults.
    // Repair that pattern and generated placeholders, preserving custom edits.
    const original=defaults();
    const shifted=types.length>original.length&&original.filter((s,i)=>
      types[i]&&types[i]!==s.type&&labels[t[i]]?.type===s.type&&labels[t[i]]?.name===s.name
    ).length>=3;
    slots=keys.map((k,i)=>{
      const saved=labels[k],type=types[i];
      if(type&&(!saved||(saved.type==='other'&&/^App [0-9]+$/.test(saved.name))||
         (shifted&&saved.type===original[i]?.type&&saved.name===original[i]?.name)))
        return {type,name:profiles[type][0]};
      const s=saved??(first?manual[i]:null);
      return s&&Object.hasOwn(profiles,s.type)&&typeof s.name==='string'&&s.name.length<=24
        ?{type:s.type,name:s.name}:{type:'other',name:'App '+(i+1)};
    });
    storeLayout();paintIcons();editLayout();
    if(route&&route.goal!==null){
      // A shortcut tapped before the first live snapshot can move during
      // phone opening. Rebind only an unambiguous, as-yet unsent selection.
      if(!route.key&&!route.started&&route.target.type!=='other'){
        const targets=slots.filter(s=>s.type===route.target.type&&s.name===route.target.name);
        if(targets.length===1)route.goal=slots.indexOf(targets[0]);
      }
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
function launch(i,controlsOnly=false,notification=false){
  if(!controlsOnly&&i!==null&&slots[i]?.type==='chat'&&window.ViceAndroid?.inbox?.()){
    // The local reader can open even while game controls are locked.
    if(!can(state.phone?'select':'open')||(unknown&&!liveMode())||matching)return;
  }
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
  route={goal:i,target:i===null?reminderPanel:slots[i],begin:now,opened:state.phone,opening:notification,started:false,
         live:notification||liveMode(),key:keys?.[i]};
  paintSelection();advance();
}
function nextMove(here,goal){
  const dy=Math.floor(goal/4)-Math.floor(here/4),dx=goal%4-here%4;
  if(dy<0)return ['up',-4];
  if(dx)return dx<0?['left',-1]:['right',1];
  if(dy)return ['down',4];
  return ['select',0];
}
// The game can highlight an unavailable icon but hides its usual label.
// Route through enabled slots, allowing a disabled start after manual input.
function gridMove(here,goal,mask,count){
  if(!(mask&(1<<goal)))return null;
  if(here===goal)return ['select',0];
  const queue=[[here,null]];
  let seen=1<<here;
  for(const [at,first] of queue){
    for(const move of [['up',-4],['left',-1],['right',1],['down',4]]){
      const to=at+move[1];
      if(to<0||to>=count||Math.abs(at%4-to%4)>1)continue;
      if(!(mask&(1<<to))||(seen&(1<<to)))continue;
      if(to===goal)return first||move;
      seen|=1<<to;
      queue.push([to,first||move]);
    }
  }
  return null;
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
      // A hidden label can require a first lookup of the home controller.
      const timeout=!liveFocus&&state.phoneDepth===1?4000:1400;
      if(now-route.waitSince>timeout)stopLaunch('Selection not confirmed. Check the game.');
      return;
    }
    route.waitSince=null;
    if(Number.isInteger(state.enabledTiles)&&!(state.enabledTiles&(1<<route.goal))){
      stopLaunch('This app is disabled in the game.');return;
    }
  }
  const move=route.live&&Number.isInteger(state.enabledTiles)
    ?gridMove(cursor,route.goal,state.enabledTiles,slots.length):nextMove(cursor,route.goal);
  if(!move){stopLaunch('No route through available apps.');return}
  const [cmd,step]=move;
  if(route.live)route.expected=cursor+step;
  const checkGrid=route.live||(!state.gridAvailable&&state.screenFeedback);
  route.step=step;route.started=true;command(cmd==='select'&&checkGrid?'gridSelect':cmd);
}
function stepDone(cmd){
  if(!route||cmd==='open')return;
  if(cmd==='select'||cmd==='gridSelect'||cmd==='reminders'){
    panel=route.target;seenApp=false;backUnconfirmed=false;
    route=null;paintSelection();buildPanel();navigate('remote');return;
  }
  if(!route.live&&!liveMode())cursor+=route.step;
  paintSelection();
}
function finishReturn(match=false){
  const chat=panel?.type==='chat';
  if(chat){stopThread();lastChat=null}
  returning=null;panel=null;seenApp=false;backUnconfirmed=false;
  matching=match&&state.phone===true&&!liveMode();
  navigate('home');
  if(chat)window.ViceAndroid?.readerHome?.();
}
// When an app was opened on the PC the generic remote has no shortcut
// panel. Follow a deliberate Back from that app, leaving ordinary use of
// the directional pad on the home screen alone.
function remoteApp(){
  return page==='remote'&&state.phone===true&&(state.phoneDepth>1||state.grid===false);
}
function returnApps(){
  if(returning||(!panel&&!remoteApp()))return;
  if(!panel){trackingRemote=true;seenApp=true}
  if(state.phone===false||onGrid()){finishReturn();return}
  if(!can('back')){toast('Focus the game or use the PC grid shortcut.');return}
  // Never send repeated blind backs. A second one at the grid closes the phone.
  returning={sent:false,begin:performance.now()};
  checkReturn();
}
// The grid can remain visible underneath another app indefinitely. Require
// an observed departure or an explicit return, never just elapsed time.
function onGrid(){
  const home=state.phoneDepth===1&&state.grid!==false&&!state.uiBusy;
  return state.phone===true&&!(state.phoneDepth>1)&&(home||(liveMode()?liveFocus:state.grid===true))&&
    (seenApp||!!returning?.acked||backUnconfirmed);
}
function checkReturn(){
  if(!panel&&!trackingRemote)return;
  if(state.grid===false||state.phoneDepth>1||(liveMode()&&state.phone&&state.phoneDepth==null&&state.grid==null&&!state.uiBusy&&state.focus)){
    seenApp=true;backUnconfirmed=false;
  }
  if(state.phone===false||onGrid()){finishReturn();return}
  if(!returning)return;
  if(returning.acked){
    // An input receipt cannot tell a submenu from the app grid. A timeout
    // only unlocks the controls. Keep the panel until the PC confirms home.
    if(performance.now()-returning.acked >= (state.grid===false?480:750)){
      if(returning.reader){
        // Older PCs can keep depth 2 after closing WhatUp. A deliberate
        // list exit must not leak the remote or dispatch another Back.
        if(state.chat?.page==='list'){returning=null;window.ViceAndroid?.readerNotice?.();return}
        if(state.chat?.page==='thread'){returning=null;return}
        if(performance.now()-returning.acked<1400)return;
        finishReturn();return;
      }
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
  if((panel||remoteApp())&&cmd==='back'){returnApps();return}
  if(panel)backUnconfirmed=false;
  if(page==='home'&&cmd==='select'&&!unknown){launch(cursor);return}
  if(page==='remote'&&!panel&&['left','right','up','down','select'].includes(cmd))unknown=true;
  if(cmd==='back')matching=false;
  command(cmd);
}
$('lensOpen').onclick=()=>window.ViceAndroid?.lens?.();
function buildPanel(){
  text('currentApp',panel?.name||'Controls');
  $('lensOpen').hidden=!window.ViceAndroid?.lens||!!panel&&panel.type!=='camera';
  $('padPhoto').hidden=!!panel&&panel.type!=='camera';
  $('padReply').hidden=panel?.type!=='chat';
  $('alreadyHome').hidden=!panel;
  $('prompts').hidden=!!panel&&panel.type!=='phone';
}
paintIcons();paintSelection();editLayout();buildPanel();

function update(){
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
  if(window.ViceAndroid)ViceAndroid.lock(blocked);
  try{localStorage.setItem('vp-locked',blocked?'1':'0')}catch{}update()
};
function command(name){
  if(!can(name)||(!window.ViceAndroid&&socket?.readyState!==1)||request!=null)return;
  request=-1;requestedAction=name;requestTime=performance.now();nextInput=requestTime+(name==='back'?530:310);if(window.ViceAndroid)ViceAndroid.send(name);else socket.send(name);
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
// Only IDs cross this boundary. The native reader owns the message content.
// Wait for the game after every step, including Back and Enter.
let conversation=null,lastChat=null;
const chatID=k=>typeof k==='string'&&/^[0-9a-f]{8}$/.test(k)&&k!=='00000000';
function stopThread(warn=false){
  if(warn&&conversation){
    window.ViceAndroid?.readerNotice?.();
    lastChat=null;
  }
  conversation=null;
}
function chooseThread(key){
  if(key!==''&&!chatID(key))return;
  stopThread();
  if(!window.ViceAndroid||document.hidden||blocked||returning||
      (panel?.type!=='chat'&&route?.target.type!=='chat'&&!state.chat))return;
  conversation={key,begin:performance.now(),visited:new Set(),step:null};
  syncThread();
}
function syncThread(){
  const c=state.chat,now=performance.now();
  const valid=c&&chatID(c.key)&&state.phone===true&&state.grid===false&&
    (c.page==='thread'||(c.page==='list'&&Array.isArray(c.rows)&&c.rows.length<=28&&
      c.rows.every(chatID)&&new Set(c.rows).size===c.rows.length&&c.rows.includes(c.key)));
  const at=valid?(c.page==='thread'?c.key:''):null;
  if(!conversation){
    if(valid&&at!==lastChat&&(panel?.type==='chat'||!panel))window.ViceAndroid?.readerPage?.(at);
    lastChat=at;
    return;
  }
  const task=conversation;
  if(document.hidden||!state.live||blocked||!state.controls||!state.focus||returning||
      state.call==='ringing'||state.call==='connected'||now-task.begin>15000){
    stopThread(true);return;
  }
  if(route||request!=null||now<nextInput||state.uiBusy)return;
  if(!valid){
    task.waitSince??=now;
    if(now-task.waitSince>5000)stopThread(true);
    return;
  }
  task.waitSince=null;
  if(at===task.key){lastChat=at;stopThread();return}
  const marker=c.page+':'+c.key;
  if(task.step===marker){
    if(now-task.sentAt>1600)stopThread(true);
    return;
  }
  if(task.visited.has(marker)||task.visited.size>=30){stopThread(true);return}
  let cmd;
  if(c.page==='thread'){
    // A previous thread can still be open when switching via a notification.
    if(task.step||(!task.key&&lastChat!==null&&lastChat!==at)){stopThread(true);return}
    cmd='back';
  }else{
    const goal=c.rows.indexOf(task.key),here=c.rows.indexOf(c.key);
    if(goal<0){stopThread(true);return}
    if(task.direction&&here!==task.expected){stopThread(true);return}
    cmd=here===goal?'select':here<goal?'down':'up';
    task.direction=cmd!=='select';
    task.expected=here+(cmd==='down'?1:-1);
  }
  task.step=marker;task.sentAt=now;task.visited.add(marker);
  command(cmd+':'+c.key);
}

function message(title,explanation,canRetry=false){
  $('message').hidden=false;document.body.classList.add('lost');
  text('reason',title);text('detail',explanation);$('retry').hidden=!canRetry;
  state={};stopThread();lastChat=null;stopLaunch();returning=null;matching=false;request=null;requestedAction=null;backUnconfirmed=false;
  $('callBanner').hidden=true;detachGrid();
  $('status').classList.remove('live');text('status','Offline');
}
function forget(){
  stopped=true;clearTimeout(retry);clearInterval(beat);
  socket?.close();token='';try{sessionStorage.removeItem('vp-link')}catch{}
  message('Pair your phone','Press Alt + Home on the PC and scan the code. Use the same Wi-Fi as the PC.');
}
$('disconnect').onclick=forget;
function receive(payload){
    const d=JSON.parse(payload);lastData=Date.now();
    if(window.ViceAndroid&&d.connecting){
      if(!state.connecting){
        message('Waiting for your PC','Launch GTA VI – Vice Phone on your PC. Keep both devices on the same network.',true);
        text('retry','Disconnect');text('status','Connecting');state={connecting:true};
        if(panel)finishReturn();
        if(!remember)cursor=0;
        unknown=false;
      }
      return;
    }
    if(d.pair===false){forget();return}
    if(d.busy){stopped=true;message('Phone in use','Close the other tab or phone and reconnect.',true);return}
    if('request' in d){
      if(request!==-1)return;
      request=d.request;
      if(request==null){stopThread(true);stopLaunch();returning=null;toast('Action unavailable');requestedAction=null}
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
        stopThread(true);stopLaunch();returning=null;toast(d.result===3?'Game declined input':'Action unavailable');
      }else if(route)stepDone(sent);
      else if(returning?.sent&&sent==='back'){
        returning.acked=performance.now();
      }else if(['answer','respond','accept','decline'].includes(sent)){
        const label={answer:'Answer',respond:'Respond',accept:'Accept alert',decline:'Decline'}[sent];
        toast(label+' input sent. Check the game for the result.',2300);
      }else if(sent==='open')toast('Open requested');
    }else if(request!=null&&performance.now()-requestTime>1400){
      request=null;requestedAction=null;stopThread(true);stopLaunch();returning=null;toast('No confirmation')
    }
    document.body.classList.remove('lost');$('message').hidden=true;
    text('status',d.connecting?'Connecting':d.preview?'Preview':d.live?'Connected':'Paired');
    $('status').classList.toggle('live',d.live);
    record(d);checkReturn();update();advance();syncThread();
}
function connect(){
  clearTimeout(retry);clearInterval(beat);
  if(!token||!/^[a-f0-9]{32}$/.test(token)){forget();return}
  stopped=false;request=null;
  const ws=new WebSocket('ws://'+location.host+'/link');socket=ws;
  ws.onopen=()=>{ws.send(token);lastData=Date.now();
    beat=setInterval(()=>{if(ws.readyState===1)ws.send('ping');if(Date.now()-lastData>6000)ws.close()},3000)
  };
  ws.onmessage=e=>{
    if(ws!==socket||stopped)return;
    if(typeof e.data==='string')receive(e.data);
  };
  ws.onclose=()=>{
    if(ws!==socket)return;
    clearInterval(beat);if(stopped)return;
    state={};prev=null;trail=[];update();
    message('Connection lost','Reconnecting to your PC. If you ended the session, scan a new code.',true);
    retry=setTimeout(connect,2500);
  };
}
$('retry').onclick=connect;
document.addEventListener('visibilitychange',()=>{
  if(document.hidden){stopThread();stopLaunch();returning=null;matching=false}
  if(!document.hidden&&!stopped&&socket?.readyState===3)connect();
});
show(history.state?.page||'home');
if(window.ViceAndroid){
  window.vpUpdate=receive;
  window.vpNotes=n=>{
    $('reminderRead').hidden=n<0;
    text('reminderRead',n>0?'Read · '+n:'Read');
  };
  $('reminderRead').onclick=()=>ViceAndroid.reminders?.();
  window.vpReminderControls=()=>{if(page==='home'&&!route)launch(null)};
  // A notification already opened the native reader. Reuse icon routing
  // without opening the reader again or guessing the PC conversation order.
  window.vpThread=chooseThread;
  window.vpMessageTap=(key='')=>{
    if((panel?.type==='chat'||state.chat)&&$('followApps').checked){
      if(chatID(key))chooseThread(key);
      return;
    }
    if(!$('followApps').checked||blocked||document.hidden||route||returning||request!=null||
       matching||panel||state.uiBusy||!can('accept')||state.call==='ringing'||
       state.call==='connected'||!$('syncGrid').checked||state.phone==null)return;
    const i=slots.findIndex(s=>s.type==='chat');
    if(i<0||(state.grid===false&&state.phone))return;
    if(page!=='home'){
      history.replaceState(null,'','/');
      show('home');
    }
    // PhoneSync owns opening the handset. Wait for its grid without a second Open.
    launch(i,true,true);
    if(chatID(key))chooseThread(key);
  };
  window.vpChatControls=()=>{
    stopThread();
    if(panel?.type==='chat'||route)return;
    const i=slots.findIndex(s=>s.type==='chat');
    if(i>=0&&page==='home'&&!unknown&&can(state.phone?'select':'open'))launch(i,true);
    else if(!panel)navigate('remote');
  };
  window.vpExitChat=()=>{
    if(returning)return;
    if(route?.target?.type==='chat')stopLaunch();
    stopThread();
    if(!panel&&state.chat?.page==='list'){
      panel=slots.find(s=>s.type==='chat');
      seenApp=true;
    }
    if(panel?.type!=='chat'){
      // An offline reader or a cancelled shortcut has no game panel to pop.
      if(!panel&&page==='remote')navigate('home');
      window.ViceAndroid.readerHome();return;
    }
    if(!can('back')||onGrid()){finishReturn();return}
    returnApps();
    if(returning)returning.reader=true;
  };
  window.vpBack=()=>{
    if(panel||remoteApp()){returnApps();return true}
    if(page==='home')return false;
    navigate('home');return true;
  };
  ViceAndroid.lock(blocked);
  if(typeof ViceAndroid.follow==='function'){
    const lock=$('followLock'),apps=$('followApps');
    let mode=3;
    try{
      const saved=localStorage.getItem('vp-follow');
      if(/^[0-3]$/.test(saved))mode=Number(saved);
    }catch{}
    lock.checked=!!(mode&1);apps.checked=!!(mode&2);
    const apply=()=>ViceAndroid.follow(lock.checked,apps.checked);
    lock.onchange=apps.onchange=()=>{
      try{localStorage.setItem('vp-follow',String(+lock.checked+2*apps.checked))}catch{}
      apply();
    };
    $('followPhone').hidden=false;
    apply();
  }
  text('disconnect','Disconnect');
  $('disconnect').onclick=$('retry').onclick=()=>ViceAndroid.stop();
  $('notifications').hidden=false;
  $('alert').onclick=()=>ViceAndroid.test();
}else{
  connect();
  $('android').hidden=!/Android/i.test(navigator.userAgent);
  $('android').onclick=()=>{
    if(!token)return;
    const link='http://'+location.host+'/#'+token;
    stopped=true;clearTimeout(retry);clearInterval(beat);socket?.close();
    message('Continue in Vice Phone','Tap Connect in the Android app. If it is not installed, reconnect in this browser.',true);
    location.href='intent://pair/#Intent;scheme=vicephone;package=local.vicephone.companion;S.session='+encodeURIComponent(link)+';end';
  };
}

if(typeof window.ViceAndroid?.updates==='function'){
  $('githubUpdates').hidden=false;
  $('githubUpdates').onclick=()=>ViceAndroid.updates();
}
