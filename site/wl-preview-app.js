'use strict';
const $=id=>document.getElementById(id);
const root=document.documentElement;
const motion=$('motion'), theme=$('theme'), filter=$('filter'), category=$('category');
const reduce=matchMedia('(prefers-reduced-motion: reduce)');
let customMotion=false;
function pause(paused){
 root.dataset.paused=String(paused);
 motion.setAttribute('aria-pressed',String(paused));
 motion.textContent=paused?'继续动效':'暂停动效';
}
pause(reduce.matches);
reduce.addEventListener('change',event=>{if(!customMotion)pause(event.matches)});
motion.addEventListener('click',()=>{customMotion=true;pause(root.dataset.paused!=='true')});
theme.addEventListener('click',()=>{
 const light=root.dataset.theme!=='light';
 root.dataset.theme=light?'light':'dark';
 theme.setAttribute('aria-pressed',String(light));
 theme.textContent=light?'深色预览':'浅色预览';
});
const grid=$('cards'), cards=[...grid.querySelectorAll('.plugin')];
const searchTool=$('search-tool'),searchToggle=$('search-toggle'),searchField=$('search-field');
const sort=$('sort'),sortOptions=$('sort-options');
const categoryButtons=[...category.querySelectorAll('button')];
const sortButtons=[...sortOptions.querySelectorAll('button')];
const collator=new Intl.Collator('zh-CN',{sensitivity:'base',numeric:true});
const name=card=>card.querySelector('h2').textContent;
let order='default';
function update(){
 const available=category.dataset.category==='available';
 const tokens=filter.value.toLocaleLowerCase().trim().split(/\s+/).filter(Boolean);
 let matches=0;
 cards.forEach(card=>{
  const shown=tokens.every(token=>card.dataset.search.toLocaleLowerCase().includes(token));
  card.hidden=!shown;
  matches+=Number(shown);
 });
 grid.hidden=available||matches===0;
 $('empty').hidden=available||matches!==0;
 $('available').hidden=!available||tokens.length!==0;
 $('available-empty').hidden=!available||tokens.length===0;
}
function setSearch(open, restore=false){
 searchTool.classList.toggle('open',open);
 searchToggle.setAttribute('aria-expanded',String(open));
 searchField.inert=!open;
 if(open)filter.focus({preventScroll:true});
 else{
  filter.value='';
  update();
  if(restore)searchToggle.focus();
 }
}
function setSort(open, restore=false){
 sort.setAttribute('aria-expanded',String(open));
 sortOptions.hidden=!open;
 if(open)sortButtons.find(b=>b.dataset.sort===order).focus();
 else if(restore)sort.focus();
}
sort.addEventListener('click',()=>setSort(sortOptions.hidden));
sortButtons.forEach(button=>button.addEventListener('click',()=>{
 order=button.dataset.sort;
 sortButtons.forEach(b=>b.setAttribute('aria-pressed',String(b===button)));
 const sorted=order==='default'?cards:[...cards].sort((a,b)=>collator.compare(name(a),name(b))*(order==='asc'?1:-1));
 grid.append(...sorted);
 setSort(false,true);
}));
document.addEventListener('pointerdown',event=>{
 if(!sortOptions.hidden&&!event.target.closest('.sort-wrap'))setSort(false);
});
document.addEventListener('keydown',event=>{
 if(event.key!=='Escape')return;
 if(!sortOptions.hidden){event.preventDefault();setSort(false,true);}
 else if(searchTool.contains(document.activeElement)&&searchTool.classList.contains('open')){event.preventDefault();setSearch(false,true);}
});
searchToggle.addEventListener('click',()=>setSearch(!searchTool.classList.contains('open'),true));
filter.addEventListener('input',update);
categoryButtons.forEach(button=>button.addEventListener('click',()=>{
 category.dataset.category=button.dataset.category;
 categoryButtons.forEach(b=>b.setAttribute('aria-pressed',String(b===button)));
 update();
}));
$('plugin-installed-count').textContent=String(cards.length);
const dialog=$('installDialog');
$('installAlt').addEventListener('click',()=>{if(!dialog.open)dialog.showModal()});
update();

// This is an in-page disclosure, not a modal or a separate route.
const overview=$('overview-switch'), chat=$('overview-chat'), plugins=$('overview-plugins');
const chatInput=$('chat-input'), chatForm=$('chat-form'), chatSend=$('chat-send'), chatLog=$('chat-log');
const drawer=$('plugin-drawer'),dock=$('plugin-dock'),pluginSummary=$('plugin-summary'),pluginHeaderTools=$('plugin-header-tools');
const chatUsage=$('chat-usage');
let settle=0;
function animateOverview(){
 clearTimeout(settle);
 overview.setAttribute('data-moving','');
 settle=setTimeout(()=>{
  overview.removeAttribute('data-moving');
  scrollToLatest();
 },reduce.matches?0:360);
}
function showDrawer(open){
 if((dock.dataset.drawer==='open')===open)return;
 animateOverview();
 if(!sortOptions.hidden)setSort(false);
 // Only the two panels change. The model turn and the wave renderer keep running.
 dock.dataset.drawer=open?'open':'closed';
 root.dataset.chatFolded=String(open);
 drawer.setAttribute('aria-expanded',String(open));
 drawer.setAttribute('aria-label',open?'收起插件抽屉':'展开插件抽屉');
 if((!open&&dock.contains(document.activeElement))||(open&&chat.contains(document.activeElement))){
  drawer.focus({preventScroll:true});
 }
 pluginSummary.hidden=!open;
 pluginHeaderTools.hidden=!open;
 chatUsage.hidden=open;
 if(open){setAddMenu(false);setModelPanel(false);setPolicyPanel(false);micNote.hidden=true;}
 document.dispatchEvent(new CustomEvent('loom:drawer',{detail:open}));
 plugins.inert=!open;
 chat.inert=open;
}
let dragStart=null, usedDrag=false;
drawer.addEventListener('pointerdown',event=>{
 if(!event.isPrimary||event.button!==0)return;
 dragStart=event.clientY;
 usedDrag=false;
 drawer.setPointerCapture(event.pointerId);
});
drawer.addEventListener('pointercancel',()=>{dragStart=null;usedDrag=false;});
drawer.addEventListener('pointerup',event=>{
 if(dragStart===null||!event.isPrimary)return;
 const delta=event.clientY-dragStart;
 dragStart=null;
 if(Math.abs(delta)<18)return;
 usedDrag=true;
 showDrawer(delta<0);
});
drawer.addEventListener('click',event=>{
 if(usedDrag&&event.detail!==0){usedDrag=false;return;}
 showDrawer(dock.dataset.drawer!=='open');
});
document.addEventListener('keydown',event=>{
 if(event.key!=='Escape'||event.isComposing||event.keyCode===229||event.defaultPrevented)return;
 if(dock.dataset.drawer==='open'){event.preventDefault();showDrawer(false);drawer.focus({preventScroll:true});}
});
const approvalDemo=$('chat-approval'), demoButton=$('chat-example'), stopDemo=$('chat-stop');
const addWrap=$('chat-add-wrap'),addToggle=$('chat-add'),addMenu=$('chat-add-menu'),micNote=$('chat-mic-note');
const modelPill=$('chat-model-pill'),modelPanel=$('chat-model-panel'), modelToggle=$('chat-model-choices-toggle');
const modelChoices=$('chat-model-choices');
const strengthSlider=$('chat-strength'), strengthReset=$('chat-strength-reset');
const strengthLevels=[['light','轻度'],['normal','标准'],['strong','强']];
const modelStorageKey='loom-overview-models-v1';
const defaultModels=[
 {key:'qwen-35b',name:'Qwen3.5-35B-A3B',id:'Qwen3.5-35B-A3B',endpoint:'',enabled:true},
 {key:'qwen-4b',name:'Qwen3.5-4B',id:'Qwen3.5-4B',endpoint:'',enabled:true}
];
function loadModelCatalog(){
 try{
  const stored=JSON.parse(localStorage.getItem(modelStorageKey));
  if(Array.isArray(stored?.models)&&stored.models.every(m=>m&&typeof m.key==='string'&&typeof m.name==='string'&&
    typeof m.id==='string'&&typeof m.endpoint==='string'&&typeof m.enabled==='boolean')){
   return {models:stored.models.slice(0,32),selected:stored.selected};
  }
 }catch{}
 return {models:defaultModels,selected:'qwen-35b'};
}
let {models,selected:modelId}=loadModelCatalog();
function saveModelCatalog(){
 try{localStorage.setItem(modelStorageKey,JSON.stringify({models,selected:modelId}));}catch{}
}
function syncModelLabels(){
 const [key,label]=strengthLevels[Number(strengthSlider.value)];
 const available=models.filter(m=>m.enabled);
 if(!available.some(m=>m.key===modelId))modelId=available[0]?.key??null;
 const model=available.find(m=>m.key===modelId)?.name??'未启用模型';
 if(root.dataset.chatStrength!==key)root.dataset.chatStrength=key;
 strengthSlider.setAttribute('aria-valuetext',label);
 $('chat-strength-title').textContent=label;
 $('chat-strength-name').textContent=label;
 $('chat-model-name').textContent=model;
 $('chat-model-current').textContent=model;
 modelPill.setAttribute('aria-label',model+'，'+label+'，模型与强度');
 Array.from(modelChoices.querySelectorAll('button')).forEach(button=>button.setAttribute('aria-pressed',String(button.dataset.model===modelId)));
}
function renderModelChoices(){
 modelChoices.replaceChildren();
 const available=models.filter(m=>m.enabled);
 for(const model of available){
  const button=document.createElement('button');
  button.type='button';
  button.dataset.model=model.key;
  button.textContent=model.name;
  button.addEventListener('click',()=>{
   modelId=model.key;
   syncModelLabels();
   saveModelCatalog();
   setModelChoices(false);
   modelToggle.focus({preventScroll:true});
  });
  modelChoices.append(button);
 }
 if(!available.length){
  const empty=document.createElement('p');
  empty.textContent='暂无启用的模型。可在设置中启用。';
  modelChoices.append(empty);
 }
 syncModelLabels();
}
function setModelChoices(open){
 modelChoices.hidden=!open;
 modelToggle.setAttribute('aria-expanded',String(open));
}
function setModelPanel(open,restore=false){
 modelPanel.hidden=!open;
 modelPill.setAttribute('aria-expanded',String(open));
 if(!open)setModelChoices(false);
 if(open){
  setAddMenu(false);
  setPolicyPanel(false);
  micNote.hidden=true;
  strengthSlider.focus({preventScroll:true});
 }else if(restore)modelPill.focus({preventScroll:true});
}
modelPill.addEventListener('click',()=>setModelPanel(modelPanel.hidden));
modelToggle.addEventListener('click',()=>{
 setModelChoices(modelChoices.hidden);
 if(!modelChoices.hidden)Array.from(modelChoices.querySelectorAll('button'))
  .find(b=>b.dataset.model===modelId)?.focus({preventScroll:true});
});
strengthSlider.addEventListener('input',syncModelLabels);
strengthReset.addEventListener('click',()=>{
 strengthSlider.value='1';
 syncModelLabels();
 strengthSlider.focus({preventScroll:true});
});
renderModelChoices();

const modelManager=$('chat-model-manager'),modelHome=$('chat-model-manager-home'),modelList=$('chat-model-manager-list');
const modelEditor=$('chat-model-editor'),modelNameField=$('chat-model-field-name'),modelIdField=$('chat-model-field-id');
const modelEndpointField=$('chat-model-field-endpoint'),modelEnabledField=$('chat-model-field-enabled'),modelError=$('chat-model-editor-error');
const modelGear=$('chat-model-settings'),modelAdd=$('chat-model-add');
let editingModel=null;
function renderModelManager(){
 modelList.replaceChildren();
 modelAdd.disabled=models.length>=32;
 for(const model of models){
  const row=document.createElement('div');
  row.className='model-manager-row';
  const info=document.createElement('div');
  const name=document.createElement('strong'),details=document.createElement('small');
  name.textContent=model.name;
  details.textContent=model.id+(model.endpoint?' · '+model.endpoint:'');
  info.append(name,details);
  const toggle=document.createElement('button');
  toggle.type='button';
  toggle.className='model-manager-toggle';
  toggle.textContent=model.enabled?'已启用':'已停用';
  toggle.setAttribute('aria-label','启用 '+model.name);
  toggle.setAttribute('aria-pressed',String(model.enabled));
  toggle.addEventListener('click',()=>{
   model.enabled=!model.enabled;
   toggle.textContent=model.enabled?'已启用':'已停用';
   toggle.setAttribute('aria-pressed',String(model.enabled));
   renderModelChoices();
   saveModelCatalog();
  });
  const edit=document.createElement('button');
  edit.type='button';
  edit.textContent='编辑';
  edit.setAttribute('aria-label','编辑 '+model.name);
  edit.addEventListener('click',()=>openModelEditor(model));
  row.append(info,toggle,edit);
  modelList.append(row);
 }
}
function openModelEditor(model){
 editingModel=model?.key??null;
 $('chat-model-editor-title').textContent=model?'编辑模型':'添加模型';
 modelNameField.value=model?.name??'';
 modelIdField.value=model?.id??'';
 modelEndpointField.value=model?.endpoint??'';
 modelEnabledField.checked=model?.enabled??true;
 modelError.hidden=true;
 modelHome.hidden=true;
 modelEditor.hidden=false;
 modelNameField.focus();
}
function showModelHome(focus=false){
 modelEditor.hidden=true;
 modelHome.hidden=false;
 renderModelManager();
 if(focus)modelAdd.focus();
}
modelGear.addEventListener('click',()=>{
 setModelChoices(false);
 showModelHome();
 if(!modelManager.open)modelManager.showModal();
});
$('chat-model-manager-close').addEventListener('click',()=>modelManager.close());
modelManager.addEventListener('close',()=>{
 modelEditor.reset();
 if(!modelPanel.hidden)modelGear.focus({preventScroll:true});
});
modelAdd.addEventListener('click',()=>openModelEditor());
$('chat-model-edit-cancel').addEventListener('click',()=>showModelHome(true));
modelEditor.addEventListener('submit',event=>{
 event.preventDefault();
 const name=modelNameField.value.trim(), id=modelIdField.value.trim(),endpoint=modelEndpointField.value.trim();
 const invalid=message=>{modelError.textContent=message;modelError.hidden=false;};
 if(!name||!id)return invalid('请填写显示名称和模型 ID。');
 if(endpoint){
  try{
   const url=new URL(endpoint);
   if(!['http:','https:'].includes(url.protocol)||url.username||url.password||url.search||url.hash)throw Error();
  }catch{return invalid('请输入 HTTP 或 HTTPS 地址，不要带密码、查询参数或片段。');}
 }
 if(!editingModel&&models.length>=32)return invalid('最多可添加 32 个模型。');
 if(models.some(m=>m.key!==editingModel && m.id===id && m.endpoint===endpoint))
  return invalid('已有相同模型 ID 和服务地址的配置。');
 const values={name,id,endpoint,enabled:modelEnabledField.checked};
 if(editingModel)Object.assign(models.find(m=>m.key===editingModel),values);
 else models.push({key:crypto.randomUUID(),...values});
 renderModelChoices();
 saveModelCatalog();
 showModelHome(true);
});
const policyToggle=$('chat-policy'),policyPanel=$('chat-policy-panel'), policyNote=$('chat-policy-note'), policyInfo=$('chat-policy-info');
const policyButtons=[...policyPanel.querySelectorAll('[data-policy]')];
let policy='ask';
function setPolicyPanel(open,restore=false){
 policyPanel.hidden=!open;
 policyToggle.setAttribute('aria-expanded',String(open));
 if(open){
  setAddMenu(false);
  setModelPanel(false);
  micNote.hidden=true;
  policyButtons.find(b=>b.dataset.policy===policy).focus({preventScroll:true});
 }else{
  policyNote.hidden=true;
  policyInfo.setAttribute('aria-expanded','false');
  if(restore)policyToggle.focus({preventScroll:true});
 }
}
policyToggle.addEventListener('click',()=>setPolicyPanel(policyPanel.hidden));
policyButtons.forEach(button=>button.addEventListener('click',()=>{
 policy=button.dataset.policy;
 policyToggle.textContent=button.querySelector('b').textContent;
 policyButtons.forEach(b=>b.setAttribute('aria-pressed',String(b===button)));
 setPolicyPanel(false,true);
}));
policyInfo.addEventListener('click',()=>{
 policyNote.hidden=!policyNote.hidden;
 policyInfo.setAttribute('aria-expanded',String(!policyNote.hidden));
});
let micTimer=0;
function setAddMenu(open,restoreFocus=false){
 addMenu.hidden=!open;
 addToggle.setAttribute('aria-expanded',String(open));
 if(open&&!demoButton.disabled)demoButton.focus({preventScroll:true});
 if(restoreFocus)addToggle.focus({preventScroll:true});
}
addToggle.addEventListener('click',()=>{setPolicyPanel(false);setAddMenu(addMenu.hidden);});
document.addEventListener('pointerdown',event=>{
 if(!addMenu.hidden&&!addWrap.contains(event.target))setAddMenu(false);
 if(!modelManager.open&&!modelPanel.hidden&&!modelPanel.contains(event.target)&&!modelPill.contains(event.target))setModelPanel(false);
 if(!policyPanel.hidden&&!policyPanel.contains(event.target)&&!policyToggle.contains(event.target))setPolicyPanel(false);
 if(!micNote.hidden&&!$('chat-mic').contains(event.target))micNote.hidden=true;
});
chatForm.addEventListener('keydown',event=>{
 if(event.key==='Escape'&&!policyPanel.hidden){
  event.preventDefault();
  setPolicyPanel(false,true);
 }else if(event.key==='Escape'&&!modelPanel.hidden){
  event.preventDefault();
  if(!modelChoices.hidden){setModelChoices(false);modelToggle.focus({preventScroll:true});}
  else setModelPanel(false,true);
 }else if(event.key==='Escape'&&!addMenu.hidden){
  event.preventDefault();
  setAddMenu(false,true);
 }
});
$('chat-mic').addEventListener('click',()=>{
 clearTimeout(micTimer);
 micNote.hidden=!micNote.hidden;
 if(!micNote.hidden)micTimer=setTimeout(()=>{micNote.hidden=true;},2400);
});
const examplePrompt='在发布清单里找一下回滚步骤。';
const sampleSearchReply='这是模拟回复，未检索任何文件。可使用「工作区检索审阅」查看带来源的示例。';
let turn='idle', turnTimer=0, pendingSearch=false;
root.dataset.waveState='idle';
function syncSend(){chatSend.disabled=turn!=='idle'||!chatInput.value.trim();}
function setTurn(next){
 turn=next;
 root.dataset.waveState=next;
 approvalDemo.hidden=next!=='approval';
 stopDemo.hidden=next==='idle';
 chatSend.hidden=next!=='idle';
 demoButton.disabled=next!=='idle';
 addToggle.disabled=next!=='idle';
 if(next!=='idle'){setModelPanel(false);setPolicyPanel(false);}
 policyToggle.disabled=next!=='idle';
 modelPill.disabled=next!=='idle';
 syncSend();
 document.dispatchEvent(new CustomEvent('loom:turn',{detail:next}));
}
let followChat=true;
const atChatBottom=()=>chatLog.scrollHeight-chatLog.clientHeight-chatLog.scrollTop<=20;
function scrollToLatest(){
 if(followChat&&!chatLog.hidden)chatLog.scrollTop=chatLog.scrollHeight;
}
chatLog.addEventListener('scroll',()=>{
 if(!overview.hasAttribute('data-moving'))followChat=atChatBottom();
},{passive:true});
// Keep the last message in view when confirmation or the plugin drawer
// changes the available height, without interrupting a reader up-thread.
new ResizeObserver(scrollToLatest).observe(chatLog);
// A UI-only estimate of visible demo text. The prototype has no tokenizer or model usage.
const demoTokens={user:0,reply:0}, formatTokens=new Intl.NumberFormat('zh-CN');
const contextMeter=$('chat-context-meter'), contextMax=Number(contextMeter.getAttribute('aria-valuemax'));
function refreshContextMeter(){
 // The mock retains the visible transcript. This is not provider-measured context.
 const estimated=demoTokens.user+demoTokens.reply;
 const used=Math.min(contextMax,estimated), fill=100*used/contextMax;
 $('chat-context-used').textContent=formatTokens.format(estimated);
 $('chat-context-fill').setAttribute('stroke-dasharray',fill+' 100');
 contextMeter.setAttribute('aria-valuenow',String(used));
 contextMeter.setAttribute('aria-valuetext','约 '+formatTokens.format(estimated)+' / '+formatTokens.format(contextMax)+' Token，示例容量');
}
function addDemoUsage(kind,text){
 let eastAsian=0,other=0;
 for(const char of text){
  if(/[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}\p{Script=Hangul}]/u.test(char))eastAsian++;
  else other++;
 }
 demoTokens[kind]+=eastAsian+Math.ceil(other/4);
 $(kind==='user'?'chat-input-tokens':'chat-output-tokens').textContent=formatTokens.format(demoTokens[kind]);
 refreshContextMeter();
}
function addTurnLine(kind,text){
 followChat=kind==='user'||chatLog.hidden||atChatBottom();
 const line=document.createElement('p'); line.className='chat-'+kind;line.textContent=text;
 chatLog.hidden=false;
 chatLog.append(line);
 document.dispatchEvent(new CustomEvent('loom:message',{detail:{kind,node:line,text}}));
 scrollToLatest();
}
function finishDemo(text,countsAsOutput=false){
 clearTimeout(turnTimer);
 setTurn('idle');
 if(text){
  addTurnLine('reply',text);
  if(countsAsOutput)addDemoUsage('reply',text);
 }
 if(dock.dataset.drawer!=='open')chatInput.focus({preventScroll:true});
}
function cancelDemo(report){
 if(turn==='idle')return;
 finishDemo(report?'已停止演示。':null);
}
function startDemo(prompt, search){
 if(!prompt||turn!=='idle'||dock.dataset.drawer==='open')return;
 const risky=/删除|写入|覆盖|编辑|修改|上传|联网|访问外部|执行命令/.test(prompt);
 const needsApproval=policy==='ask' ? search||risky : policy==='risk'&&risky;
 pendingSearch=search;
 $('chat-approval-title').textContent=search?'允许检索工作区？':'允许本轮模拟操作？';
 $('chat-approval-detail').textContent=search?'演示中会模拟查阅发布清单，不会读取真实文件。':'仅演示确认流程，不会访问网络或更改文件。';
 addTurnLine('user',prompt);
 addDemoUsage('user',prompt);
 setTurn('work');
 turnTimer=setTimeout(()=>{
  if(turn!=='work')return;
  if(needsApproval){
   setTurn('approval');
  }else{
   finishDemo(search?sampleSearchReply:'这是一条示例回复。没有向模型发送消息。',true);
  }
 },needsApproval?2250:2850);
}
chatInput.addEventListener('input',syncSend);
chatInput.addEventListener('keydown',event=>{
 if(event.key==='Enter'&&!event.shiftKey&&!event.isComposing&&event.keyCode!==229){
  event.preventDefault();
  if(!document.dispatchEvent(new CustomEvent('loom:composer-enter',{cancelable:true})))return;
  if(!chatSend.disabled)chatForm.requestSubmit();
 }
});
chatForm.addEventListener('submit',event=>{
 event.preventDefault();
 const prompt=chatInput.value.trim();
 if(!prompt||turn!=='idle'||dock.dataset.drawer==='open')return;
 if(!document.dispatchEvent(new CustomEvent('loom:submit',{cancelable:true,detail:prompt})))return;
 chatInput.value='';
 startDemo(prompt,/检索|搜索|查找|工作区|发布清单/.test(prompt));
});
demoButton.addEventListener('click',()=>{
 setAddMenu(false);
 if(!document.dispatchEvent(new CustomEvent('loom:review',{cancelable:true})))return;
 chatInput.focus({preventScroll:true});
 startDemo(examplePrompt,true);
});
stopDemo.addEventListener('click',()=>{if(document.dispatchEvent(new CustomEvent('loom:cancel',{cancelable:true})))cancelDemo(true);});
$('approve-demo').addEventListener('click',()=>{
 if(turn!=='approval'||!document.dispatchEvent(new CustomEvent('loom:approve',{cancelable:true})))return;
 setTurn('work');
 turnTimer=setTimeout(()=>{
  if(turn==='work')finishDemo(pendingSearch?sampleSearchReply:'已完成模拟。未访问网络或更改真实文件。',true);
 },2100);
});
$('deny-demo').addEventListener('click',()=>{
 if(turn==='approval'&&document.dispatchEvent(new CustomEvent('loom:deny',{cancelable:true})))finishDemo(pendingSearch?'未执行检索。':'未执行本轮模拟操作。');
});
