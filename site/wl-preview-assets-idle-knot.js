/* The whole knot stays present. The centerlines steer the liquid, not its opacity. */
const createIdleKnot=authoredPaths=>{
 const {samples}=IDLE_KNOT_GEOMETRY;
 const mix=(a,b,t)=>a+(b-a)*t;
 const W=144,H=144,bytes=new Uint8Array(W*H);
 function surface(){
  const c=document.createElement('canvas');c.width=W;c.height=H;
  return c.getContext('2d',{willReadFrequently:true});
 }
 const steady=surface(),ctx=surface();
 const strands=['a','b'].map(key=>{
  const points=samples[key].map(([lx,ly,rx,ry])=>({x:(lx+rx)*.5-768.8,y:-(ly+ry)*.5,d:0}));
  for(let i=1;i<points.length;i++)points[i].d=points[i-1].d+Math.hypot(points[i].x-points[i-1].x,points[i].y-points[i-1].y);
  return points;
 });
 let stamp=-1,version=0,layout='',routes=[],unit=1;
 function place(width,height,rotation,boost){
  const artHeight=Math.min(height,width*1.12);
  const scale=W*Math.min(.48*width,boost*Math.min(.24*width,.35*artHeight))/(859*artHeight);
  const theta=rotation*Math.PI/180,C=Math.cos(theta),S=Math.sin(theta);
  const centerOffset=.05*height*H/artHeight;
  const project=({x,y,d})=>({x:W*.5+scale*(C*x-S*y)-S*centerOffset,y:H*.5+scale*(S*x+C*y)+C*centerOffset,d});
  routes=strands.map(points=>points.map(project));unit=Math.max(.20,Math.min(.58,scale*10.5));
  steady.clearRect(0,0,W,H);steady.lineCap='round';steady.lineJoin='round';
  for(const points of routes){
   const path=new Path2D();path.moveTo(points[0].x,points[0].y);
   for(let i=1;i<points.length;i++)path.lineTo(points[i].x,points[i].y);
   for(const [width,gain] of [[20,.024],[14,.038],[9,.060],[5,.071],[3,.048]]){
    steady.lineWidth=width*unit;steady.strokeStyle='rgba(255,255,255,'+gain+')';steady.stroke(path);
   }
  }
  // The authentic strand shapes stabilize the split at the crossings, while
  // the outline still enters the liquid field and is softened by its warp.
  steady.save();
  steady.setTransform(scale*C,scale*S,scale*S,-scale*C,
   W*.5-S*centerOffset-scale*C*768.8,H*.5+C*centerOffset-scale*S*768.8);
  steady.fillStyle='rgba(255,255,255,.49)';
  steady.strokeStyle='rgba(255,255,255,.065)';steady.lineWidth=10;steady.lineJoin='round';
  for(const strand of authoredPaths)for(const path of strand){steady.stroke(path);steady.fill(path,'evenodd');}
  steady.restore();
 }
 function at(points,t){
  const d=points.at(-1).d*t;
  let lo=0,hi=points.length-1;
  while(hi-lo>1){const m=(lo+hi)>>>1;if(points[m].d<d)lo=m;else hi=m;}
  const a=points[lo],b=points[hi],r=b.d===a.d?0:(d-a.d)/(b.d-a.d);
  return [mix(a.x,b.x,r),mix(a.y,b.y,r)];
 }
 function render(ms,width,height,rotation,boost=1){
  const tick=Math.floor(ms/33)*33,key=[width,height,rotation,boost].join(':');
  if(tick===stamp&&key===layout)return;
  stamp=tick;version++;
  if(!ctx||!steady)return;
  if(key!==layout){layout=key;place(width,height,rotation,boost);}
  ctx.clearRect(0,0,W,H);ctx.drawImage(steady.canvas,0,0);
  const t=ms/8000;
  // Two broad crests per strand. At the endpoints a crest eases out/in while
  // the base under it stays unchanged, so the whole logo never blinks.
  for(let k=0;k<2;k++)for(let j=0;j<2;j++){
   const p=(t+.39*k+.50*j)%1;
   const f=k===1?1-p:p,force=Math.pow(Math.sin(Math.PI*p),.84)*(.21-.05*j);
   if(force<.003)continue;
   const [x,y]=at(routes[k],f),r=12*unit;
   const drift=ctx.createRadialGradient(x,y,0,x,y,r);
   drift.addColorStop(0,'rgba(255,255,255,'+force+')');
   drift.addColorStop(.45,'rgba(255,255,255,'+force*.54+')');drift.addColorStop(1,'transparent');
   ctx.fillStyle=drift;ctx.fillRect(x-r,y-r,r*2,r*2);
  }
  const rgba=ctx.getImageData(0,0,W,H).data;
  for(let i=0;i<bytes.length;i++)bytes[i]=rgba[i*4+3];
 }
 function value(x,y){
  if(x<=0||y<=0||x>=1||y>=1)return 0;
  x=x*(W-1);y=y*(H-1);
  const ix=Math.floor(x),iy=Math.floor(y),i=iy*W+ix,dx=x-ix,dy=y-iy;
  return mix(mix(bytes[i],bytes[i+1],dx),mix(bytes[i+W],bytes[i+W+1],dx),dy)/255;
 }
 return {W,H,bytes,render,value,get version(){return version;}};
};
