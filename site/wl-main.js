'use strict';
(()=>{
 const $=id=>document.getElementById(id);
 const tour=$('tour'),beats=[...document.querySelectorAll('.beat')],frame=$('tour-window'),tip=$('focus-tip');
 const weave=document.querySelector('.flow-diagram'), link=$('focus-link'), line=link.querySelector('path');
 const reduced=matchMedia('(prefers-reduced-motion: reduce)');
 const clamp=x=>Math.max(0,Math.min(1,x));
 let raf=0,chapter=-1,progress=-1,frameActive=false,pendingChapter=-1,chapterTimer=0;
 const finalStep=beats.length-1,draftStep=finalStep-1,root=document.documentElement;
 let endingNonce=0,endingReady=false,endingTimeout=0,lastY=scrollY,stopY=Infinity;
 let draftNonce=0,draftReady=false,draftTimeout=0,endHeld=false;
 function markDraftReady(nonce){
   if(chapter!==draftStep||nonce!==draftNonce)return;
   clearTimeout(draftTimeout);draftReady=true;schedule();
 }
 function enterEnding(){
   clearPendingChapter();
   if(chapter<draftStep)display(draftStep);
   else if(chapter===draftStep&&draftReady)display(finalStep);
 }
 let jumpUntil=/^#(?:principles|principle-title|flow-title|get|team)$/.test(location.hash)?performance.now()+1600:0;
 function canHold(){
   return !endHeld&&!endingReady&&!reduced.matches&&performance.now()>jumpUntil&&frame.clientHeight>0;
 }
 function holdEnding(){
   if(!canHold())return;
   endHeld=true;
   // Make the sticky scene the actual end of the available document.
   // Browser scroll bounds stop momentum; there are no corrective scrollTo calls.
   root.setAttribute('data-tour-held','');
   enterEnding();schedule();
 }
 function releaseEnding(){
   if(!endHeld)return;
   endHeld=false;root.removeAttribute('data-tour-held');
   lastY=scrollY;schedule();
 }
 function markEndingReady(nonce){
   if(chapter!==finalStep||nonce!==endingNonce||endingReady||tour.dataset.ending==='settling')return;
   clearTimeout(endingTimeout);tour.dataset.ending='settling';
   endingTimeout=setTimeout(()=>{
     if(chapter!==finalStep||nonce!==endingNonce)return;
     endingReady=true;tour.dataset.ending='ready';releaseEnding();
   },reduced.matches?0:290);
 }
 function clearPendingChapter(){clearTimeout(chapterTimer);chapterTimer=0;pendingChapter=-1;}

 function signal(target,step){
   target?.contentWindow?.postMessage({kind:'loom-weekly-step',step,active:target===frame?frameActive:true,endingNonce:step===finalStep?endingNonce:0,draftNonce:step===draftStep?draftNonce:0},location.origin);
 }
 function title(beat){
   const n=beat.querySelector('h3').cloneNode(true);
   n.querySelectorAll('br').forEach(br=>br.replaceWith(''));
   return n.textContent;
 }
 const tipCopy=[
   '说明要交付什么、用哪些资料，草稿先不发送。',
   '先找差异，不把签收行数当作验收数。',
   '只读取用户选定的三份文件。',
   '复用工作区文件插件，取回原始记录。',
   '没有对账工具，就按任务生成一个。',
   '用样例检查编号匹配、去重和权限限制。',
   '只批准本轮使用，不安装到电脑。',
   'LLM 发起对账调用，插件接手。',
   '插件把结果和来源行号一并返回。',
   '依据回执，逐段生成可核对的正文。',
   '周报草稿已生成，附有出处，尚未发送。'
 ];
 let anchorBox=null,positionFrame=0;
 const between=(n,min,max)=>Math.max(min,Math.min(Math.max(min,max),n));
 function hideTip(){
   tip.removeAttribute('data-visible');link.removeAttribute('data-visible');
 }
 function placeTip(){
   positionFrame=0;
   if(!anchorBox||anchorBox.step!==chapter||!frameActive){hideTip();return;}
   const b=anchorBox.bounds, w=frame.clientWidth,h=frame.clientHeight;
   const pad=14,gap=22;
   if(w<980||!h||Math.abs(w-anchorBox.viewport[0])>1||Math.abs(h-anchorBox.viewport[1])>1){hideTip();return;}
   const left=between(b[0]-3,2,w-2),top=between(b[1]-3,2,h-2),right=between(b[2]+3,2,w-2),bottom=between(b[3]+3,2,h-2);
   if(right<=left||bottom<=top){hideTip();return;}
   const cy=(top+bottom)/2;
   const {lane}=anchorBox;
   // An editorial note must stay outside the entire conversation column,
   // not merely outside the currently highlighted message.
   const gutter={left:Math.min(left,lane[0])-gap,right:Math.max(right,lane[2])+gap};
   const edges={left:gutter.left-pad,right:w-pad-gutter.right};
   const order=edges.right>=edges.left?['right','left']:['left','right'];
   const clear=(x,y,r,b)=>!anchorBox.occupied.some(([l,t,rr,bb])=>x<rr&&r>l&&y<bb&&b>t);
   for(const side of order){
     if(edges[side]<118)continue;
     tip.dataset.side=side;
     tip.style.setProperty('--tip-max',Math.min(244,edges[side])+'px');
     const tw=tip.offsetWidth,th=tip.offsetHeight;
     if(!tw||!th||th>h-pad*2)continue;
     const y=between(cy-th/2,pad,h-pad-th), x=side==='right'?gutter.right:gutter.left-tw;
     const edge=side==='right'?right:left,near=side==='right'?x:x+tw;
     if(!clear(x-7,y-7,x+tw+7,y+th+7)||!clear(Math.min(edge,near)+1,cy-2,Math.max(edge,near)-1,cy+2))continue;
     if(cy<y+6||cy>y+th-6)continue;
     line.setAttribute('d','M'+edge+' '+cy+' H'+near);
     tip.style.setProperty('--tip-x',x+'px');tip.style.setProperty('--tip-y',y+'px');
     link.setAttribute('data-visible','');tip.setAttribute('data-visible','');return;
   }
   hideTip();
 }
 function scheduleTip(){if(!positionFrame)positionFrame=requestAnimationFrame(placeTip);}
 window.addEventListener('message',e=>{
   if(e.origin!==location.origin||e.source!==frame.contentWindow||e.data?.step!==chapter)return;
   if(e.data.kind==='loom-weekly-draft-ready'){markDraftReady(e.data.draftNonce);return;}
   if(e.data.kind==='loom-weekly-ending-ready'){markEndingReady(e.data.endingNonce);return;}
   if(e.data.kind!=='loom-weekly-anchor')return;
   const valid=b=>Array.isArray(b)&&b.length===4&&b.every(Number.isFinite);
   const {bounds:b,occupied,viewport,lane}=e.data;
   if(!valid(b)||!valid(lane)||lane[2]<=lane[0]||!Array.isArray(occupied)||!occupied.every(valid)||!Array.isArray(viewport)||viewport.length!==2||!viewport.every(Number.isFinite))anchorBox=null;
   else anchorBox={step:e.data.step,bounds:b,occupied,viewport,lane};
   if(positionFrame)cancelAnimationFrame(positionFrame);
   placeTip();
 });
 function display(index){
   chapter=index;tour.dataset.step=index;anchorBox=null;hideTip();
   clearTimeout(endingTimeout);clearTimeout(draftTimeout);
   if(index===draftStep){
     draftNonce++;draftReady=reduced.matches;endingReady=false;
     tour.dataset.ending='writing';
     const nonce=draftNonce;
     if(!draftReady)draftTimeout=setTimeout(()=>markDraftReady(nonce),13000);
   }else if(index===finalStep){
     endingNonce++;endingReady=reduced.matches;
     tour.dataset.ending=endingReady?'ready':'playing';
     const nonce=endingNonce;
     if(!endingReady)endingTimeout=setTimeout(()=>markEndingReady(nonce),4600);
   }else{draftReady=false;endingReady=false;delete tour.dataset.ending;releaseEnding();}
   $('tip-title').textContent=title(beats[index]);
   $('tip-copy').textContent=tipCopy[index]??'';
   signal(frame,index);
 }
 function pickChapter(index,tops,guide,h){
   const margin=Math.min(22,h*.027);
   if(chapter>=0&&index>chapter&&tops[index]>guide-margin)index--;
   if(chapter>0&&index<chapter&&tops[chapter]<guide+margin)index=chapter;
   if(index===finalStep&&!reduced.matches&&chapter<finalStep&&(chapter!==draftStep||!draftReady))index=draftStep;
   if(index===chapter){clearTimeout(chapterTimer);chapterTimer=0;pendingChapter=-1;return;}
   if(chapter<0||reduced.matches){clearTimeout(chapterTimer);chapterTimer=0;pendingChapter=-1;display(index);return;}
   if(pendingChapter===index)return;
   clearTimeout(chapterTimer);
   pendingChapter=index;
   chapterTimer=setTimeout(()=>{
     if(pendingChapter!==index)return;
     pendingChapter=-1;chapterTimer=0;display(index);
   },Math.abs(chapter-index)>1?155:90);
 }
 function update(){
   raf=0;
   const h=innerHeight;
   const wr=weave.getBoundingClientRect();
   weave.style.setProperty('--weave-progress',reduced.matches?1:clamp((.92*h-wr.top)/(.55*h+.2*wr.height)).toFixed(3));
   const anchor=.48*h;
   const y=scrollY;
   // Arm while the ending is still in view. A large swipe can cross this
   // threshold in one frame, but the browser clamps once to the natural end.
   stopY=Math.floor(tour.getBoundingClientRect().bottom+y-frame.clientHeight);
   let tops=beats.map(el=>el.getBoundingClientRect().top);
   let index=0;
   for(let i=1;i<tops.length;i++)if(tops[i]<=anchor)index=i;
   if(canHold()&&y>=lastY-1&&index>=draftStep&&lastY<=stopY+2){
     holdEnding();
     tops=beats.map(el=>el.getBoundingClientRect().top);
     index=0;
     for(let i=1;i<tops.length;i++)if(tops[i]<=anchor)index=i;
   }
   lastY=scrollY;
   pickChapter(index,tops,anchor,h);
   scheduleTip();
   const meter=clamp((anchor-tops[0])/Math.max(1,tops.at(-1)-tops[0]));
   if(Math.abs(meter-progress)>.001||meter===0||meter===1){
     progress=meter;tour.style.setProperty('--story-progress',.017+.983*meter);
   }
 }
 function schedule(){if(!raf)raf=requestAnimationFrame(update)}
 addEventListener('scroll',schedule,{passive:true});
 function allowSectionJump(hash){
   const beyond=/^#(?:principles|principle-title|flow-title|get|team)$/.test(hash);
   if(beyond)jumpUntil=performance.now()+1600;
   releaseEnding();
 }
 document.addEventListener('click',e=>{
   const a=e.target.closest?.('a[href^="#"]');
   if(a)allowSectionJump(a.hash);
 });
 addEventListener('hashchange',()=>allowSectionJump(location.hash));
 addEventListener('resize',schedule);
 addEventListener('pageshow',()=>{releaseEnding();schedule();});
 reduced.addEventListener('change',()=>{if(reduced.matches)releaseEnding();schedule();});
 frame.addEventListener('load',()=>signal(frame,Math.max(chapter,0)));
 new IntersectionObserver(([e])=>{
   const active=e.isIntersecting&&e.intersectionRatio>=.50;
   if(active===frameActive)return;
   frameActive=active;signal(frame,Math.max(chapter,0));scheduleTip();
 },{threshold:[0,.50]}).observe(frame);
 schedule();
})();
