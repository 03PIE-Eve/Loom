'use strict';
document.documentElement.classList.add('js');
const reduce=matchMedia('(prefers-reduced-motion: reduce)');
const heroRail=document.querySelector('.hero-rail');
const hero=document.querySelector('.hero');
const nav=document.querySelector('.nav');
const art=document.querySelector('.weave-plate');
const pulse=art.querySelector('.pulse');
const tour=document.querySelector('.ai-tour');
const frame=document.getElementById('tour-window');
const scenes=[...document.querySelectorAll('.tour-scene')];
const clamp=x=>Math.max(0,Math.min(1,x));
let raf=0,lastMotion=-1,lastTour=-1,frameVisible=false;
function render(){
 raf=0;
 const h=window.innerHeight;
 const r=heroRail.getBoundingClientRect(), he=hero.getBoundingClientRect();
 const top=parseFloat(getComputedStyle(hero).top)||0;
 const mobile=getComputedStyle(hero).position!=='sticky';
 const p=reduce.matches?0:Math.round(1000*clamp(mobile?(-r.top+nav.offsetHeight)/Math.max(1,r.height*.72):(top-r.top)/Math.max(1,r.height-he.height)))/1000;
 if(p!==lastMotion){
  lastMotion=p;
  document.dispatchEvent(new CustomEvent('loom:scroll',{detail:p}));
 }
 const g=art.getBoundingClientRect();
 const q=reduce.matches?0:clamp((.92*h-g.top)/(.72*h+g.height*.54));
 pulse.style.strokeDashoffset=String(114-115*q);
 const tr=tour.getBoundingClientRect(),fr=frame.getBoundingClientRect();
 const visible=fr.bottom>0&&fr.top<h;
 const t=reduce.matches?1:Math.round(1000*clamp((h*.31-tr.top)/Math.max(1,(tr.height-fr.height)*.88)))/1000;
 const active=t<.29?0:t<.54?1:t<.79?2:3;
 scenes.forEach((scene,i)=>scene.classList.toggle('current',i===active));
 if(visible!==frameVisible||t!==lastTour){
  frameVisible=visible;
  lastTour=t;
  frame.contentWindow?.renderLoomTour?.(t,visible);
 }
}
function refresh(){if(!raf)raf=requestAnimationFrame(render)}
window.addEventListener('scroll',refresh,{passive:true});
window.addEventListener('resize',refresh);
window.addEventListener('pageshow',refresh);
frame.addEventListener('load',()=>{lastTour=-1;refresh()});
reduce.addEventListener('change',refresh);
refresh();
