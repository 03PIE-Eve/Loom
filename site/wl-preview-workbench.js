'use strict';
(()=>{
 const panel=$('wb-panel'), body=$('wb-panel-body'), box=$('wb-dialog'), dialogBody=$('wb-dialog-body');
 const page=panel.closest('.page'), sessionToggle=$('wb-sessions-toggle');
 const sessionPanel=$('wb-sessions-panel'), sessionBody=$('wb-sessions-body');
 const toolbar=[...document.querySelectorAll('.wb-tools [data-wb-panel]')], chips=$('wb-draft'), menu=$('wb-command');
 const scopes=['整个工作区','release/','docs/'];
 const releasePath='release/发布清单.md';
 const incidentPrompt='安装 Loom 新版后，Workspace Extensions 插件没能加载。请查发布清单，给我回滚顺序和回滚后的验证项，标出来源行号。不要改文件。';
 const liveSourceNote='实际读取原型站点内的发布清单；未访问你的本机文件，回答由规则整理，未调用模型。';
 const files=[
  {path:'release/发布清单.md',lines:['Loom 发布清单','安装包：loom-win-x64.zip','校验：先核对 SHA-256','回滚：停用当前扩展，安装上一版并重启工作台。','回滚后确认扩展加载成功，再打开原会话。']},
  {path:'release/校验说明.txt',lines:['下载对应版本的安装包与 .sha256 文件。','核对文件摘要后再安装。']},
  {path:'docs/部署指南.md',lines:['Loom 部署指南','安装 AI 扩展后，先在模型设置里选择本机端点。','旧版本回滚时先退出工作台，备份工作区。']},
  {path:'docs/工作台示意.png',image:'./assets/ela.png'}
 ];
 const workspaces=[{id:'release',name:'Loom 发布工作区',parent:''},{id:'design',name:'界面设计',parent:''},{id:'motion',name:'动效',parent:'design'}];
 const workspaceName=id=>workspaces.find(space=>space.id===id)?.name||'未分组';
 const archive=makeSession(), seed=makeSession('示例：初次使用 Loom');
 const motionSample=makeSession('示例：输入框入场');motionSample.workspace='motion';
 motionSample.nodes=[sampleLine('user','输入框入场应该多长？'),sampleLine('reply','这一版用 1 秒从模糊变清晰。')];
 seed.nodes=[sampleLine('user','Loom 的 AI 扩展如何打开？'),sampleLine('reply','安装并启用 LLM 扩展后，可以从 AI 页签开始直接问答。')];
 seed.tokens={user:13,reply:27};seed.pinned=true;
 const agentExample=makeSession('示例：Agent 查回滚步骤');agentExample.pinned=true;
 const sessions=[archive,seed,agentExample,motionSample];
 let current=archive, panelKind=null, anchor=null, filePath=null, lineNumber=0, reportId=null;
 let sessionsOpen=false;
 let queuedCommand=null, commandIndex=0, activeReview=null, reviewTimer=0, chosenAttachment=null, dialogReturn=null, fileReadSource=null;
 let showArchived=false, sessionQuery='', catalogMode='flat', manualOrder=false, taskRun=null;
 let workspaceFilter='*', rowMenu=null, sessionFiltersOpen=false;const sessionGroupOpen=new Map(), foldedSections=new Set();
 const built=(tag,text,cls)=>{const el=document.createElement(tag);if(text!==undefined)el.textContent=text;if(cls)el.className=cls;return el;};
 function sampleLine(kind,text){const el=document.createElement('p');el.className='chat-'+kind;el.textContent=text;markMessage(el,kind,text);return el;}
 function markMessage(node,kind,text){
  node.dataset.wbMessage ||= crypto.randomUUID();node.dataset.wbKind=kind;node.dataset.wbText=text;
  if(kind==='reply'&&!node.querySelector('[data-wb-branch]')){
   const b=document.createElement('button');b.type='button';b.className='wb-branch';b.dataset.wbBranch=node.dataset.wbMessage;b.textContent='从此处分支';
   node.append(b);
  }
 }
 document.addEventListener('loom:message',e=>{
  const {kind,node,text}=e.detail;markMessage(node,kind,text);
  if(kind==='user')current.lastActivity=Date.now();
 });
 function makeSession(title='新会话'){
  return {key:crypto.randomUUID(),title,nodes:[],reports:[],tokens:{user:0,reply:0},draft:'',attachment:null,scope:null,archived:false,pinned:false,summary:false,lastActivity:0,readArtifacts:[],workspace:'release'};
 }
 function button(label,fn,cls='',title=''){
  const b=built('button',label,cls);b.type='button';if(title)b.title=title;b.addEventListener('click',fn);return b;
 }
 function small(text){return built('p',text,'wb-fine');}
 function actions(...els){const row=built('div',undefined,'wb-actions');row.append(...els);return row;}
 function metadata(fields){
  const dl=built('dl',undefined,'wb-meta');
  for(const [label,value] of fields){const row=built('div');row.append(built('dt',label),built('dd',value));dl.append(row);}
  return dl;
 }
 function focusInput(){chatInput.focus({preventScroll:true});}
 function updateCounts(){
  const n=current.reports.length,c=$('wb-report-count');c.hidden=!n;c.textContent=String(n);
  c.parentElement.setAttribute('aria-label',n?'交付物（'+n+' 项）':'交付物');
 }
 function titleFrom(text){if(current.title==='新会话')current.title=text.slice(0,24);}
 function saveSession(){
  current.nodes=[...chatLog.children];current.draft=chatInput.value;current.tokens={...demoTokens};current.attachment=chosenAttachment;
 }
 function restoreSession(next){
  current=next;chatLog.replaceChildren(...current.nodes);chatInput.value=current.draft;chosenAttachment=current.attachment;
  Object.assign(demoTokens,current.tokens);
  $('chat-input-tokens').textContent=formatTokens.format(demoTokens.user);$('chat-output-tokens').textContent=formatTokens.format(demoTokens.reply);
  refreshContextMeter();followChat=true;scrollToLatest();renderDraft();syncSend();updateCounts();
 }
 function jumpToMessage(messageId){
  const target=[...chatLog.children].find(node=>node.dataset.wbMessage===messageId);
  if(!target)return;
  followChat=false;
  target.tabIndex=-1;
  target.focus({preventScroll:true});
  target.scrollIntoView({block:'nearest'});
  target.dataset.wbHighlight='true';
  setTimeout(()=>delete target.dataset.wbHighlight,1400);
 }
 function changeSession(next,messageId=null){
  if(turn!=='idle')return;
  saveSession();restoreSession(next);
  hidePanel();
  if(sessionsOpen){rowMenu=null;renderSessions();}
  if(messageId)requestAnimationFrame(()=>{if(current===next)jumpToMessage(messageId);});
  else focusInput();
 }
 function branchAt(messageId){
  if(turn!=='idle')return;
  saveSession();
  const at=current.nodes.findIndex(n=>n.dataset.wbMessage===messageId&&n.dataset.wbKind==='reply');
  if(at<0)return;
  const source=current,next=makeSession(source.title+' · 分支');next.workspace=source.workspace;
  const prefix=source.nodes.slice(0,at+1);
  next.nodes=prefix.map(node=>node.cloneNode(true));
  const retained=new Set(prefix.map(node=>node.dataset.reportId).filter(Boolean));
  next.reports=source.reports.filter(report=>retained.has(report.id));
  const reads=new Set(prefix.flatMap(node=>[...node.querySelectorAll('[data-wb-read-artifact]')].map(b=>b.dataset.wbReadArtifact)));
  next.readArtifacts=source.readArtifacts.filter(read=>reads.has(read.id));
  next.tokens={user:0,reply:0};
  for(const node of prefix){
   if(!node.dataset.wbKind)continue;
   const n=node.dataset.wbText||'', han=(n.match(/[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}\p{Script=Hangul}]/gu)||[]).length;
   next.tokens[node.dataset.wbKind]+=han+Math.ceil(([...n].length-han)/4);
  }
  next.lastActivity=Date.now();sessions.unshift(next);changeSession(next,messageId);
 }
 function createSession(title){
  if(turn!=='idle')return;
  const next=makeSession(title);next.workspace=workspaceFilter==='*'?current.workspace:workspaceFilter;next.lastActivity=Date.now();
  sessions.unshift(next);changeSession(next);
 }
 function hidePanel(restore=false){
  const previousAnchor=anchor;
  panel.inert=true;panel.hidden=true;panelKind=null;delete page.dataset.wbRight;
  toolbar.forEach(b=>b.setAttribute('aria-expanded','false'));
  if(restore&&previousAnchor)previousAnchor.focus({preventScroll:true});
 }
 function showPanel(kind,focus=true){
  if(dock.dataset.drawer==='open')return;
  if(kind!==panelKind)body.scrollTop=0;
  panelKind=kind;anchor=toolbar.find(b=>b.dataset.wbPanel===kind);
  page.dataset.wbRight='open';panel.hidden=false;panel.inert=false;
  $('wb-panel-title').textContent=kind==='files'?'工作区文件':'交付物';
  toolbar.forEach(b=>b.setAttribute('aria-expanded',String(b===anchor)));
  if(kind==='files')renderFiles();
  if(kind==='reports')renderReports();
  if(focus)$('wb-panel-close').focus({preventScroll:true});
 }
 sessionToggle.addEventListener('click',()=>{
  if(dock.dataset.drawer==='open')return;
  sessionsOpen=!sessionsOpen;
  sessionPanel.hidden=!sessionsOpen;sessionPanel.inert=!sessionsOpen;
  sessionToggle.setAttribute('aria-expanded',String(sessionsOpen));
  sessionToggle.title=sessionsOpen?'收起会话侧栏':'展开会话侧栏';
  if(sessionsOpen){page.dataset.wbOpen='left';renderSessions();}
  else{delete page.dataset.wbOpen;rowMenu=null;}
 });
 toolbar.forEach(b=>b.addEventListener('click',()=>{
  if(panelKind===b.dataset.wbPanel){hidePanel(true);return;}
  showPanel(b.dataset.wbPanel);
 }));
 $('wb-panel-close').addEventListener('click',()=>hidePanel(true));
 panel.addEventListener('keydown',e=>{if(e.key==='Escape'){e.preventDefault();hidePanel(true);}});
 sessionPanel.addEventListener('keydown',e=>{
  const settings=sessionBody.querySelector('.wb-session-settings-toggle[aria-expanded="true"]');
  if(e.key==='Escape'&&settings){e.preventDefault();settings.click();settings.focus({preventScroll:true});}
 });
 document.addEventListener('loom:drawer',e=>{
  sessionPanel.inert=e.detail||!sessionsOpen;
  if(e.detail){hidePanel();hideCommands();if(box.open)box.close();}
 });

 function options(items,selected,name){
  const select=built('select');select.setAttribute('aria-label',name);
  for(const [value,caption] of items){const option=built('option',caption);option.value=value;select.append(option);}
  select.value=selected;return select;
 }
 const workspaceOptions=(all)=>[
  ...(all?[['*','全部工作区']]:[]),...workspaces.map(g=>[g.id,g.name]),['','未分组']
 ];
 function withinWorkspace(s){return workspaceFilter==='*'||s.workspace===workspaceFilter;}
 function sessionGlyph(kind){
  const paths={
   compose:'M13 6H6a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-7M9 15l1-4 7-7 3 3-7 7-4 1Z',
   search:'M10.5 17a6.5 6.5 0 1 0 0-13 6.5 6.5 0 0 0 0 13Zm5-2 4 4',
   folder:'M4 19h15a1 1 0 0 0 1-1V9a1 1 0 0 0-1-1h-7l-2-3H4a1 1 0 0 0-1 1v12a1 1 0 0 0 1 1Z',
   filter:'M4 7h16M7 12h10m-7 5h4',
   settings:'M9.5 4.6 10 2.7h4l.5 1.9 1.9 1.1 1.9-.55 2 3.45-1.4 1.4v2.2l1.4 1.4-2 3.45-1.9-.55-1.9 1.1-.5 1.9h-4l-.5-1.9-1.9-1.1-1.9.55-2-3.45 1.4-1.4v-2.2l-1.4-1.4 2-3.45 1.9.55z M14.6 11.1a2.6 2.6 0 1 0-5.2 0 2.6 2.6 0 0 0 5.2 0Z',
   pin:'M12 18v4m-5-4h10l-2-4V7l2-2H7l2 2v7l-2 4Z',
   archive:'M5 9v10h14V9M3 5h18v4H3V5Zm7 7h4',
   history:'M4 7v5h5M4 12a8 8 0 1 1 2 5m6-9v5l3 2'
  };
  const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
  svg.setAttribute('viewBox','0 0 24 24');svg.setAttribute('aria-hidden','true');svg.classList.add('wb-session-glyph');
  const path=document.createElementNS(svg.namespaceURI,'path');path.setAttribute('d',paths[kind]);svg.append(path);return svg;
 }
 function navButton(label,action,glyph,classes=''){
  const b=button(label,action,'wb-session-nav '+classes);
  if(glyph)b.prepend(sessionGlyph(glyph));
  return b;
 }
 function renderSessions(){
  saveSession();const previousScroll=sessionBody.querySelector('.wb-session-list')?.scrollTop||0;
  const stack=built('div',undefined,'wb-stack wb-session-layout wb-session-quiet'), controls=built('div',undefined,'wb-session-controls');
  const isIdle=turn==='idle', bar=built('div',undefined,'wb-session-iconbar');
  const iconButton=(label,fn,glyph,cls='')=>{
   const b=navButton('',fn,glyph,'wb-session-icon '+cls);
   b.setAttribute('aria-label',label);b.title=label;return b;
  };
  const add=iconButton('新建会话',()=>createSession(),'compose');
  add.disabled=!isIdle;
  const query=iconButton('搜索会话',showContentSearch,'search');
  query.title='搜索会话（'+(navigator.platform?.toLowerCase().includes('mac')?'⌘ K':'Ctrl+K')+'）';
  query.setAttribute('aria-keyshortcuts','Control+K Meta+K');
  const settings=built('div',undefined,'wb-session-settings');settings.id='wb-session-settings';settings.hidden=true;
  const gear=iconButton('会话设置',()=>setSettings(settings.hidden),'settings','wb-session-settings-toggle');
  gear.setAttribute('aria-expanded','false');gear.setAttribute('aria-controls',settings.id);
  gear.classList.toggle('is-browsing-archive',showArchived);
  function setSettings(open){settings.hidden=!open;gear.setAttribute('aria-expanded',String(open));}
  bar.append(add,query,gear);controls.append(bar,settings);
  const toggleFilters=navButton('视图与筛选',()=>{
   sessionFiltersOpen=!sessionFiltersOpen;filters.hidden=!sessionFiltersOpen;
   toggleFilters.setAttribute('aria-expanded',String(sessionFiltersOpen));
  },'filter');
  toggleFilters.setAttribute('aria-expanded',String(sessionFiltersOpen));toggleFilters.setAttribute('aria-controls','wb-session-filters');
  const filters=built('div',undefined,'wb-session-extra');filters.id='wb-session-filters';filters.hidden=!sessionFiltersOpen;
  const workspace=options(workspaceOptions(true),workspaceFilter,'选择工作区');
  const manage=button('管理',showWorkspaceManager);manage.disabled=!isIdle;
  workspace.addEventListener('change',()=>{workspaceFilter=workspace.value;rowMenu=null;renderSessions();});
  filters.append(splitRow(workspace,manage));
  const search=built('input');search.placeholder='筛选会话标题';search.setAttribute('aria-label','搜索会话标题');search.value=sessionQuery;filters.append(search);
  const view=options([['flat','平铺'],['workspace','按工作区'],['tree','按工作区树']],catalogMode,'会话视图');
  const sort=options([['recent','最近提问'],['manual','手动排序']],manualOrder?'manual':'recent','会话排序');
  filters.append(splitRow(view,sort));
  const list=built('div',undefined,'wb-list wb-session-list');list.setAttribute('aria-label','会话列表');
  const archived=navButton(showArchived?'返回活跃会话':'已归档',()=>{
   showArchived=!showArchived;rowMenu=null;renderSessions();
   sessionBody.querySelector('.wb-session-settings-toggle').focus({preventScroll:true});
  },'archive');
  const history=navButton('切换任务历史…',()=>{
   setSettings(false);gear.focus({preventScroll:true});showHistoryPicker();
  },'history');
  settings.append(archived,history,toggleFilters,filters);
  stack.append(controls,list);sessionBody.replaceChildren(stack);
  search.addEventListener('input',()=>{sessionQuery=search.value;rowMenu=null;fill();});
  view.addEventListener('change',()=>{catalogMode=view.value;rowMenu=null;fill();});
  sort.addEventListener('change',()=>{manualOrder=sort.value==='manual';rowMenu=null;fill();});
  function section(key,title){
   const group=built('details',undefined,'wb-session-section'),head=built('summary',title);
   group.open=!foldedSections.has(key);group.append(head);
   group.addEventListener('toggle',()=>{if(group.open)foldedSections.delete(key);else foldedSections.add(key);});
   list.append(group);return group;
  }
  function fill(){
   const scroll=list.scrollTop;list.replaceChildren();
   const q=sessionQuery.trim().toLocaleLowerCase();
   const visible=sessions.filter(s=>withinWorkspace(s)&&s.archived===showArchived&&(!q||s.title.toLocaleLowerCase().includes(q)))
    .sort((a,b)=>Number(b.pinned)-Number(a.pinned)||(manualOrder?0:b.lastActivity-a.lastActivity));
   if(showArchived){
    const old=section('archived','已归档');
    visible.forEach(s=>old.append(sessionRow(s)));
    if(!visible.length)old.append(small('没有匹配的归档会话。'));
   }else{
    const pinned=visible.filter(s=>s.pinned),main=visible.filter(s=>!s.pinned);
    if(pinned.length){
     const sectionPinned=section('pinned','置顶');
     pinned.forEach(s=>sectionPinned.append(sessionRow(s,'pinned')));
    }
    const groupList=section('workspaces','工作区');
    const known=workspaces.filter(g=>workspaceFilter==='*'||g.id===workspaceFilter);
    const tree=catalogMode==='tree';
    const presentations=items=>items.forEach(g=>{
     const group=built('details',undefined,'wb-session-group');
     const summary=built('summary',g.name);summary.prepend(sessionGlyph('folder'));
     group.open=sessionGroupOpen.get(g.id)??(catalogMode!=='flat'||workspaceFilter!=='*');
     group.append(summary);
     summary.addEventListener('click',()=>sessionGroupOpen.set(g.id,!group.open));
     const slot=built('div',undefined,'wb-list wb-session-nested');
     main.filter(s=>s.workspace===g.id).forEach(s=>slot.append(sessionRow(s,'workspace')));
     if(tree)presentInto(known.filter(child=>child.parent===g.id),slot);
     if(g.id==='release')slot.append(navButton('浏览工作区文件',()=>showPanel('files'),'folder','wb-session-file'));
     if(!slot.childElementCount)slot.append(small('暂无会话。'));
     group.append(slot);targetGroups.append(group);
    });
    let targetGroups=groupList;
    function presentInto(items,parent){const previous=targetGroups;targetGroups=parent;presentations(items);targetGroups=previous;}
    presentInto(tree?known.filter(g=>!known.some(parent=>parent.id===g.parent)):known,groupList);
    if(!known.length)groupList.append(small('当前没有命名工作区。'));
    const recent=section('recent',manualOrder?'会话列表':'最近会话');
    const flat=catalogMode==='flat'?main:main.filter(s=>!s.workspace);
    flat.forEach(s=>recent.append(sessionRow(s)));
    if(!flat.length)recent.append(small(catalogMode==='flat'?'没有其他会话。':'已按工作区显示。'));
   }
   if(!isIdle)list.append(small('停止或结束当前运行后可切换会话。'));
   list.scrollTop=scroll;
  }
  function sessionRow(s,zone='list'){
   const rowKey=s.key+'@'+zone;
   const wrap=built('div',undefined,'wb-session-item'),row=built('div',undefined,'wb-session-row'), extra=built('div',undefined,'wb-row-menu');
   const title=button(s.title+(s===current&&!isIdle?' · 运行中':''),()=>changeSession(s),s===current?'is-current':'');
   if(s.pinned)title.prepend(sessionGlyph('pin'));
   title.title=s.title;title.disabled=!isIdle;if(s===current)title.setAttribute('aria-current','true');
   const more=button('⋯',()=>toggleMenu(rowKey===rowMenu?null:rowKey),'wb-row-more');
   more.setAttribute('aria-label','会话操作：'+s.title);more.setAttribute('aria-expanded',String(rowMenu===rowKey));more.disabled=!isIdle;
   row.append(title,more);wrap.append(row);
   extra.hidden=rowMenu!==rowKey;extra.dataset.wbRow=rowKey;
   extra.append(actions(
    button('重命名',()=>editSession(s)),
    button(s.pinned?'取消置顶':'置顶',()=>{s.pinned=!s.pinned;rowMenu=null;fill();}),
    button(s.archived?'恢复':'归档',()=>{s.archived=!s.archived;rowMenu=null;fill();}),
    button('上移',()=>moveSession(s,-1)),button('下移',()=>moveSession(s,1))
   ));
   const move=options(workspaceOptions(false),s.workspace,'移到工作区');
   move.addEventListener('change',()=>{s.workspace=move.value;rowMenu=null;fill();});
   const moveLabel=built('label','移到工作区');moveLabel.append(move);extra.append(moveLabel);
   wrap.append(extra);wrap.addEventListener('contextmenu',e=>{if(isIdle){e.preventDefault();toggleMenu(rowKey);}});
   return wrap;
  }
  function toggleMenu(key){
   rowMenu=key;
   for(const menu of list.querySelectorAll('.wb-row-menu')){
    menu.hidden=menu.dataset.wbRow!==key;
    menu.previousElementSibling.querySelector('.wb-row-more').setAttribute('aria-expanded',String(!menu.hidden));
   }
  }
  fill();list.scrollTop=previousScroll;
 }
 function splitRow(...els){const row=built('div',undefined,'wb-session-split');row.append(...els);return row;}
 function editSession(s){
  const form=built('form',undefined,'wb-stack'),field=built('input');
  field.required=true;field.maxLength=52;field.value=s.title;field.setAttribute('aria-label','会话标题');
  const save=button('保存',()=>{},'wb-primary');save.type='submit';form.append(field,actions(save));
  form.addEventListener('submit',e=>{e.preventDefault();if(field.value.trim()){s.title=field.value.trim();box.close();rowMenu=null;renderSessions();}});
  openDialog('重命名会话','会话',form);field.focus();
 }
 function moveSession(s,delta){
  const ordered=sessions.filter(item=>item.workspace===s.workspace&&item.archived===s.archived&&item.pinned===s.pinned);
  const peer=ordered[ordered.indexOf(s)+delta];if(!peer)return;
  const i=sessions.indexOf(s),j=sessions.indexOf(peer);
  [sessions[i],sessions[j]]=[sessions[j],sessions[i]];manualOrder=true;renderSessions();
 }
 function showContentSearch(){
  if(dock.dataset.drawer==='open')showDrawer(false);
  saveSession();
  const stack=built('div',undefined,'wb-stack'), input=built('input'), results=built('div',undefined,'wb-list wb-content-results');
  input.placeholder='搜索会话标题或消息';input.setAttribute('aria-label','搜索会话标题或消息');
  results.setAttribute('aria-label','正文搜索结果');
  function fill(){
   results.replaceChildren();
   const q=input.value.trim().toLocaleLowerCase();if(!q){results.append(small('输入关键词后可定位到原消息。'));return;}
   let n=0;
   for(const s of sessions){
    if(!withinWorkspace(s)||s.archived!==showArchived)continue;
    if(n<30&&s.title.toLocaleLowerCase().includes(q)){
     n++;const titleHit=button('',()=>{if(turn!=='idle')return;box.close();changeSession(s);});
     titleHit.disabled=turn!=='idle';titleHit.append(built('strong',s.title),built('small','会话标题'));results.append(titleHit);
    }
    for(const node of s.nodes){
     const content=node.dataset.wbText, match=content?.toLocaleLowerCase().indexOf(q)??-1;
     if(match<0||n>=30)continue;
     n++;
     const begin=Math.max(0,match-18), sample=(begin?'…':'')+content.slice(begin,begin+92);
     const hit=button('',()=>{if(turn!=='idle')return;box.close();changeSession(s,node.dataset.wbMessage);});
     hit.disabled=turn!=='idle';hit.append(built('strong',s.title),built('small',(node.dataset.wbKind==='user'?'提问 · ':'回答 · ')+sample));results.append(hit);
    }
   }
   if(!n)results.append(small('没有匹配的消息。'));
  }
  input.addEventListener('input',fill);fill();
  stack.append(input,small((workspaceFilter==='*'?'全部工作区':workspaceName(workspaceFilter))+' · '+(showArchived?'已归档':'活跃会话')),results);
  openDialog('搜索会话','会话',stack);input.focus();
 }
 function showWorkspaceManager(){
  const stack=built('div',undefined,'wb-stack'), list=built('div',undefined,'wb-list');
  function edit(g){
   const form=built('form',undefined,'wb-stack'),field=built('input'),caption=built('label','工作区名称');caption.append(field);
   field.required=true;field.maxLength=42;field.value=g?.name||'';
   const save=button('保存',()=>{},'wb-primary');save.type='submit';form.append(caption,actions(button('返回',showWorkspaceManager),save));
   form.addEventListener('submit',e=>{
    e.preventDefault();const name=field.value.trim();if(!name)return;
    if(g)g.name=name;else{const id=crypto.randomUUID();workspaces.push({id,name,parent:''});workspaceFilter=id;}
    box.close();renderSessions();
   });
   openDialog(g?'重命名工作区':'新建工作区','工作区管理',form);field.focus();
  }
  for(const g of workspaces)list.append(button('重命名 · '+g.name,()=>edit(g)));
  stack.append(list,actions(button('＋ 新建工作区',()=>edit(null),'wb-primary')));
  openDialog('管理工作区','会话',stack);
 }
 function showHistoryPicker(){
  const stack=built('div',undefined,'wb-stack');
  stack.append(small('原生客户端支持切换本机任务历史目录。本原型仅展示入口，不会打开你的文件夹。'));
  stack.append(metadata([['当前历史','Loom 示例任务历史']]),actions(button('返回会话',()=>box.close(),'wb-primary')));
  openDialog('切换任务历史','本机历史',stack);
 }
 function findFile(path){return files.find(x=>x.path===path);}
 function viewFile(path,line=0,report=null){
  filePath=path;lineNumber=line;fileReadSource=report;showPanel('files');
 }
 function renderFiles(){
  const stack=built('div',undefined,'wb-stack'), search=built('input'), list=built('div',undefined,'wb-list');
  search.placeholder='搜索文件名或正文';search.setAttribute('aria-label','搜索示例文件');
  function fill(){
   list.replaceChildren();
   const q=search.value.trim().toLowerCase();
   const matches=files.filter(f=>!q||f.path.toLowerCase().includes(q)||f.lines?.some(l=>l.toLowerCase().includes(q)));
   for(const f of matches)list.append(button(f.path,()=>viewFile(f.path),f.path===filePath?'is-current':''));
   if(!matches.length)list.append(small('没有匹配的示例文件。'));
  }
  search.addEventListener('input',fill);fill();stack.append(search,list);
  const source=fileReadSource?.source;
  const f=source?.path===filePath?source:findFile(filePath);
  if(f){
   stack.append(built('strong',f.path));
   if(f.image){const img=built('img',undefined,'wb-preview-image');img.src=f.image;img.alt='示例图片';stack.append(img);}
   else{
    const rows=built('div',undefined,'wb-file-lines');
    f.lines.forEach((text,i)=>{
     const row=built('div',undefined,'wb-file-line');
     row.dataset.hit=String(i+1===lineNumber);
     if(i+1===lineNumber)row.setAttribute('aria-label','命中第 '+lineNumber+' 行');
     row.append(built('span',String(i+1)),built('span',text));
     rows.append(row);
    });stack.append(rows);
   }
   const att=button('加入本轮',()=>{setAttachment({label:f.path,kind:f.image?'图片':'文档',file:f.path});hidePanel();focusInput();},'wb-primary');
   att.disabled=turn!=='idle';
   const controls=actions(att);
   if(!f.image&&fileReadSource&&current.reports.includes(fileReadSource)){
    const read=button('申请读取节录',()=>requestRead(f,lineNumber,fileReadSource));read.disabled=turn!=='idle';controls.append(read);
   }
   if(!f.image)controls.append(button('审阅示例变更',()=>showFileChanges(f)));
   stack.append(controls);
  }else stack.append(small('选择文件可预览或加入本轮。'));
  body.replaceChildren(stack);
 }
 function exportMarkdown(report){
  const lines=['# '+report.title,'',report.summary,'','目录：'+report.scope,'模型：'+report.model,'查询：'+report.query,'','## 命中',
   ...report.hits.map(hit=>'- '+hit.path+(hit.line?':'+hit.line:'')+' '+hit.text),'',report.source?liveSourceNote:'原型示例数据，未读取真实工作区。'];
  const url=URL.createObjectURL(new Blob([lines.join('\n')],{type:'text/markdown;charset=utf-8'}));
  const link=built('a');link.href=url;link.download='loom-review.md';document.body.append(link);link.click();link.remove();setTimeout(()=>URL.revokeObjectURL(url),1000);
 }
 function printReport(report){
  const print=built('article',undefined,'wb-print'),heading=built('h1',report.title);
  print.append(heading,built('p',report.summary),built('p',report.scope+' · '+report.model+' · '+report.query));
  for(const hit of report.hits)print.append(built('p',hit.path+':'+hit.line+'  '+hit.text));
  print.append(small(report.source?liveSourceNote:'Loom 原型示例数据，不含真实工作区文件。'));
  document.body.append(print);
  window.addEventListener('afterprint',()=>print.remove(),{once:true});window.print();
 }
 function renderReports(){
  const stack=built('div',undefined,'wb-stack'), list=built('div',undefined,'wb-list');
  for(const report of current.reports)list.append(button(report.title,()=>{reportId=report.id;renderReports();},reportId===report.id?'is-current':''));
  if(!current.reports.length)stack.append(small('这段会话还没有交付物。试试「＋ → 工作区检索审阅」。'));
  else stack.append(list);
  const report=current.reports.find(r=>r.id===reportId);
  if(report){
   stack.append(built('strong',report.title),small(report.summary),metadata([['目录',report.scope],['查询',report.query],['模型',report.model]]));
   const hits=built('div',undefined,'wb-list');
   hits.append(built('small','本轮工作区匹配'));
   for(const hit of report.hits)hits.append(button(hit.path+(hit.line?' · 第 '+hit.line+' 行':''),()=>viewFile(hit.path,hit.line,report)));
   if(!report.hits.length)hits.append(small('没有命中。'));
   stack.append(hits,actions(button('定位原轮次',()=>{
    hidePanel();const target=[...chatLog.querySelectorAll('[data-report-id]')].find(el=>el.dataset.reportId===report.id);
    target?.scrollIntoView({block:'nearest'});target?.focus({preventScroll:true});
   }),button('导出 Markdown',()=>exportMarkdown(report)),button('打印／存为 PDF',()=>printReport(report))));
  }
  body.replaceChildren(stack);
 }
 function setAttachment(item){
  chosenAttachment=item;renderDraft();
 }
 function renderDraft(){
  chips.replaceChildren();chips.hidden=!chosenAttachment&&!current.scope&&!current.summary;
  if(current.scope)chips.append(button('@ '+current.scope+' ×',()=>{current.scope=null;renderDraft();},'','移除目录'));
  if(chosenAttachment)chips.append(button(chosenAttachment.kind+' · '+chosenAttachment.label+' ×',()=>setAttachment(null),'','移除本轮资料'));
  if(current.summary)chips.append(button('已应用摘要 · 恢复完整历史',()=>{current.summary=false;renderDraft();}));
 }
 function openDialog(title,kicker,content){
  dialogReturn=document.activeElement;
  $('wb-dialog-title').textContent=title;$('wb-dialog-kicker').textContent=kicker;
  dialogBody.replaceChildren(content);
  if(!box.open)box.showModal();
 }
 $('wb-dialog-close').addEventListener('click',()=>box.close());
 box.addEventListener('close',()=>{if(dialogReturn?.isConnected&&turn==='idle')dialogReturn.focus({preventScroll:true});});
 function modelName(){return $('chat-model-name').textContent;}
 function modelButtonsAvailable(){return models.some(model=>model.enabled);}
 function attachmentConsent(prompt){
  const attachment=chosenAttachment, model=modelName(), content=built('div',undefined,'wb-stack');
  content.append(small('此原型使用本页示例资料，不会发送数据。'),metadata([['本轮资料',attachment.label],['接收模型',model]]));
  content.append(actions(button('取消',()=>box.close()),button('确认并发送',()=>{
   box.close();if(turn!=='idle'||chosenAttachment!==attachment)return;
   const scope=current.scope;current.scope=null;chatInput.value='';setAttachment(null);
   startDemo(prompt+'\n〔'+attachment.kind+'：'+attachment.label+'〕'+(scope?'\n〔目录引用：'+scope+'〕':''),false);
  },'wb-primary')));
  openDialog('确认本轮资料','附件',content);
 }
 function prepareReview(fromPrompt=false,generic=false,showFlow=false){
  if(turn!=='idle')return;
  setAddMenu(false);hideCommands();
  const home=built('form',undefined,'wb-stack'), scope=built('select'), task=built('input');
  const model=modelName();
  if(!showFlow&&!modelButtonsAvailable())return openDialog('还没有启用的模型','工作区检索审阅',small('请在模型胶囊的齿轮中启用一个示例模型，再发起审阅。'));
  for(const name of scopes){const op=built('option',name);op.value=name;scope.append(op);}
  scope.value=showFlow?'release/':(current.scope||'release/');
  const sl=built('label','检索范围');sl.append(scope);
  task.value=generic?'回滚':(fromPrompt?chatInput.value.trim():'')||(showFlow?incidentPrompt:'查找发布清单里的回滚步骤');task.required=true;task.maxLength=180;
  if(showFlow){task.readOnly=true;scope.disabled=true;}
  const tl=built('label',generic?'搜索内容':'审阅目标');tl.append(task);
  const mode=built('select'),expression=built('select'), ml=built('label','查询方式'), el=built('label','示例表达式');
  const modes=[['literal','字面查找'],['glob','路径通配'],['regex','正文正则']];
  for(const [id,name] of modes){const op=built('option',name);op.value=id;mode.append(op);}
  ml.append(mode);el.append(expression);
  const demoExpr={glob:['**/*.md','**/*.txt'],regex:['回滚|恢复','校验|SHA-256']};
  function refreshMode(){
   const literal=mode.value==='literal';
   tl.hidden=!literal;task.disabled=!literal;el.hidden=literal;
   expression.replaceChildren(...(demoExpr[mode.value]||[]).map(value=>built('option',value)));
  }
  mode.addEventListener('change',refreshMode);
  const submit=button('确认范围并发起',()=>{},'wb-primary');submit.type='submit';
  home.append(small(showFlow?'批准后实际读取站点内的发布清单，不调用模型。':'只检索内置示例。确认范围不等于批准查询。'),sl);
  if(generic)home.append(ml,el);
  home.append(tl,metadata([['工作区','Loom 发布工作区'],showFlow?['读取文件',releasePath]:['接收模型',model]]),actions(button('取消',()=>box.close()),submit));
  refreshMode();
  home.addEventListener('submit',e=>{
   e.preventDefault();if((mode.value==='literal'&&!task.value.trim())||turn!=='idle')return;
   const literal=mode.value==='literal';
   const query=generic?(literal?task.value.trim():expression.value):
    /校验|sha/i.test(task.value)&&!/回滚/.test(task.value)?'校验':/安装/.test(task.value)&&!/回滚/.test(task.value)?'安装':'回滚';
   const run={type:'search',showFlow,liveRead:showFlow,scope:scope.value,prompt:generic?'查找工作区内容：'+query:task.value.trim(),query,model:showFlow?'未调用（规则整理）':model,mode:mode.value,modeLabel:modes.find(item=>item[0]===mode.value)[1],generic};
   box.close();startReview(run);
  });
  openDialog(generic?'查找工作区内容':'工作区检索审阅',generic?'文件工具':'内置技能',home);
 }
 function newCard(title,kicker,text){
  const card=built('section',undefined,'wb-card');
  card.append(built('small',kicker),built('strong',title),built('p',text));
  chatLog.append(card);followChat=true;scrollToLatest();return card;
 }
 function makeToolRecord(title,status,fields,result){
  const record=built('details',undefined,'wb-tool-record'), summary=built('summary'), state=built('span',status,'wb-tool-state');
  summary.append(built('strong',title),state);record.append(summary,metadata(fields));
  if(result)record.append(small(result));
  return record;
 }
 function reviewLabel(run){return run.generic?'查找工作区内容':'工作区检索审阅';}
 function showFileChanges(f){
  const stack=built('div',undefined,'wb-stack'),delta=built('div',undefined,'wb-diff');
  stack.append(small('这是内置的前后对比示例。只展示差异，不执行文件编辑。'));
  const after=f.lines.at(-1);
  delta.append(built('div','− 待补充复核说明','wb-diff-before'),built('div','＋ '+after,'wb-diff-after'));
  stack.append(delta,actions(button('返回文件',()=>box.close())));openDialog('审阅文件变更','示例 · '+f.path,stack);
 }
 function requestRead(f,line,report){
  if(turn!=='idle'||!current.reports.includes(report))return;
  const model=modelName(), range=[line||1,Math.min(f.lines.length,(line||1)+1)];
  if(!modelButtonsAvailable())return openDialog('还没有启用的模型','读取节录',small('请先启用一个示例模型。'));
  hidePanel();
  startTool({type:'read',model,file:f,scope:report.scope,range,prompt:'查看 '+f.path+' 的命中节录',query:f.path});
 }
 function materialTool(){
  if(turn!=='idle')return;
  if(!modelButtonsAvailable())return openDialog('还没有启用的模型','读取所选资料',small('请先启用一个示例模型。'));
  setAddMenu(false);hideCommands();
  const content=built('div',undefined,'wb-stack'), model=modelName(), f=findFile(chosenAttachment?.file)||files[0];
  const picker=built('select'),label=built('label','示例资料');label.append(picker);
  for(const sample of files.filter(x=>x.lines))picker.append(built('option',sample.path));
  if(f.lines)picker.value=f.path;
  content.append(small('选择一份已随原型提供的资料。不会读取你的文件。'),label,metadata([['接收模型',model]]),
   actions(button('取消',()=>box.close()),button('确认发送范围',()=>{
    const selected=findFile(picker.value);if(!selected||!selected.lines)return;
    box.close();startTool({type:'material',file:selected,model,prompt:'读取所选资料：'+selected.path,query:selected.path,scope:'本轮所选资料'});
   },'wb-primary')));
  openDialog('读取所选资料','资料工具',content);
 }
 function startTool(run){
  if(turn!=='idle'||dock.dataset.drawer==='open')return;
  titleFrom(run.prompt);chatInput.value='';if(run.type==='material')setAttachment(null);
  addTurnLine('user',run.prompt);addDemoUsage('user',run.prompt);
  run.card=newCard('准备申请授权','工具调用',run.file.path);run.card.dataset.state='work';
  activeReview=run;setTurn('work');
  reviewTimer=setTimeout(()=>{
   if(activeReview!==run)return;
   run.card.querySelector('strong').textContent='等待批准';run.card.dataset.state='waiting';
   const read=run.type==='read';
   $('chat-approval-title').textContent=read?'允许读取命中的文件节录？':'允许读取本轮资料？';
   $('chat-approval-detail').textContent=(read?'路径：':'资料：')+run.file.path+(read?' · 第 '+run.range.join('–')+' 行':' · 标识：示例-'+(files.indexOf(run.file)+1))+' · 模型：'+run.model;
   $('wb-retain-read').checked=false;$('wb-retain-row').hidden=!read;
   setTurn('approval');
  },500);
 }
 function finishTool(run,outcome){
  const successful=outcome==='done', read=run.type==='read';
  const caption=read?'读取文件节录':'读取所选资料', summary=successful
   ? (read?'读取第 '+run.range.join('–')+' 行。':'已读取本轮选定的示例资料。')
   : outcome==='denied'?'用户拒绝，未执行读取。':'运行已停止，未执行读取。';
  const text=successful?(read?run.file.lines.slice(run.range[0]-1,run.range[1]):run.file.lines).join(' '):summary;
  const fields=[['工具',caption],['对象',run.file.path],['模型',run.model]];
  const record=makeToolRecord(caption,successful?'已完成':outcome==='denied'?'已拒绝':'已停止',fields,summary);
  run.card.replaceChildren(record);
  if(successful){
   const reply=sampleLine('reply',text);chatLog.append(reply);addDemoUsage('reply',text);
   if(read&&run.retain){
    const id=crypto.randomUUID();current.readArtifacts.push({id,file:run.file.path,lines:[...run.file.lines]});
    const open=button('查看本地文件原文',()=>{});open.dataset.wbReadArtifact=id;run.card.append(actions(open));
   }
  }
 }
 function openReadArtifact(id){
  const item=current.readArtifacts.find(x=>x.id===id);if(!item)return;
  const content=built('div',undefined,'wb-stack');const text=built('pre',item.lines.join('\n'),'wb-artifact-text');content.append(text,
   actions(button('引用全部示例节录',()=>{
    setAttachment({kind:'节录',label:item.file,quote:item.lines.join('\n')});box.close();focusInput();
   },'wb-primary')));
  openDialog('本地文件原文','示例快照 · '+item.file,content);
 }
 function makeFlowCard(run){
  const card=built('section',undefined,'wb-card wb-agent-flow');
  card.setAttribute('aria-label','Agent 执行过程');
  const disclosure=built('details',undefined,'wb-agent-disclosure');disclosure.open=true;
  const heading=built('summary',undefined,'wb-agent-head');
  const state=built('span','正在分析请求','wb-agent-status');
  state.setAttribute('role','status');
  const clock=run.liveRead?built('span','处理 0 秒','wb-agent-clock'):null;
  heading.append(state);if(clock)heading.append(clock);
  const content=built('div',undefined,'wb-agent-body');
  const thinking=built('details',undefined,'wb-tool-record');thinking.open=!!run.fromComposer||!!run.liveRead;
  const thinkingTitle=built('summary');thinkingTitle.append(built('strong','思考摘要'));
  const local=run.type==='context';
  thinking.append(thinkingTitle,small(local
   ?'先检查本轮输入和已有的会话记录，确认是否有明确对象或可用来源。这是示例工作摘要，没有调用模型。'
   :run.liveRead?(/插件.*(没能|未|失败)|验证项/.test(run.prompt)
     ?'模拟理解：用户要处理新版插件加载失败。先查回滚要求，再列出回滚后的验证项。'
     :'模拟理解：用户要查发布清单中的回滚步骤，并核对来源。')+' 仅查站点内的示例清单，不写入文件。'
   :'先在所选目录查找「'+run.query+'」，再根据命中行整理回滚步骤。这里只展示可核对的工作计划，不展示模型内部推理。'));
  const tool=local
   ?makeToolRecord('会话上下文 · 检查','等待',[
     ['范围','当前会话'],['权限','只读'],['执行方式','原型本地示例']
    ])
   :run.liveRead?makeToolRecord('Files · 读取发布清单','等待',[
     ['文件',releasePath],['查询',run.query],['权限','只读 · 站点内示例文件']
    ]):makeToolRecord('Files · 查找工作区','等待',[
     ['查询',run.query],['范围',run.scope],['方式',run.modeLabel],['接收模型',run.model]
    ]);
  const evidence=small('尚未运行。');evidence.classList.add('wb-agent-evidence');
  tool.append(evidence);content.append(thinking);
  const approval=local?null:built('p',undefined,'wb-agent-approval');
  if(approval){approval.hidden=true;content.append(approval);}
  content.append(tool);disclosure.append(heading,content);card.append(disclosure);
  run.flowUi={state,tool,evidence,disclosure,content,approval,clock};
  chatLog.append(card);followChat=true;scrollToLatest();return card;
 }
 function refreshLiveClock(run){
  const t=run.timing;
  if(!t)return;
  const elapsed=t.phase?performance.now()-t.since:0;
  const working=Math.floor((t.work+(t.phase==='work'?elapsed:0))/1000);
  const waiting=Math.floor((t.wait+(t.phase==='wait'?elapsed:0))/1000);
  const label='处理 '+working+' 秒'+(t.phase==='wait'||waiting?' · 待批 '+waiting+' 秒':'');
  const clock=run.flowUi.clock;
  if(clock.textContent!==label)clock.textContent=label;
 }
 function setLivePhase(run,phase){
  if(!run.liveRead)return;
  const t=run.timing??={work:0,wait:0,since:performance.now(),phase:null,timer:null};
  const now=performance.now();
  if(t.phase)t[t.phase]+=now-t.since;
  t.phase=phase;t.since=now;
  if(phase&&!t.timer)t.timer=setInterval(()=>refreshLiveClock(run),250);
  if(!phase){clearInterval(t.timer);t.timer=null;}
  refreshLiveClock(run);
 }
 function updateFlowCard(run,state,toolState,result){
  const ui=run.flowUi;
  ui.state.textContent=state;ui.tool.querySelector('.wb-tool-state').textContent=toolState;ui.evidence.textContent=result;
 }
 function noteFlowApproval(run,label){
  const approval=run.flowUi?.approval;
  if(approval){approval.textContent=label;approval.hidden=false;}
 }
 function settleFlow(run,outcome){
  const ui=run.flowUi;if(!ui)return;
  if(outcome==='done'){
   // Keep open if someone is using a detail control when the result arrives.
   if(!ui.content.contains(document.activeElement))ui.disclosure.open=false;
  }else{
   ui.disclosure.open=true;ui.tool.open=true;
  }
 }
 function finishFlowTurn(run,outcome){
  settleFlow(run,outcome);setTurn('idle');scrollToLatest();
  if(dock.dataset.drawer!=='open'&&!run.card.contains(document.activeElement))focusInput();
 }
 function startContextExample(prompt){
  const run={type:'context',fromComposer:true,prompt};
  hideCommands();setAddMenu(false);
  chatInput.value='';current.scope=null;renderDraft();
  run.priorCount=chatLog.querySelectorAll('[data-wb-kind="user"]').length;
  addTurnLine('user',prompt);addDemoUsage('user',prompt);
  setTurn('work');run.card=makeFlowCard(run);run.card.dataset.state='work';activeReview=run;
  reviewTimer=setTimeout(()=>{
   if(activeReview!==run)return;
   updateFlowCard(run,'正在检查会话上下文','执行中','检查本轮输入和之前的提问，不访问文件或外部服务。');
   reviewTimer=setTimeout(()=>{if(activeReview===run)finishReview('done');},900);
  },750);
 }
 function finishContextExample(run,outcome){
  if(outcome!=='done'){
   updateFlowCard(run,'已停止','已停止','未完成会话检查，没有执行外部操作。');
   return;
  }
  const count=run.priorCount;
  updateFlowCard(run,'已检查会话上下文','已完成','本轮输入之前有 '+count+' 条提问。未读取工作区文件，也未联网。');
  const prompt=run.prompt;
  let answer;
  if(/^\s*(你好|您好|hi|hello)[!！。\s]*$/i.test(prompt)){
   answer='你好。想看一个带审批和来源的工具调用吗？试试「查找发布清单里的回滚步骤」。';
  }else if(/核实|核对|验证|执行|在哪/.test(prompt)){
   answer='你想核实哪一项，或者执行什么操作？请给出具体对象或文件名。这一轮只检查了当前会话，没有读取文件。';
  }else{
   answer='这轮只检查了当前会话，没有调用模型或读取文件。要演示下一步，可以指定一个文件和目标，例如「查找发布清单里的回滚步骤」。';
  }
  addTurnLine('reply',answer);addDemoUsage('reply',answer);
 }
 function startReview(run){
  if(turn!=='idle')return;
  titleFrom(run.prompt);hidePanel();chatInput.value='';current.scope=null;renderDraft();
  addTurnLine('user',run.prompt);addDemoUsage('user',run.prompt);
  setTurn('work');run.card=run.showFlow?makeFlowCard(run):newCard('准备检索',reviewLabel(run),'已确认检索范围与接收模型。');run.card.dataset.state='work';
  activeReview=run;
  function requestApproval(){
   if(activeReview!==run)return;
   setLivePhase(run,'wait');
   run.card.dataset.state='waiting';
   if(run.showFlow){
    run.approvalRequested=true;
    noteFlowApproval(run,'审批 · 等待批准本轮查询');
    updateFlowCard(run,'等待批准检索','待批准','只有批准本轮查询后才会执行。');
   }
   else run.card.querySelector('strong').textContent='等待批准查询';
   $('wb-retain-row').hidden=true;
   $('chat-approval-title').textContent='批准这次'+run.modeLabel+'？';
   $('chat-approval-detail').textContent=run.liveRead
    ?'文件：'+releasePath+' · 关键词：'+run.query+' · 只读 · 不向模型发送'
    :'查询：'+run.query+' · 范围：'+run.scope+' · 接收模型：'+run.model;
   setTurn('approval');
  }
  if(run.liveRead){
   setLivePhase(run,'work');
   updateFlowCard(run,'正在模拟理解请求','等待','尚未读取文件。');
   reviewTimer=setTimeout(()=>{
    if(activeReview!==run)return;
    updateFlowCard(run,'正在准备只读检索','准备中','拟用「'+run.query+'」查找站点内的发布清单。');
    reviewTimer=setTimeout(requestApproval,1400);
   },1100);
  }else reviewTimer=setTimeout(requestApproval,750);
 }
 async function readLiveChecklist(run){
  const controller=new AbortController();run.controller=controller;
  const timeout=setTimeout(()=>controller.abort(),10000);
  try{
   const response=await fetch('./'+encodeURI(releasePath),{
    credentials:'same-origin',redirect:'error',cache:'no-store',signal:controller.signal
   });
   if(!response.ok)throw Error('HTTP '+response.status);
   const payload=await response.text();
   if(payload.length>16384||!payload.startsWith('# Loom 发布清单'))throw Error('文件格式不正确');
   if(activeReview!==run)return;
   run.source={path:releasePath,lines:payload.replace(/\r\n/g,'\n').replace(/\n$/,'').split('\n')};
   run.liveHits=collectReviewHits(run);
   const n=run.liveHits.length;
   const evidence=run.liveHits.slice(0,4).map(hit=>hit.path+' · 第 '+hit.line+' 行').join('；');
   updateFlowCard(run,'正在核对命中和来源',n?n+' 处命中':'无命中','已实际读取站点文件。'+(evidence||'没有命中。'));
   const stage=makeToolRecord('LLM · 模拟生成','核对来源',[
    ['输入',n+' 条实际命中'],['方式','按规则整理，不调用真实模型'],['输出','回滚步骤、验证项与来源']
   ]);
   run.flowUi.generation=stage;run.flowUi.content.append(stage);
   reviewTimer=setTimeout(()=>startLiveAnswer(run),2200);
  }catch(error){
   if(activeReview!==run)return;
   run.error=controller.signal.aborted?'读取超时':(/^HTTP [0-9]{3}$/.test(error?.message)?error.message:'未能读取发布清单');
   finishReview('failed');
  }finally{clearTimeout(timeout);}
 }
 function liveAnswerParts(run){
  const [first]=run.liveHits;
  if(!first)return ['在发布清单中没有找到「'+run.query+'」。','来源：'+releasePath+'。未执行回滚。'];
  const followUp=run.liveHits.find(h=>h.path===first.path&&h.line===first.line+1);
  return ['先回滚，再验证：','1. 回滚：'+first.text.replace(/^回滚[：:]/,'')+'（第 '+first.line+' 行）',
   ...(followUp?['2. 验证：'+followUp.text.replace(/^回滚后/,'')+'（第 '+followUp.line+' 行）']:[]),
   '来源：'+first.path+'。未替你执行回滚，也未检查本机插件。'];
 }
 function startLiveAnswer(run){
  if(activeReview!==run)return;
  const ui=run.flowUi;
  ui.state.textContent='正在模拟生成回答';ui.generation.querySelector('.wb-tool-state').textContent='逐段输出';
  const pieces=run.answerParts=liveAnswerParts(run);
  const preview=run.preview=built('p','','chat-reply wb-answer-preview');preview.setAttribute('aria-live','off');
  chatLog.append(preview);
  let index=0;
  function write(){
   if(activeReview!==run)return;
   preview.textContent=pieces.slice(0,++index).join('\n');
   scrollToLatest();
   reviewTimer=setTimeout(index<pieces.length?write:()=>finishReview('done'),index<pieces.length?1120:680);
  }
  reviewTimer=setTimeout(write,800);
 }
 function collectReviewHits(run){
   const scoped=run.liveRead?[run.source]:files.filter(f=>run.scope==='整个工作区'||f.path.startsWith(run.scope));
   return run.mode==='glob'?scoped.filter(f=>f.path.endsWith(run.query.slice(4))).map(f=>({path:f.path,line:0,text:'文件路径匹配'})):
    scoped.filter(f=>f.lines).flatMap(f=>f.lines.map((text,i)=>({path:f.path,line:i+1,text}))
     .filter(l=>run.mode==='regex'?run.query.split('|').some(t=>l.text.includes(t)):l.text.toLowerCase().includes(run.query.toLowerCase())));
 }
 function finishReview(outcome){
  const run=activeReview;if(!run)return;
  clearTimeout(reviewTimer);activeReview=null;setLivePhase(run,null);if(outcome==='stopped')run.controller?.abort();run.card.dataset.state=outcome;$('wb-retain-row').hidden=true;
  if(run.type==='context'){
   finishContextExample(run,outcome);finishFlowTurn(run,outcome);return;
  }
  if(run.type!=='search'){
   finishTool(run,outcome);setTurn('idle');scrollToLatest();if(dock.dataset.drawer!=='open')focusInput();return;
  }
  const fields=[['方式',run.modeLabel],['范围',run.scope],['查询',run.query],['模型',run.model]];
  if(outcome==='done'){
   const hits=run.liveHits??collectReviewHits(run);
   const summary=hits.length?'找到 '+hits.length+' 处与「'+run.query+'」有关的内容。'+hits[0].text:'在所选范围内没有找到「'+run.query+'」。可以换目录后重新检索。';
   const report={id:crypto.randomUUID(),title:reviewLabel(run)+' · '+run.query,scope:run.scope,model:run.model,query:run.query,summary,hits,source:run.source};
   current.reports.push(report);
   const evidence=hits.slice(0,4).map(h=>h.path+(h.line?' · 第 '+h.line+' 行':'')).join('；')||'没有命中。';
   if(run.showFlow){
    const topic=run.scope==='release/'?'发布清单':'工作区';
    updateFlowCard(run,'已检索'+topic+' · '+(hits.length?hits.length+' 处命中':'无命中'),
     hits.length?hits.length+' 处命中':'无命中',run.liveRead?'已实际读取站点文件。'+evidence:evidence);
    const first=hits[0];
    const followUp=hits.find(h=>h.path===first?.path&&h.line===first.line+1);
    let answer=first?'发布清单给出的回滚步骤：'+first.text.replace(/^回滚：/,'')+
     (followUp?' '+followUp.text:'')+'（'+first.path+'，第 '+first.line+(followUp?'–'+followUp.line:'')+' 行）':summary;
    if(run.liveRead){
     run.flowUi.generation.querySelector('.wb-tool-state').textContent='已完成';
     answer=run.answerParts.join('\n');
    }
    const reply=run.preview||sampleLine('reply',answer);
    if(run.preview){
     reply.textContent=answer;reply.classList.remove('wb-answer-preview');reply.removeAttribute('aria-live');
     markMessage(reply,'reply',answer);
    }else chatLog.append(reply);
    reply.dataset.reportId=report.id;addDemoUsage('reply',answer);
   }else run.card.replaceChildren(makeToolRecord('查找工作区',hits.length+' 处命中',fields,evidence));
   const result=built('section',undefined,'wb-card');
   result.tabIndex=-1;result.dataset.reportId=report.id;
   result.append(built('small','交付物'),built('strong',report.title),built('p',run.liveRead?liveSourceNote:run.showFlow?'核对检索范围和命中文档，或导出报告。':summary));
   if(!run.showFlow)markMessage(result,'reply',summary);
   chatLog.append(result);
   const open=button('查看报告',()=>{},'wb-primary'), matches=button('本轮工作区匹配 · '+hits.length,()=>{});
   open.dataset.wbReport=report.id;matches.dataset.wbReport=report.id;
   result.append(actions(open,matches));if(!run.showFlow)addDemoUsage('reply',summary);updateCounts();
   if(panelKind==='reports')renderReports();
  }else if(outcome==='failed'&&run.liveRead){
   updateFlowCard(run,'发布清单读取失败','读取失败',run.error+'。未生成报告；可重新发送再试。');
  }else{
   const status=outcome==='denied'?'已拒绝':'已停止';
   if(run.showFlow){
    if(outcome==='denied')noteFlowApproval(run,'审批 · 未批准，未执行检索');
    else if(run.approvalRequested&&!run.approved)noteFlowApproval(run,'审批 · 确认前已停止');
    if(run.flowUi.generation){
     run.flowUi.generation.querySelector('.wb-tool-state').textContent='已停止';
     run.flowUi.state.textContent='已停止模拟生成';
     if(run.preview){
      run.preview.classList.remove('wb-answer-preview');
      run.preview.append(built('small','（输出中止，未生成报告）','wb-answer-stopped'));
     }
    }else updateFlowCard(run,outcome==='denied'?'未批准检索':'已停止检索',status,'未完成检索，也没有生成交付物。');
   }
   else run.card.replaceChildren(makeToolRecord('查找工作区',status,fields,'未执行检索，也没有生成交付物。'));
  }
  finishFlowTurn(run,outcome);
 }
 chatLog.addEventListener('click',e=>{
  const launch=e.target.closest('button[data-wb-launch-example]');
  if(launch){prepareReview(false,false,true);return;}
  const snapshot=e.target.closest('button[data-wb-read-artifact]');
  if(snapshot){openReadArtifact(snapshot.dataset.wbReadArtifact);return;}
  const branch=e.target.closest('button[data-wb-branch]');
  if(branch){branchAt(branch.dataset.wbBranch);return;}
  const target=e.target.closest('button[data-wb-report]');if(!target)return;
  reportId=target.dataset.wbReport;showPanel('reports');
 });
 document.addEventListener('loom:approve',e=>{
  if(!activeReview)return;e.preventDefault();
  const run=activeReview;run.retain=run.type==='read'&&$('wb-retain-read').checked;$('wb-retain-row').hidden=true;
  setTurn('work');run.card.dataset.state='work';
  if(run.showFlow){
   run.approved=true;
   setLivePhase(run,'work');
   noteFlowApproval(run,'审批 · 已批准，仅限本轮查询');
   updateFlowCard(run,'正在检索'+(run.scope==='release/'?'发布清单':'工作区'),'执行中','在已批准的目录内查找示例文件。');
  }
  else run.card.querySelector('strong').textContent=run.type==='search'?'检索示例文件':'读取示例内容';
  if(run.liveRead){void readLiveChecklist(run);return;}
  reviewTimer=setTimeout(()=>{if(activeReview===run)finishReview('done');},950);
 });
 document.addEventListener('loom:deny',e=>{if(activeReview){e.preventDefault();finishReview('denied');}});
 document.addEventListener('loom:cancel',e=>{if(activeReview){e.preventDefault();finishReview('stopped');}});
 document.addEventListener('loom:review',e=>{e.preventDefault();prepareReview();});
 document.addEventListener('loom:submit',e=>{
  if(e.detail.startsWith('/loom.workspace-search-review')){e.preventDefault();prepareReview();return;}
  const prompt=e.detail;
  titleFrom(prompt);
  if(chosenAttachment){e.preventDefault();attachmentConsent(prompt);return;}
  // Route the built-in rollback example, not arbitrary chat, through the read-only tool demo.
  if(/发布清单/.test(prompt)&&/回滚|回退/.test(prompt)&&/找|查|列|定位|读取/.test(prompt)&&
     (!current.scope||current.scope==='release/'||current.scope==='整个工作区')){
   e.preventDefault();
   hideCommands();setAddMenu(false);
   startReview({type:'search',liveRead:true,showFlow:true,fromComposer:true,scope:'release/',prompt,query:'回滚',
    model:'未调用（规则整理）',mode:'literal',modeLabel:'字面查找',generic:false});
   return;
  }
  e.preventDefault();
  const message=current.scope?prompt+'\n〔目录引用：'+current.scope+'〕':prompt;
  startContextExample(message);
 });
 $('wb-tool-search').addEventListener('click',()=>prepareReview(false,true));
 $('wb-tool-material').addEventListener('click',materialTool);
 $('wb-add-file').addEventListener('click',()=>{setAddMenu(false);viewFile(files[0].path);});
 $('wb-add-image').addEventListener('click',()=>{setAddMenu(false);viewFile(files[3].path);});
 $('wb-add-reference').addEventListener('click',()=>{
  const replies=[...chatLog.querySelectorAll('.chat-reply')], reply=replies.at(-1);
  setAddMenu(false);
  if(reply){setAttachment({kind:'引用',label:reply.textContent.slice(0,28),quote:reply.textContent});focusInput();}
  else openDialog('引用上一条回答','本轮资料',small('这段会话还没有可引用的回答。'));
 });
 function endTask(message){
  const run=taskRun;if(!run)return;
  clearTimeout(run.timer);taskRun=null;
  if(message){run.card.querySelector('p').textContent=message;run.card.querySelector('.wb-actions')?.remove();}
  setTurn('idle');scrollToLatest();
 }
 function taskStart(kind){
  if(turn!=='idle'||dock.dataset.drawer==='open')return;
  hidePanel();hideCommands();setAddMenu(false);
  const data={
   plan:['制定计划并审核','为一次 Loom 发版制定验收计划','待审核计划'],
   question:['让 Agent 提问','帮我整理发版范围','补充任务信息'],
   workflow:['需求与方案对照审阅','核对发布流程与需求','工作流运行'],
   team:['审阅并生成摘要','审阅并摘要发布说明','并行角色']
  }[kind];
  titleFrom(data[1]);addTurnLine('user',data[1]);addDemoUsage('user',data[1]);
  setTurn('work');
  const card=newCard(data[2],data[0],'原型演示 · 未调用模型');
  const run={kind,card,timer:0};taskRun=run;
  if(kind==='plan'){
   const list=built('div',undefined,'wb-stack');
   const items=['核对安装包与校验值','复测首次启动与插件加载','准备回滚说明'];
   for(const item of items)list.append(small('○ '+item));card.append(list);
   card.append(actions(button('拒绝计划',()=>endTask('已拒绝草案，未开始执行。')),button('批准计划',()=>{
    if(taskRun!==run)return;
    card.querySelector('.wb-actions').remove();list.replaceChildren();
    for(const item of items){
     const label=built('label'),check=built('input');check.type='checkbox';label.append(check,document.createTextNode(' '+item));list.append(label);
    }
    card.querySelector('p').textContent='已批准。勾选用于记录进度，不启动真实任务。';endTask();
   },'wb-primary')));
   root.dataset.waveState='approval';
  }else if(kind==='question'){
   const name=built('select');name.setAttribute('aria-label','发布验证范围');
   for(const value of ['只检查安装','包含回滚验证','暂不确定'])name.append(built('option',value));
   const label=built('label','这次需要覆盖什么？');label.append(name);card.append(label);
   card.append(actions(button('跳过',()=>endTask('已跳过问题，本轮演示结束。')),button('提交回答',()=>{
    if(taskRun!==run)return;
    const value=name.value;label.remove();endTask('已收到：'+value+'。');
   },'wb-primary')));
   root.dataset.waveState='approval';
  }else{
   const entries=kind==='team'?['文字审阅','结构化摘要']:['提取需求','对照方案','生成报告'];
   const rows=built('div',undefined,'wb-stack');
   const stages=entries.map((entry,i)=>{
    const row=built('details',undefined,'wb-tool-record'),head=built('summary'),status=built('span',kind==='team'||i===0?'运行中':'待运行','wb-tool-state');
    head.append(built('strong',entry),status);row.append(head,small('成员：'+entry+' · '+modelName()));rows.append(row);return status;
   });
   card.append(rows);
   let step=0;
   const advance=()=>{
    if(taskRun!==run)return;
    stages[step++].textContent='已完成';
    if(step<stages.length){stages[step].textContent='运行中';run.timer=setTimeout(advance,520);}
    else endTask('示例运行已结束。展开条目可查看角色与模型。');
   };
   run.timer=setTimeout(advance,600);
  }
 }
 document.addEventListener('loom:cancel',e=>{
  if(!taskRun)return;e.preventDefault();
  taskRun.card.querySelectorAll('.wb-tool-state').forEach(el=>{if(el.textContent!=='已完成')el.textContent='已停止';});
  endTask('已停止这次演示。');
 });
 function showSummary(){
  const count=chatLog.children.length, stack=built('div',undefined,'wb-stack');
  if(count<2)stack.append(small('先完成一轮对话，再预览摘要。'));
  else{
   const first=chatLog.querySelector('.chat-user')?.textContent||'本会话任务';
   stack.append(small('原始记录会保留。此处使用示例摘要，不调用模型。'),built('p','本会话围绕「'+first.slice(0,70)+'」展开，当前有 '+count+' 条记录。'));
   stack.append(actions(button('取消',()=>box.close()),button('应用摘要',()=>{current.summary=true;renderDraft();box.close();},'wb-primary')));
  }
  openDialog('会话摘要','预览并应用',stack);
 }
 const commands=[
  {key:'new',label:'新会话',detail:'保留当前会话与草稿',run:()=>createSession()},
  {key:'sessions',label:'查找会话',detail:'打开正文搜索',run:showContentSearch},
  {key:'loom.workspace-search-review',label:'工作区检索审阅',detail:'批准具体查询后返回报告',run:()=>prepareReview()},
  {key:'workspace-search',label:'查找工作区内容',detail:'字面、路径通配或正文正则',run:()=>prepareReview(false,true)},
  {key:'read-material',label:'读取所选资料',detail:'申请后读取指定文档',run:materialTool},
  {key:'compact',label:'会话摘要',detail:'预览、应用或恢复完整历史',run:showSummary},
  {key:'files',label:'浏览文件',detail:'预览、查找和附加示例文件',run:()=>showPanel('files')},
  {key:'deliverables',label:'会话交付物',detail:'查看报告和导出',run:()=>showPanel('reports')},
  {key:'plan',label:'制定计划并审核',detail:'查看草案与批准后待办',run:()=>taskStart('plan')},
  {key:'ask',label:'让 Agent 提问',detail:'在会话内补充任务条件',run:()=>taskStart('question')},
  {key:'workflow',label:'需求与方案对照审阅',detail:'查看阶段及成员示例',run:()=>taskStart('workflow')},
  {key:'team',label:'审阅并生成摘要',detail:'查看两个固定角色的进度',run:()=>taskStart('team')}
 ];
 function hideCommands(){menu.hidden=true;queuedCommand=null;}
 function runSuggestion(entry){
  if(queuedCommand==='@'){
   chatInput.value=chatInput.value.replace(/@[^\s@]*$/u,'');
   current.scope=entry.key;
   renderDraft();syncSend();hideCommands();focusInput();
  }else{
   if(/^\/\S*\s*$/u.test(chatInput.value)){chatInput.value='';syncSend();}
   hideCommands();entry.run();
  }
 }
 function showCommands(kind,query=''){
  if(turn!=='idle')return;
  setAddMenu(false);setPolicyPanel(false);setModelPanel(false);queuedCommand=kind;commandIndex=0;
  menu.replaceChildren();menu.hidden=false;
  const items=(kind==='@'?scopes.map(key=>({key,label:key,detail:'Loom 发布工作区'})):commands)
   .filter(e=>!query||(e.key+' '+e.label).toLowerCase().includes(query.toLowerCase()));
  for(const [i,item] of items.entries()){
   const b=button('',()=>runSuggestion(item),i===0?'is-current':'');b.append(built('strong',kind==='/'?'/'+item.key+'  '+item.label:item.label),built('small',item.detail));menu.append(b);
  }
  if(!items.length)menu.append(small('没有匹配的候选。'));
 }
 $('wb-open-commands').addEventListener('click',()=>{showCommands('/');focusInput();});
 chatInput.addEventListener('input',()=>{
  const v=chatInput.value;
  const slash=v.match(/^\/([^\s]*)$/u),at=v.match(/(?:^|\s)@([^\s@]*)$/u);
  if(slash)showCommands('/',slash[1]);else if(at)showCommands('@',at[1]);else hideCommands();
 });
 chatInput.addEventListener('keydown',e=>{
  if(menu.hidden||e.isComposing)return;
  if(e.key==='Escape'){e.preventDefault();hideCommands();}
  if(e.key==='ArrowUp'||e.key==='ArrowDown'){
   const entries=[...menu.querySelectorAll('button')];if(!entries.length)return;
   e.preventDefault();commandIndex=(commandIndex+(e.key==='ArrowUp'?-1:1)+entries.length)%entries.length;
   entries.forEach((b,i)=>b.classList.toggle('is-current',i===commandIndex));
   entries[commandIndex].scrollIntoView({block:'nearest'});
  }
 });
 document.addEventListener('loom:composer-enter',e=>{
  if(menu.hidden)return;const b=[...menu.querySelectorAll('button')][commandIndex];if(b){e.preventDefault();b.click();}
 });
 document.addEventListener('loom:turn',e=>{
  if(e.detail!=='idle')hideCommands();
  if(sessionsOpen)renderSessions();
 });
 document.addEventListener('keydown',e=>{
  if((e.ctrlKey||e.metaKey)&&!e.altKey&&!e.shiftKey&&!e.isComposing&&e.key.toLowerCase()==='k'&&!box.open&&!modelManager.open){
   e.preventDefault();showContentSearch();
  }
 });
 document.addEventListener('pointerdown',e=>{
  const gear=sessionBody.querySelector('.wb-session-settings-toggle[aria-expanded="true"]');
  if(gear&&!e.target.closest('.wb-session-controls'))gear.click();
  if(!menu.hidden&&!menu.contains(e.target)&&e.target!==chatInput&&!e.target.closest('#chat-add-wrap'))hideCommands();
 });
 const agentStart=built('section',undefined,'wb-card wb-agent-example');
 const launchExample=button('运行示例',()=>{},'wb-primary');launchExample.setAttribute('data-wb-launch-example','');
 agentStart.append(built('small','交互示例'),built('strong','场景：升级后插件加载失败'),
  small('Workspace Extensions 在升级后未加载。请 Agent 查清单，给出回滚顺序和验证项。文件会实际读取，模型生成仅模拟。'),actions(launchExample));
 agentExample.nodes=[agentStart];

})();
