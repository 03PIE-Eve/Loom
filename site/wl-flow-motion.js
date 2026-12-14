'use strict';
(()=>{
 const diagram=document.querySelector('.flow-diagram');
 if(!diagram)return;
 const reduce=matchMedia('(prefers-reduced-motion: reduce)');
 const desktop=matchMedia('(min-width:681px)');
 const field=diagram.querySelector('.flow-signal'),track=field.querySelector('path');
 const dots=[...field.querySelectorAll('circle')];
 const lanes=[...diagram.querySelectorAll('.loop-mobile > li')];
 const nodes=Object.fromEntries([...diagram.querySelectorAll('[data-flow-node]')].map(el=>[el.dataset.flowNode,el]));
 const paths=[...diagram.querySelectorAll('.loop-routes path')].map(p=>p.getAttribute('d'));
 paths[6]+='H815'; // Created capability joins the same authorized execution gate.
 paths.push(diagram.querySelector('.loop-feedback').getAttribute('d'));
 const cues=[],add=(node,lane,dt,tone='reuse',route=null)=>cues.push({node,lane,dt,tone,route});
 const entry=()=>{add('task',0,550);add('evidence',0,520,'reuse',0);add('match',1,600,'reuse',1);};
 const reuse=()=>{add('reuse',1,630,'reuse',2);add('execute',2,880,'reuse',5);};
 const verify=()=>add('verify',2,660,'reuse',7);
 const deliver=()=>{add('deliver',2,570,'reuse',8);add('deliver',2,850);};
 entry();reuse();verify();deliver();
 entry();
 add('create',1,630,'adapt',3);
 add('trial',1,610,'adapt',4);
 add('execute',2,850,'adapt',6);
 verify();
 add('feedback',3,1350,'feedback',9);
 add('evidence',0,620,'feedback');
 add('match',1,510,'reuse',1);
 reuse();verify();deliver();
 const period=cues.reduce((n,c)=>n+c.dt,0);
 let visible=false, raf=0, last=null, elapsed=0, active=null, pathLength=0;
 function setCue(c){
   active?.node&&nodes[active.node]?.removeAttribute('data-flow-active');
   if(active)lanes[active.lane].removeAttribute('data-flow-active');
   active=c;
   field.removeAttribute('data-active');
   if(!c){delete diagram.dataset.flowTone;return;}
   diagram.dataset.flowTone=c.tone;
   nodes[c.node]?.setAttribute('data-flow-active','');
   lanes[c.lane].setAttribute('data-flow-active','');
   if(c.route!==null&&desktop.matches){
     track.setAttribute('d',paths[c.route]);
     pathLength=track.getTotalLength();
     field.setAttribute('data-active','');
   }
 }
 function tick(now){
   raf=0;
   if(last!==null)elapsed=(elapsed+Math.min(now-last,80))%period;
   last=now;
   let t=elapsed, c=cues[0];
   for(const cue of cues){if(t<cue.dt){c=cue;break;}t-=cue.dt;}
   if(active!==c)setCue(c);
   if(field.hasAttribute('data-active')){
     const ratio=t/c.dt, point=track.getPointAtLength(pathLength*ratio);
     track.style.strokeDashoffset=String(10-100*ratio);
     for(const dot of dots){dot.setAttribute('cx',point.x);dot.setAttribute('cy',point.y);}
   }
   raf=requestAnimationFrame(tick);
 }
 function sync(){
   if(!visible||document.hidden||reduce.matches){
     cancelAnimationFrame(raf);raf=0;last=null;setCue(null);
   }else if(!raf)raf=requestAnimationFrame(tick);
 }
 new IntersectionObserver(([entry])=>{visible=entry.isIntersecting&&entry.intersectionRatio>=.25;sync();},{threshold:[0,.25]}).observe(diagram);
 document.addEventListener('visibilitychange',sync);
 reduce.addEventListener('change',sync);
 desktop.addEventListener('change',()=>{setCue(null);sync();});
})();
