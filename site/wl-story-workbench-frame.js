'use strict';
(()=>{
 const $=id=>document.getElementById(id), html=document.documentElement;
 if(new URLSearchParams(location.search).has('theater'))html.dataset.theater='';
 const log=$('chat-log'),reduce=matchMedia('(prefers-reduced-motion: reduce)');
 if(html.dataset.chatFolded==='true')$('plugin-drawer').click();
 const prompt='用三份资料做一份可复核的项目周报。编号写法不同，重复签收只算一次。要有出处；不改原文件，也不要发送。';
 const el=(tag,text,cls)=>{const n=document.createElement(tag);if(cls)n.className=cls;if(text)n.textContent=text;return n};
 const user=el('p',prompt,'chat-user');
 function group(title){
   const part=el('section',null,'tour-group');
   part.append(el('p',title,'tour-group-label'));
   return part;
 }
 function activity(target,{id,icon,title,state,body,code,kind}){
   const n=el('div',null,'tour-node');n.id=id;if(kind)n.dataset.kind=kind;
   const h=el('div',null,'tour-node-head');
   h.append(el('span',icon,'tour-node-icon'),el('strong',title),el('span',state,'tour-node-state'));
   n.append(h);if(body)n.append(el('p',body));if(code)n.append(el('code',code));
   target.append(n);return n;
 }
 const prose1=el('p','我会先区分进度和验收：同一事项在两张表中可能有不同写法，也可能被签收两次。不能直接数行。','tour-prose');
 const first=group('准备与取证'), second=group('创建、试跑与调用');
 const plan=activity(first,{id:'dsh-plan',icon:'✦',title:'思考摘要',state:'计划',body:'这轮要交付周报草稿，不改变源文件。用事项编号对齐进度和验收，两边一致的直接引用；不一致的回查纪要。',kind:'plan'});
 const permission=activity(first,{id:'dsh-permission',icon:'✓',title:'读取范围已确认',state:'允许一次',body:'仅限当前选中的 3 份资料；无发送和写入权限。'});
 const read=activity(first,{id:'dsh-read',icon:'↳',title:'读取进度表',state:'待执行',body:'筛出当周标记完成的事项，保留原编号。',code:'progress.csv → 事项编号 / 进度'});
 const search=activity(first,{id:'dsh-search',icon:'↳',title:'检索验收记录',state:'待执行',body:'独立提取正式签收记录，不直接使用进度表的状态作为验收证据。',code:'acceptance.md → 第 3–13 行 / 签收记录'});
 const prose2=el('p','文件插件已经读到了进度和签收记录。要把两边的事项一一对上，我会新建一个只读对账插件，先用样例验证。','tour-prose');
 const create=activity(second,{id:'dsh-create',icon:'✦',title:'创建插件 · 验收对账',state:'已生成声明',body:'先规范化编号，再合并同一事项的签收；未签收进入待处理，保留输入行号。',code:'weekly-reconcile / 0.1-demo · fixture:read'});
 const trial=activity(second,{id:'dsh-trial',icon:'↳',title:'沙盒试跑 · 验证规则',state:'通过',body:'t_11 与 T 11 只算一次；没有正式签收的事项不计入已验收。未批准的调用会被拒绝。'});
 const permit=activity(second,{id:'dsh-permit',icon:'✓',title:'试用范围已确认',state:'允许一次',body:'只处理选定的三份样例，不联网、不写回、不安装。'});
 const reconcile=activity(second,{id:'dsh-reconcile',icon:'↳',title:'调用 验收对账',state:'运行中',body:'LLM 将这一批资料和已确认的统计口径交给新插件。',code:'weekly-reconcile.run({ batch: "weekly-sample", mode: "read-only" })'});
 const verify=activity(second,{id:'dsh-verify',icon:'✓',title:'核验插件回执',state:'通过',body:'等待对账插件返回数据与来源。'});
 const generate=activity(second,{id:'dsh-generate',icon:'✦',title:'生成周报草稿',state:'生成中',body:'根据核对后的记录写出已验收、待处理和下周重点，并标注来源。'});
 const bridgeReply=el('p','','tour-prose');bridgeReply.id='bridge-reply';
 const dock=$('plugin-dock'), drawer=$('plugin-drawer'), cards=$('cards');
 const fileCard=cards.querySelector('[data-search*="workspace-extensions"]');
 fileCard.id='sample-file-card';
 fileCard.querySelector('h2').textContent='工作区文件';
 fileCard.querySelector('h2').title='工作区文件 · 已读取 3 份样例';
 const pluginCard=fileCard.cloneNode(true);pluginCard.id='generated-plugin';
 pluginCard.dataset.search='验收对账 weekly-reconcile';
 const pluginTitle=pluginCard.querySelector('h2');pluginTitle.textContent='验收对账';
 pluginCard.querySelector('img').src='./wl-story-workbench-reconcile.svg';
 cards.prepend(pluginCard);
 const drawerNote=el('aside',null,'tour-drawer-note');
 const drawerNoteTitle=el('strong'),drawerNoteCopy=el('p');
 drawerNote.id='tour-drawer-note';drawerNote.append(drawerNoteTitle,drawerNoteCopy);
 drawerNote.hidden=true;cards.before(drawerNote);
 // Decorative catalog: never joins the prototype card list, counts, or filters.
 const catalog=el('div',null,'tour-plugin-catalog');
 catalog.setAttribute('aria-hidden','true');
 const glyphs=[
  'M5 6h14v12H5zM5 10h14M10 10v8',
  'M7 4h7l4 4v12H7zM14 4v5h4M10 13h5m-5 3h5',
  'M5 17V7m0 10h14m-10-3 3-4 3 2 3-5',
  'M5 8l7-4 7 4-7 4zM5 12l7 4 7-4M5 16l7 4 7-4',
  'M8 12h8m-6-4H7a4 4 0 0 0 0 8h3m4-8h3a4 4 0 0 1 0 8h-3',
  'M7 6h10v12H7zM4 10h3m10 0h3m-16 4h3m10 0h3M10 3v3m4-3v3m-4 12v3m4-3v3',
  'M4 8V5h4m8 0h4v3m0 8v3h-4m-8 0H4v-3m4-4h8',
  'M9 6 4 12l5 6m6-12 5 6-5 6m-2-13-2 14',
  'M5 5h5v5H5zm9 0h5v5h-5zM5 14h5v5H5zm9 0h5v5h-5z'
 ];
 for(let i=0;i<48;i++){
   const tile=el('span',null,'tour-plugin-silhouette');
   const icon=document.createElementNS('http://www.w3.org/2000/svg','svg');
   icon.setAttribute('viewBox','0 0 24 24');
   const mark=document.createElementNS(icon.namespaceURI,'path');
   mark.setAttribute('d',glyphs[(i*5+Math.floor(i/7))%glyphs.length]);
   const lines=el('span',null,'tour-plugin-lines');lines.append(el('i'),el('i'));
   icon.append(mark);tile.append(icon,lines);catalog.append(tile);
 }
 cards.append(catalog);
 const previewTiles=[...catalog.children];
 // Fill the last line too, without changing the real extension set.
 function fitCatalog(){
   if(catalog.hidden||!cards.clientWidth)return;
   const gridStyle=getComputedStyle(cards);
   const columns=gridStyle.gridTemplateColumns.split(/\s+/).filter(v=>v.endsWith('px')).length;
   if(!columns)return;
   const used=[...cards.querySelectorAll(':scope > .plugin:not([hidden])')].length;
   const gap=parseFloat(gridStyle.rowGap)||0,row=parseFloat(gridStyle.gridAutoRows)||65;
   const half=dock.parentElement.clientHeight/2;
   const usable=half-dock.querySelector('.plugin-dock-head').offsetHeight-drawerNote.offsetHeight-26;
   const rows=Math.max(1,Math.min(5,Math.floor((usable+gap)/(row+gap))));
   const amount=Math.max(0,columns*rows-used);
   previewTiles.forEach((tile,i)=>{tile.hidden=i>=amount;});
 }
 new ResizeObserver(fitCatalog).observe(cards);


 const drawerNotes={
   3:['工作区文件 · 读取资料','先调用已有扩展，取得进度表、验收记录和纪要。读取之后，还缺统一编号和去重的能力。'],
   4:['验收对账 · 按需创建','Loom 为这次任务补上新扩展：统一编号，合并重复签收，并保留每项出处。'],
   5:['验收对账 · 试跑通过','先用样例检验：同一事项不重复计数，没签收的不算已验收。'],
   7:['验收对账 · 正在运行','AI 把本轮资料和对账口径交给扩展。扩展只读核对，生成可供 AI 使用的结果。'],
   8:['验收对账 · 结果已返回','扩展返回 10 项已验收、2 项待处理，以及对应的来源行号。Loom 用这些结果写周报。']
 };
 function explainDrawer(step){
   const note=drawerNotes[step];drawerNote.hidden=!note;catalog.hidden=!note;
   for(const card of cards.querySelectorAll(':scope > .plugin')){
     const use=step===3&&card===fileCard||step>=4&&card===pluginCard?'focus':card===fileCard?'support':'idle';
     card.dataset.tourRelevance=use;
   }
   fileCard.removeAttribute('aria-describedby');pluginCard.removeAttribute('aria-describedby');
   if(!note)return;
   drawerNoteTitle.textContent=note[0];drawerNoteCopy.textContent=note[1];
   drawerNote.dataset.linked=step===3?'existing':'generated';
   (step===3?fileCard:pluginCard).setAttribute('aria-describedby',drawerNote.id);
 }

 let spec=null,result=null,runs=0,drawerJob=0,cursorJob=0;
 function nativeDrawer(open){
   // Use the v83 handler but leave the half-height surface mounted for both directions.
   dock.toggleAttribute('data-story-visible',open);
   if((dock.dataset.drawer==='open')!==open)drawer.click();
 }
 function presentDrawer(step){
   explainDrawer(step);
   const statuses={4:'临时声明',5:'试跑通过',7:'运行中',8:'已回传'};
   pluginCard.hidden=step<4;fitCatalog();
   pluginCard.dataset.demoState=step===7?'running':step===4?'draft':'ready';
   pluginTitle.title='验收对账 · '+(statuses[step]||'示例插件');
   pluginCard.querySelector('i').title=statuses[step]||'示例插件';
   $('plugin-installed-count').textContent=step>=4?'5':'4';
   $('plugin-instance-count').textContent=step>=7?'1':'0';
   $('plugin-running-count').textContent=step===7?'1':'0';
 }
 function revealDrawer(step,previous){
   clearTimeout(drawerJob);clearTimeout(cursorJob);
   if(step<3||step>8||step===6){nativeDrawer(false);return;}
   function open(){
     if(shown!==step)return;
     presentDrawer(step);nativeDrawer(true);
     if(!reduce.matches)cursorJob=setTimeout(()=>point(step>previous),460);
   }
   if(step===7&&previous===6&&!reduce.matches){
     nativeDrawer(false);
     drawerJob=setTimeout(open,650);
   }else open();
 }
 function receipt(r){return r?r.accepted.length+' 项已验收 · '+r.pending.length+' 项待处理 · 去重 '+r.duplicates.length+' 条':'等待插件试跑回执';}
 function ensureResult(){
   if(result)return result;
   spec??=LoomCase.draft();
   if(!LoomCase.validate())throw Error('演示插件的试跑没有通过');
   result=LoomCase.execute(spec,true);html.dataset.sampleRuns=String(++runs);
   const a=result;
   bridgeReply.textContent=bridgeText();
   label(verify,'通过',receipt(a)+'；验收记录 L12–13 为 T-11 重复项。'+a.pending.map(x=>x.id+' · 纪要 L'+x.note.line).join('；')+'。');
   chunks[0].text=a.rawReceipts+' 条签收记录在统一编号后对应 '+a.accepted.length+' 项，重复的 '+a.duplicates[0].id+' 只计一次。已验收以插件回执中的原记录为准。';
   chunks[1].text=a.pending.map(x=>x.id+' '+x.note.detail).join('；')+'。这两项单列，不计入已验收。';
   return a;
 }
 const fold=el('div','已完成 · 读取、插件试跑与本轮对账','tour-fold');
 fold.append(el('span','过程已收起'));fold.id='dsh-fold';

 const sections=[
  ['已验收 · 10 项','验收以签收清单为准。进度表里标记完成的 12 项中，T-08 和 T-12 还没有正式签收，所以没有计入本周已验收。','进度表 L2–13 · 验收记录 L3–13 · 插件回执 R01'],
  ['待处理 · 2 项','T-08 等待测试复核，复核通过后再更新验收状态。T-12 等待负责人确认，收到确认前单独保留，不并入完成统计。','会议纪要 L4–5'],
  ['下周重点','优先安排 T-08 的测试复核，跟进 T-12 的负责人确认；两项验收完成后，再同步进度表和下一版周报。','会议纪要 L6']
 ];
 const report=el('section',null,'tour-answer');report.id='dsh-report';
 report.append(el('h2','项目周报'));
 const chunks=sections.map(([title,text,source],i)=>{
   const part=el('section'), line=el('p',''),ref=el('span',source,'tour-source');
   ref.dataset.source=String(i);
   part.append(el('h3',title),line,ref);report.append(part);
   return {part,line,ref,text};
 });
 const footer=el('small','草稿待审阅 · 未发送 · 未修改原资料','tour-result-note');report.append(footer);

 // Real consecutive transcript nodes are mounted once. Scrolling backwards
 // only hides the not-yet-reached nodes; it never substitutes a new dashboard.
 const order=[user,fold,prose1,first,prose2,second,bridgeReply,report];log.replaceChildren(...order);log.hidden=false;
 let shown=-1,streamToken=0,streamTimer=0,foldTimer=0,scrollFrame=0,textTimer=0;
 let endingNonce=0,endingFolded=false,endingAck=0;
 let draftNonce=0,draftComplete=false,draftAck=0;
 let active=false,typed=false,typeStarted=false;
 const input=$('chat-input'),composer=$('chat-form');
 const scripted=new Map([prose1,plan.querySelector('p'),prose2,create.querySelector('p')].map(n=>[n,n.textContent]));
 function restoreProse(){
   for(const [node,full] of scripted){node.textContent=full;delete node.dataset.writing;}
   delete bridgeReply.dataset.writing;
   if(result)bridgeReply.textContent=bridgeText();
 }
 function bridgeText(){
   const a=result;
   return a?'对账插件已回传：'+receipt(a)+'。'+a.duplicates[0].id+' 的两个写法只计一次；'+a.pending.map(x=>x.id+' '+x.note.detail+'（纪要 L'+x.note.line+'）').join('，')+'。':'';
 }
 function playLines(nodes,after){
   const epoch=streamToken;
   if(reduce.matches){after?.();return;}
   const payload=nodes.map(n=>[n,n===bridgeReply?bridgeText():scripted.get(n)]);
   for(const [n] of payload)n.textContent='';
   let line=0,start=0;
   function tick(){
    if(epoch!==streamToken)return;
    if(!active){textTimer=setTimeout(tick,150);return;}
    const [node,full]=payload[line];
    if(!full){after?.();return;}
    node.dataset.writing='';
    start=Math.min(full.length,start+5);
    node.textContent=full.slice(0,start);follow();
    if(start<full.length){
      textTimer=setTimeout(tick,/[。；，]$/.test(node.textContent)?85:38);return;
    }
    delete node.dataset.writing;
    if(++line>=payload.length){after?.();return;}
    start=0;textTimer=setTimeout(tick,130);
   }
   textTimer=setTimeout(tick,100);
 }
 // Brief, visible pauses in the simulated run, without restarting on scroll.
 function waitBeat(node,status,ms,next){
   if(reduce.matches){next();return;}
   const epoch=streamToken,state=node.querySelector('.tour-node-state');
   label(node,status);state.dataset.waiting='';
   let elapsed=0,t0=performance.now();
   function tick(){
     if(epoch!==streamToken)return;
     const now=performance.now();
     if(active&&!document.hidden)elapsed+=Math.min(now-t0,85);
     t0=now;
     if(elapsed<ms){textTimer=setTimeout(tick,45);return;}
     delete state.dataset.waiting;
     next();
   }
   textTimer=setTimeout(tick,45);
 }
 function typePrompt(){
   if(shown!==0||!active||typeStarted||typed)return;
   typeStarted=true;
   const epoch=streamToken,glyphs=Array.from(prompt);
   if(reduce.matches){input.value=prompt;typed=true;$('chat-send').disabled=false;point();return;}
   composer.dataset.demoTyping='';let i=0;
   function write(){
    if(epoch!==streamToken||shown!==0)return;
    if(!active){textTimer=setTimeout(write,150);return;}
    input.value+=glyphs[i++];
    input.scrollTop=input.scrollHeight;
    if(i===glyphs.length){
      delete composer.dataset.demoTyping;typed=true;$('chat-send').disabled=false;point(true);return;
    }
    const c=glyphs[i-1];
    textTimer=setTimeout(write,/[。；，、]/.test(c)?95:19+(i%7)*3);
   }
   textTimer=setTimeout(write,220);
 }
 function follow(){
  const end=log.scrollHeight-log.clientHeight;
  if(end<=0||Math.abs(end-log.scrollTop)<1||scrollFrame)return;
  if(reduce.matches){log.scrollTop=end;return;}
  let last=0,position=log.scrollTop;
  const tick=now=>{
   scrollFrame=0;
   if(!active||document.hidden||!log.clientHeight)return;
   const bottom=Math.max(0,log.scrollHeight-log.clientHeight);
   if(Math.abs(position-log.scrollTop)>2)position=log.scrollTop;
   const diff=bottom-position;
   if(Math.abs(diff)<1){log.scrollTop=bottom;return;}
   const dt=last?Math.min(35,now-last):16;last=now;
   const move=Math.min(Math.abs(diff),Math.max(.75,Math.min(dt*1.35,Math.abs(diff)*(1-Math.exp(-dt/105)))));
   position+=Math.sign(diff)*move;log.scrollTop=position;
   scrollFrame=requestAnimationFrame(tick);
  };
  scrollFrame=requestAnimationFrame(tick);
 }
 function finalText(){
  delete report.dataset.streaming;
  for(const {part,line,ref,text} of chunks){part.hidden=false;line.textContent=text;ref.hidden=false;delete line.dataset.writing;}
 }
 function acknowledgeDraft(){
   if(shown!==9||!active||!draftComplete||!draftNonce||draftAck===draftNonce)return;
   draftAck=draftNonce;
   parent.postMessage({kind:'loom-weekly-draft-ready',step:9,draftNonce},location.origin);
 }
 function finishDraft(){
   draftComplete=true;delete report.dataset.streaming;label(generate,'已生成');acknowledgeDraft();
 }
 function stream(animate){
  footer.hidden=true;report.dataset.streaming='';
  if(!animate||reduce.matches){finalText();finishDraft();return;}
  chunks.forEach(({part,line,ref})=>{part.hidden=true;line.textContent='';ref.hidden=true;delete line.dataset.writing;});
  let i=0,n=0;const epoch=streamToken;
  function write(){
   if(epoch!==streamToken||shown!==9)return;
   if(!active){streamTimer=setTimeout(write,150);return;}
   const {part,line,ref,text}=chunks[i];part.hidden=false;line.dataset.writing='';
   n=Math.min(text.length,n+7);line.textContent=text.slice(0,n);follow();
   if(n===text.length){
     delete line.dataset.writing;ref.hidden=false;follow();i++;n=0;
     if(i===chunks.length){finishDraft();return;}
     streamTimer=setTimeout(write,260);
   }else streamTimer=setTimeout(write,55);
  }
  streamTimer=setTimeout(write,110);
 }
 function label(node,state,body){
   node.querySelector('.tour-node-state').textContent=state;
   if(body)node.querySelector('p').textContent=body;
 }

 // The demonstration cursor moves between DOM anchors but never clicks.
 const p=el('div',null,'tour-pointer');p.setAttribute('aria-hidden','true');
 const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('viewBox','0 0 30 30');
 const shape=(tag,attrs)=>{
   const n=document.createElementNS(svg.namespaceURI,tag);
   for(const [k,v] of Object.entries(attrs))n.setAttribute(k,v);
   svg.append(n);
 };
 shape('circle',{cx:15,cy:15,r:12,fill:'#0b2132','fill-opacity':'.92',stroke:'#79d6ff','stroke-width':'2'});
 shape('path',{d:'M15 1v5m0 18v5M1 15h5m18 0h5',stroke:'#79d6ff','stroke-width':'1.6','stroke-linecap':'round'});
 shape('circle',{cx:15,cy:15,r:3.3,fill:'#edfbff'});
 p.append(svg);document.body.append(p);
 let pointerCurrent=null,pointerGoal=null,pointerFrame=0,pointerLast=0;
 function renderPointer(pos){
   p.style.transform='translate3d('+pos[0].toFixed(2)+'px,'+pos[1].toFixed(2)+'px,0)';
 }
 function slidePointer(now){
   pointerFrame=0;
   if(!pointerCurrent||!pointerGoal||!active||document.hidden){pointerLast=0;return;}
   const dt=pointerLast?Math.min(now-pointerLast,40):16;pointerLast=now;
   const gain=1-Math.exp(-dt/80);
   const dx=pointerGoal[0]-pointerCurrent[0],dy=pointerGoal[1]-pointerCurrent[1];
   if(Math.hypot(dx,dy)<.45){pointerCurrent=[...pointerGoal];renderPointer(pointerCurrent);pointerLast=0;return;}
   pointerCurrent[0]+=dx*gain;pointerCurrent[1]+=dy*gain;
   renderPointer(pointerCurrent);pointerFrame=requestAnimationFrame(slidePointer);
 }
 function movePointer(x,y){
   pointerGoal=[x,y];
   if(!pointerCurrent||reduce.matches||!p.classList.contains('shown')){
     pointerCurrent=[x,y];renderPointer(pointerCurrent);
   }else if(!pointerFrame&&Math.hypot(x-pointerCurrent[0],y-pointerCurrent[1])>=.45)pointerFrame=requestAnimationFrame(slidePointer);
   p.classList.add('shown');
 }
 let target=null,focusTarget=null,lastAnchor='',anchorWatch=0,lastMotion='';
 const setFocus=node=>{if(focusTarget===node)return;focusTarget?.classList.remove('tour-focus');focusTarget=node;focusTarget?.classList.add('tour-focus');};
 const rectArray=r=>[r.left,r.top,r.right,r.bottom].map(Math.round);
 function occupiedRects(){
   const clip=log.getBoundingClientRect(),occupied=[];
   const rows=[...log.children].flatMap(item=>item.matches('.tour-group')?[...item.children]:[item]);
   for(const item of rows){
     if(!item.getClientRects().length)continue;
     const r=rectArray(item.getBoundingClientRect());
     r[0]=Math.max(r[0],Math.ceil(clip.left));r[2]=Math.min(r[2],Math.floor(clip.right));
     r[1]=Math.max(r[1],Math.ceil(clip.top));r[3]=Math.min(r[3],Math.floor(clip.bottom));
     if(r[0]<r[2]&&r[1]<r[3])occupied.push(r);
   }
   for(const item of [composer,$('chat-approval'),dock.querySelector('.plugin-dock-head'),...cards.children]){
     if(item?.getClientRects().length)occupied.push(rectArray(item.getBoundingClientRect()));
   }
   return occupied;
 }
 function shareAnchor(rect){
   if(html.hasAttribute('data-theater')||!active)return;
   const bounds=rect?rectArray(rect):null,occupied=bounds?occupiedRects():[];
   const viewport=[innerWidth,innerHeight],lane=rectArray(composer.getBoundingClientRect()),key=JSON.stringify([shown,bounds,occupied,viewport,lane]);
   if(key===lastAnchor)return;
   lastAnchor=key;
   parent.postMessage({kind:'loom-weekly-anchor',step:shown,bounds,occupied,viewport,lane},location.origin);
 }
 const selectors=['#chat-send','#dsh-plan .tour-node-head','#approve-demo','#sample-file-card','#generated-plugin','#generated-plugin','#approve-demo','#generated-plugin','#generated-plugin','#dsh-report h2','#dsh-report .tour-source[data-source="2"]'];
 function point(ping=false){
  const next=shown===0&&!typed?input:shown===7&&dock.dataset.drawer==='closed'?document.querySelector('#dsh-reconcile .tour-node-head'):shown===9&&report.hidden?generate.querySelector('.tour-node-head'):document.querySelector(selectors[shown]);
  if(!next||!next.getClientRects().length){target?.classList.remove('tour-target');target=null;setFocus(null);p.classList.remove('shown');shareAnchor(null);return;}
  const b=next.getBoundingClientRect(),lr=log.getBoundingClientRect();
  if(next.closest('.plugin')&&(b.top>=innerHeight-12||b.bottom<=0)){setFocus(null);p.classList.remove('shown');shareAnchor(null);return;}
  if(log.contains(next)&&(b.bottom<lr.top||b.top>lr.bottom)){setFocus(null);p.classList.remove('shown');shareAnchor(null);return;}
  if(target!==next){target?.classList.remove('tour-target');next.classList.add('tour-target');target=next;}
  const focus=next.closest('#dsh-report,.tour-node,.chat-approval,.chat-form')??next;
  setFocus(focus);
  let spotlight=focus.getBoundingClientRect();
  if(log.contains(focus))spotlight={left:spotlight.left,right:spotlight.right,top:Math.max(lr.top,spotlight.top),bottom:Math.min(lr.bottom,spotlight.bottom)};
  shareAnchor(next.closest('.plugin')&&!drawerNote.hidden?null:spotlight);
  const mid=next.tagName==='BUTTON',card=next.closest('.plugin');
  const cx=card?b.right-12:b.left+(mid?b.width*.59:Math.min(b.width+6,b.width*.89+9));
  const cy=b.top+(mid||card?b.height*.55:Math.min(14,b.height*.68));
  const x=Math.max(0,Math.min(innerWidth-30,Math.round(cx-15)));
  const y=Math.max(0,Math.min(innerHeight-30,Math.round(cy-15)));
  movePointer(x,y);
  if(ping&&!reduce.matches){p.classList.remove('ping');void p.offsetWidth;p.classList.add('ping');}
 }
 function acknowledgeEnding(){
   if(shown!==10||!active||!endingFolded||!endingNonce||endingAck===endingNonce)return;
   const wanted=endingNonce;
   let stableFrames=0;
   const settle=()=>{
     if(shown!==10||!active||wanted!==endingNonce||endingAck===wanted)return;
     if(scrollFrame||pointerFrame)stableFrames=0;else stableFrames++;
     if(stableFrames<3){requestAnimationFrame(settle);return;}
     endingAck=wanted;
     parent.postMessage({kind:'loom-weekly-ending-ready',step:10,endingNonce:wanted},location.origin);
   };
   requestAnimationFrame(settle);
 }
 function show(step){
  if(!Number.isInteger(step)||step<0||step>=selectors.length||step===shown)return;
  const previous=shown;shown=step;endingFolded=false;draftComplete=false;html.dataset.storyStep=String(step);
  streamToken++;clearTimeout(streamTimer);clearTimeout(foldTimer);clearTimeout(textTimer);
  delete composer.dataset.demoTyping;restoreProse();
  for(const state of log.querySelectorAll('[data-waiting]'))delete state.dataset.waiting;
  target?.classList.remove('tour-target');target=null;setFocus(null);lastMotion='';
  if(step===0){typed=false;typeStarted=false;}
  input.value='';
  if(step>=4&&step<=10)spec??=LoomCase.draft();
  if(step===5)label(trial,LoomCase.validate()?'4 项通过':'失败');
  if(step>=8)ensureResult();
  revealDrawer(step,previous);
  user.hidden=step===0;prose1.hidden=step<1;first.hidden=step<1;
  permission.hidden=step<3;read.hidden=step<3;search.hidden=step<3;
  prose2.hidden=step<3;second.hidden=step<4;
  create.hidden=step<4;trial.hidden=step<5;permit.hidden=step<7;
  reconcile.hidden=step<7;verify.hidden=step<8;generate.hidden=step<9;bridgeReply.hidden=step<8;
  report.hidden=step<9;fold.hidden=true;footer.hidden=step!==10;
  label(read,'完成','返回 12 项标记完成的事项，保留编号与原始行号。');
  label(search,'完成','返回 11 条签收记录；还没有统一编号或去重。');
  label(reconcile,step>=8?'完成':'运行中',step>=8?receipt(result):'LLM 已发出本轮只读调用，等待结构化结果。');
  label(plan,step>1?'已梳理':'计划');
  label(generate,step===10?'完成':'生成中');
  if(step===1&&step>previous&&!reduce.matches){
   const summary=plan.querySelector('p');
   prose1.textContent='';summary.textContent='';
   waitBeat(plan,'思考中',850,()=>{
     label(plan,'梳理中');playLines([prose1,summary],()=>label(plan,'已梳理'));
   });
  }
  if(step===3&&step>previous)playLines([prose2]);
  if(step===4&&step>previous)playLines([create.querySelector('p')]);
  if(step===9){
   if(step>previous&&!reduce.matches){
     // Do not render a stale completed draft when going back/forward quickly.
     for(const {part,line,ref} of chunks){part.hidden=true;line.textContent='';ref.hidden=true;}
     footer.hidden=true;report.hidden=true;
     playLines([bridgeReply],()=>{
       waitBeat(generate,'整理中',640,()=>{
         label(generate,'生成中');report.hidden=false;stream(true);follow();point();
       });
     });
   }else stream(false);
  }
  if(step===10){
   finalText();
   const collapse=()=>{
     if(shown!==10)return;
     first.hidden=true;second.hidden=true;fold.hidden=false;endingFolded=true;
     requestAnimationFrame(()=>{follow();point();acknowledgeEnding();});
   };
   if(reduce.matches)collapse();else foldTimer=setTimeout(collapse,1550);
  }
  const ask=step===2||step===6;
  const state=ask?'approval':step>=1&&step<10?'work':'idle';
  html.dataset.waveState=state;
  $('chat-stop').hidden=state==='idle';$('chat-send').hidden=state!=='idle';$('chat-send').disabled=step!==0||!typed;
  $('chat-approval').hidden=!ask;
  $('chat-approval-title').textContent=step===6?'允许试用新建的「验收对账」插件？':'允许读取选定的 3 份资料？';
  $('chat-approval-detail').textContent=step===6?'仅本轮只读运行，范围限所选三份资料；不写入、不联网。':'progress.csv · acceptance.md · meeting.md · 仅本轮读取。';
  requestAnimationFrame(()=>{if(step===shown){follow();point(step>previous);}});
 }
 // Measure movement, not only resizes: transitions can translate the entire panel
 // without changing the observed log height. The focus outline belongs to the card.
 function watchAnchor(){
   anchorWatch=0;
   if(!active||document.hidden)return;
   const focus=focusTarget?.getBoundingClientRect(),anchor=target?.getBoundingClientRect(),clip=log.getBoundingClientRect();
   const drawerBounds=dock.dataset.drawer==='open'?rectArray(dock.getBoundingClientRect()):null;
   const motion=JSON.stringify([innerWidth,innerHeight,focus&&rectArray(focus),anchor&&rectArray(anchor),rectArray(clip),drawerBounds]);
   if(motion!==lastMotion){lastMotion=motion;point();}
   anchorWatch=requestAnimationFrame(watchAnchor);
 }
 function syncAnchorWatch(){
   if(!active||document.hidden){cancelAnimationFrame(anchorWatch);anchorWatch=0;cancelAnimationFrame(pointerFrame);pointerFrame=0;pointerLast=0;return;}
   if(!anchorWatch){lastMotion='';anchorWatch=requestAnimationFrame(watchAnchor);}
 }
 document.addEventListener('visibilitychange',syncAnchorWatch);
 addEventListener('message',e=>{
  if(e.origin!==location.origin||e.source!==parent||e.data?.kind!=='loom-weekly-step')return;
  const fresh=!active&&e.data.active!==false;
  active=e.data.active!==false;endingNonce=e.data.endingNonce||0;draftNonce=e.data.draftNonce||0;show(e.data.step);typePrompt();syncAnchorWatch();acknowledgeDraft();acknowledgeEnding();
  if(fresh){lastAnchor='';requestAnimationFrame(()=>point());}
 });
 addEventListener('resize',()=>{follow();point();});
 log.addEventListener('scroll',()=>point(),{passive:true});
 new ResizeObserver(()=>{follow();point();}).observe(log);
 let refreshAnchor=0;
 new MutationObserver(()=>{
   if(!active||refreshAnchor)return;
   refreshAnchor=requestAnimationFrame(()=>{refreshAnchor=0;point();});
 }).observe(log,{subtree:true,childList:true,characterData:true,attributes:true,attributeFilter:['hidden']});
 document.querySelector('.window').inert=true;
 show(0);
})();
