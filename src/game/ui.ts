import { CAR_BY_ID, CAR_LIST, CAMERA_LABELS, DEFAULT_CAR_ID, getDefaultPaint, TOUCH_CONTROLS, type TouchControl } from './catalog';
import type { HudState, UIHandle, UIActions, CarId } from './types';

const keys = [
  ['W/S','油门·刹车'], ['A/D','转向'], ['Shift','氮气加速'], ['Q/E','上一季·下一季'],
  ['A+D','方向回正'], ['F','智能驾驶'], ['C','切换视角'], ['Space','手刹漂移'],
  ['Esc','暂停'], ['R','复位到路面'], ['Enter','开始'],
];
const guide = (full = false) => keys.slice(0, full ? keys.length : 9).map(([key, label]) =>
  `<span><kbd>${full ? ({C:'C 或 1–4', Esc:'Esc/P'} as Record<string,string>)[key] ?? key : key}</kbd>${label}${full && key === 'F' ? '接管' : ''}</span>`).join('');

const paths = {
  camera:'M3 7h4l2-3h6l2 3h4v13H3Z M16 13a4 4 0 1 1-8 0 4 4 0 1 1 8 0',
  smart:'M12 3 21 21 12 16 3 21Z',
  sound:'M3 9h4l5-5v16l-5-5H3Z M16 8q4 4 0 8M19 5q7 7 0 14',
  mute:'M3 9h4l5-5v16l-5-5H3Z M16 9l6 6m0-6-6 6',
  pause:'M8 5v14M16 5v14', play:'M6 4v16l13-8Z', close:'M5 5l14 14M19 5 5 19',
  left:'M15 5l-7 7 7 7', right:'M9 5l7 7-7 7', boost:'M14 2 4 14h7l-1 8 10-13h-7Z',
};
const icon = (key: keyof typeof paths) =>
  `<svg aria-hidden="true" class="${key}" viewBox="0 0 24 24"><path d="${paths[key]}"/></svg>`;
const button = (id:string, label:string, content = label) =>
  `<button type="button" class="${id}" aria-label="${label}" title="${label}">${content}</button>`;
const sound = icon('sound') + icon('mute');
const meter = (id:string) => `<div class="meter"><i class="${id}"></i></div>`;

function layout() {
  return `
  <section class="garage">
    <header>
      <svg class="mark" viewBox="0 0 60 36"><path d="M0 34 26 2h10L10 34Zm16 0L40 5l18 29H29l7-8h8l-5-8-13 16Z"/></svg>
      <b>APEX INFINITE</b>
      ${button('help','驾驶指南','?')}
    </header>
    <div class="identity"><strong class="brand"></strong><h1></h1></div>
    <article>
      <div class="models liquid"><i class="selection-glass" aria-hidden="true"></i>${CAR_LIST.map(c=>button(c.id,c.brand+' '+c.model,c.brandZh)).join('')}</div>
      <div class="paints liquid">${Array.from({length: Math.max(...CAR_LIST.map(car => car.paints.length))},(_,i)=>button('paint'+i,'选择车漆','<i></i>')).join('')}</div>
      <div class="launch">${button('start','启动引擎','开始驾驶'+icon('right'))}</div>
    </article>
  </section>
  <section class="hud">
    <nav>
      ${button('cycle','切换视角',icon('camera')+'<b></b><kbd>C</kbd>')}
      ${button('season','切换到下一季','<b></b><kbd>E</kbd>')}
      ${button('assist','智能驾驶',icon('smart')+'<b>智驾</b><kbd>F</kbd>')}
      ${button('audio','静音',sound)}${button('stop','暂停',icon('pause'))}
    </nav>
    <div class="toast journey" role="status"><b></b></div>
    <div class="instruments">
      <div class="dial">
        <svg viewBox="0 0 200 175">
          <g class="ticks"></g>
          <g transform="rotate(145 100 100)">
            <circle r="86" cx="100" cy="100" pathLength="360" stroke-dasharray="250 360"/>
            <circle class="danger" r="86" cx="100" cy="100" pathLength="360"/>
            <circle class="sweep" r="94" cx="100" cy="100" pathLength="360" stroke-dasharray="250 360"/>
          </g>
          <path class="needle" d="M98 48L100 3 103 48Z"/>
        </svg>
        <div class="gear"><span></span><b></b></div>
        <div class="speed"><b></b><small>KM/H</small></div>
        <div class="nitro">${meter('reserve')}</div>
      </div>
    </div>
    <div class="touch">${TOUCH_CONTROLS.map((id,i)=>button(id,['左转','右转','油门','刹车','氮气'][i],
       [icon('left'),icon('right'),'油门','刹车',icon('boost')+' N₂O'][i])).join('')}</div>
  </section>
  <footer class="shortcuts" tabindex="0" aria-label="按键提示">
    <div class="guide liquid">${guide(true)}</div><i></i>
  </footer>
  <div class="shade">
    <section class="sheet glass" role="dialog" aria-modal="true" aria-labelledby="sheet-heading">
      ${button('dismiss','关闭',icon('close'))}
      <small></small><h2 id="sheet-heading"></h2>
      <div class="pause-options">
        <p></p><div class="choices">${button('resume','继续驾驶')}${button('restart','重新启程')}${button('exit','返回车库')}</div>
        <div class="settings">画质 ${button('low','低')}${button('medium','中')}${button('high','高')}${button('volume','静音',sound+' 声音')}</div>
      </div>
      <div class="guide">${guide(true)}</div>
    </section>
  </div>
  <div class="notice" role="status"></div>`;
}

function graduation(redline:number, max:number) {
  return Array.from({length:max*5+1},(_,i)=>{
    const angle = 145 + i*50/max;
    const major = i%5===0;
    return `<g transform="rotate(${angle} 100 100)" fill="${i*200>=redline?'#ff5263':'#dce4ea'}">
      <rect x="${major?174:178}" y="99" width="${major?8:4}" height="${major?2:1}"/>
      ${major?`<text x="165" y="104" transform="rotate(${-angle} 165 100)">${i/5}</text>`:''}</g>`;
  }).join('');
}

export function createUI(root:HTMLElement, actions:UIActions, initial?:Partial<HudState>):UIHandle {
  root.innerHTML = layout();
  const $ = (selector:string) => root.querySelector<HTMLElement>(selector)!;
  const all = (selector:string) => Array.from(root.querySelectorAll<HTMLElement>(selector));
  const listen = new AbortController();
  const {signal} = listen;
  const pressed = (el:HTMLElement,on:boolean) => el.setAttribute('aria-pressed',String(on));
  function bind(id:string, fn:()=>void) {
    const el = $('.'+id);
    el.addEventListener('click',()=>{el.blur();fn()},{signal});
  }
  const nodes = new Map<string,HTMLElement>();
  const cache = new Map<string,unknown>();
  function changed(key:string,value:unknown) {
    if(cache.has(key) && cache.get(key)===value) return false;
    cache.set(key,value);
    return true;
  }
  function write(selector:string, value:string|number) {
    if(!changed(selector,value)) return;
    if(!nodes.has(selector)) nodes.set(selector,$(selector));
    nodes.get(selector)!.textContent = String(value);
  }
  function flag(name:string,on:boolean){
    if(changed(name,on)) root.classList.toggle(name,on);
  }
  let carId = initial?.carId ?? DEFAULT_CAR_ID;
  let paintHex = initial?.paintHex ?? getDefaultPaint(carId);
  const paintButtons = all('.paints button');
  function select(id:CarId, hex:string, emit=false) {
    carId=id;
    paintHex=hex;
    const c = CAR_BY_ID[id];
    $('.models').style.setProperty('--slot',String(CAR_LIST.indexOf(c)));
    root.style.setProperty('--accent',c.accent);
    write('.brand',c.brand);
    write('h1',c.model);
    CAR_LIST.forEach(car=>pressed($('.'+car.id),car.id===id));
    paintButtons.forEach((button, i) => { button.hidden = i >= c.paints.length; });
    c.paints.forEach((p,i)=>{
      const el = paintButtons[i];
      el.style.setProperty('--paint',p.hex);
      el.title=p.nameZh+' '+p.name;
      el.setAttribute('aria-label',el.title);
      pressed(el,p.hex.toLowerCase()===hex.toLowerCase());
    });
    if(emit) actions.onSelectCar(id,hex);
  }
  select(carId,paintHex);
  CAR_LIST.forEach(c=>bind(c.id,()=>select(c.id,getDefaultPaint(c.id),true)));
  paintButtons.forEach((_,i)=>bind('paint'+i,()=>select(carId,CAR_BY_ID[carId].paints[i].hex,true)));
  bind('start',()=>actions.onStart(carId,paintHex));
  bind('cycle',()=>actions.onCycleCamera());
  bind('season',()=>actions.onSeason(1));
  bind('assist',()=>actions.onToggleSmartDrive());
  bind('stop',()=>actions.onTogglePause());
  bind('resume',()=>actions.onResume());
  bind('restart',()=>actions.onRestart());
  bind('exit',()=>actions.onExitToMenu());
  for(const id of ['volume','audio']) bind(id,()=>actions.onToggleMute());
  const qualities=['low','medium','high'] as const;
  qualities.forEach(q=>bind(q,()=>actions.onSetQuality(q)));

  let phase:HudState['phase']='menu';
  root.classList.add('phase-menu');
  const shade=$('.shade'), garage=$('.garage'), hud=$('.hud');
  function modal(help=false) {
    const paused=phase==='paused';
    flag('help-open',help);
    garage.inert=help || phase!=='menu';
    hud.inert=phase!=='driving';
    shade.inert=!help && !paused;
    write('.sheet > small',help?'DRIVING GUIDE':'PAUSED');
    write('h2',help?'驾驶指南':'已暂停');
    if(help || paused) {
      // The overlay fades in; focus once it is visible (and retry after the transition
      // in case the browser refuses focus while visibility is still transitioning).
      const target = $(help?'.dismiss':'.resume');
      const grab = ()=>{ if(target.isConnected && !target.closest('[inert]') && !shade.contains(document.activeElement)) target.focus({preventScroll:true}); };
      requestAnimationFrame(grab);
      window.setTimeout(grab,320);
    }
  }
  modal();
  bind('help',()=>modal(true));
  bind('dismiss',()=>phase==='paused'?actions.onResume():modal());
  shade.addEventListener('click',e=>{if(e.target===shade && phase==='menu') modal()},{signal});
  window.addEventListener('keydown',e=>{
    if(e.key==='Escape' && root.classList.contains('help-open')) modal();
  },{signal});

  const media=matchMedia('(pointer: coarse), (max-width: 900px)');
  const held=new Map<TouchControl,number>();
  function release(id:TouchControl) {
    if(held.delete(id)) {
      $('.'+id).classList.remove('held');
      actions.onTouchControl(id,false);
    }
  }
  function releaseAll(){held.forEach((_,id)=>release(id))}
  function adapt(){flag('coarse',media.matches);releaseAll()}
  adapt();
  media.addEventListener('change',adapt,{signal});
  window.addEventListener('blur',releaseAll,{signal});
  TOUCH_CONTROLS.forEach(id=>{
    const el=$('.'+id);
    function hold(pointer:number){
      if(phase!=='driving'||held.has(id)) return;
      held.set(id,pointer);
      el.classList.add('held');
      actions.onTouchControl(id,true);
    }
    el.addEventListener('contextmenu',e=>e.preventDefault(),{signal});
    el.addEventListener('pointerdown',e=>{
      e.preventDefault();
      if(e.button!==0 || held.has(id)) return;
      el.setPointerCapture(e.pointerId);
      hold(e.pointerId);
    },{signal});
    for(const type of ['pointerup','pointerleave','pointercancel','lostpointercapture'] as const)
      el.addEventListener(type,e=>{if(held.get(id)===e.pointerId) release(id)},{signal});
    el.addEventListener('keydown',e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();hold(-1)}},{signal});
    el.addEventListener('keyup',e=>{if(['Enter',' '].includes(e.key)&&held.get(id)===-1) release(id)},{signal});
    el.addEventListener('blur',()=>{if(held.get(id)===-1) release(id)},{signal});
  });

  const needle=$('.needle'), sweep=$('.sweep');
  const toast=$('.toast'), notice=$('.notice');
  let toastTimer=0, noticeTimer=0;
  const meters = new Map(all('.meter i').map(el=>[el.className,el]));
  function fill(name:string,value:number){
    const units=Math.round(value*500);
    if(changed(name,units)) meters.get(name)!.style.transform='scaleX('+units/500+')';
  }
  function update(s:HudState){
    if(phase!==s.phase){
      root.classList.replace('phase-'+phase,'phase-'+s.phase);
      phase=s.phase;
      if(phase!=='driving') releaseAll();
      if(phase==='menu'){
        toast.classList.remove('visible');
        notice.classList.remove('visible');
      }
      modal();
    }
    if(carId!==s.carId || paintHex!==s.paintHex) select(s.carId,s.paintHex);
    if(phase==='menu') return;
    const env=s.environment;
    if(changed('accent',env.zoneAccent)) root.style.setProperty('--zone',env.zoneAccent);
    flag('smart-on',s.smartDrive);
    flag('offroad',s.offRoad);
    flag('boosting',s.boosting);
    flag('fast',s.speedKmh>=220);
    flag('muted',s.muted);
    flag('limit',s.limiter || s.rpm>s.redline*.93);
    if(changed('audioState',s.muted)) for(const el of all('.audio,.volume')) pressed(el,s.muted);
    if(changed('assistState',s.smartDrive)) pressed($('.assist'),s.smartDrive);
    write('.cycle b',CAMERA_LABELS[s.cameraMode].zh);
    write('.season b',env.seasonZh+'季');
    write('.gear span',s.smartDrive?'AI':'D');
    write('.gear b',s.gear+1);
    write('.speed b',Math.round(s.speedKmh));
    fill('reserve',s.boost);
    const max=Math.floor(s.redline/1000)+1;
    if(changed('rpmScale',s.redline)){
      $('.ticks').innerHTML=graduation(s.redline,max);
      const start=250*s.redline/(1000*max);
      $('.danger').setAttribute('stroke-dasharray',`0 ${start} ${250-start} 360`);
    }
    const angle=Math.min(250,Math.round(s.rpm*2.5/max)/10);
    if(changed('angle',angle)){
      needle.style.transform=`rotate(${235+angle}deg)`;
      sweep.style.strokeDashoffset=String(250-angle);
    }
    if(phase==='paused'){
      write('.pause-options p',CAR_BY_ID[s.carId].model+'　/　'+env.zoneName+'　/　'+(s.odometerM/1000).toFixed(1)+' km');
      if(changed('quality',s.quality)) qualities.forEach(q=>pressed($('.'+q),q===s.quality));
    }
  }
  return {
    update,
    getSelected:()=>({carId,paintHex}),
    showToast(o){
      clearTimeout(toastTimer);
      write('.toast b',o.title);
      toast.classList.add('visible');
      toastTimer=window.setTimeout(()=>toast.classList.remove('visible'),Math.min(o.durationMs??1700,1700));
    },
    notify(text,tone='info'){
      clearTimeout(noticeTimer);
      write('.notice',text);
      notice.dataset.tone=tone;
      notice.classList.add('visible');
      noticeTimer=window.setTimeout(()=>notice.classList.remove('visible'),1800);
    },
    dispose(){
      releaseAll();
      listen.abort();
      clearTimeout(toastTimer);
      clearTimeout(noticeTimer);
      root.replaceChildren();
      root.classList.remove('phase-'+phase,'coarse','smart-on','offroad','boosting','limit','help-open','muted','fast');
      root.style.removeProperty('--zone');
      root.style.removeProperty('--accent');
    }
  };
}
