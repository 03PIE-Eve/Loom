/* Website demonstration only. In-memory sample fixtures; no model, installation, filesystem or network. */
((root,factory)=>{const api=factory();if(typeof module!=='undefined'&&module.exports)module.exports=api;else root.LoomCase=api})(globalThis,()=>{
 const selected=Object.freeze(['progress.csv','acceptance.md','meeting.md']);
 const draft=()=>Object.freeze({id:'weekly-reconcile',label:'验收对账',version:'0.1-demo',inputs:selected,permissions:'fixture:read',operations:Object.freeze(['normalize-id','deduplicate','join-by-id','emit-citations'])});
 const files={
  progress:Array.from({length:12},(_,i)=>({id:'T-'+String(i+1).padStart(2,'0'),line:i+2})),
  receipts:[1,2,3,4,5,6,7,9,10,11,11].map((n,i)=>({id:i===9?'t_11':i===10?'T 11':'T-'+String(n).padStart(2,'0'),line:i+3})),
  notes:{'T-08':{detail:'等待测试复核',line:4},'T-12':{detail:'等待负责人确认',line:5}}
 };
 function id(raw){
  const m=String(raw).trim().match(/^T[\s_-]*(\d{1,2})$/i);
  return m?'T-'+m[1].padStart(2,'0'):null;
 }
 function run(spec,input,permit){
  if(permit!==true||!spec||spec.id!=='weekly-reconcile'||spec.permissions!=='fixture:read'||spec.inputs.length!==3||spec.inputs.some((s,i)=>s!==selected[i]))throw Error('需要本轮限定的只读演示授权');
  const p=new Map(),ok=new Map(),duplicates=[];
  for(const row of input.progress){const k=id(row.id);if(k&&!p.has(k))p.set(k,row);}
  for(const row of input.receipts){const k=id(row.id);if(!k||!p.has(k))continue;if(ok.has(k)){duplicates.push({id:k,line:row.line});continue}ok.set(k,row);}
  const accepted=[],pending=[];
  for(const [k,v] of p){
    if(ok.has(k))accepted.push({id:k,progressLine:v.line,receiptLine:ok.get(k).line});
    else pending.push({id:k,progressLine:v.line,note:input.notes[k]??null});
  }
  return {sourceCount:p.size,rawReceipts:input.receipts.length,accepted,pending,duplicates};
 }
 function validate(){
  const spec=draft();
  const sample={progress:[{id:'T-11',line:2},{id:'T-08',line:3}],receipts:[{id:'t_11',line:3},{id:'T 11',line:4}],notes:{}};
  const out=run(spec,sample,true);
  let blocked=false;try{run(spec,sample,false)}catch{blocked=true}
  return [out.accepted[0]?.id==='T-11',out.duplicates.length===1,out.pending[0]?.id==='T-08',blocked].every(Boolean);
 }
 return Object.freeze({draft,validate,execute:(spec,permit)=>run(spec,files,permit)});
});
