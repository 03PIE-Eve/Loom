/* Loom AI preview f41d0be, state renderer. Only the host surface and controls differ. */
'use strict';
(()=>{
 const root=document.documentElement;
 const box=document.getElementById('overview-liquid'),canvas=box.querySelector('canvas');
 const gfx=canvas.getContext('2d'); if(!gfx)return;
 const tabbar=box.parentElement.querySelector('.tabbar'), composer=document.getElementById('chat-form');
 const logoView=()=>root.dataset.chatFolded==='true'?0:1;
 let logoChatMix=logoView();
 const params={density:180,rotation:-4,chromatic:.50,dot:.56,swirl:.61,scale:.25,sheen:1.3,feather:.17,corner:.26,vignette:0};
 const chromaticLevels={light:.25,normal:.50,strong:.92};
 const targetChromatic=()=>chromaticLevels[root.dataset.chatStrength]??.50;
 params.chromatic=targetChromatic();
 const stampW=660,stampH=250,brandAlpha=null;
 let phase=.34,weaveClock=root.dataset.paused==='true'?2260:0,raf=0,last=0,onscreen=true,isLight=false;
 let openness=0,idleMix=1,velocity=.19;
 const weaveWeight=()=>smooth(0,1,idleMix);
 const side=44, buf=new Float32Array(side*side*3), angles=(Math.sqrt(5)-1)/4, inv=(5-Math.sqrt(5))/20;
 const clamp=(x,a=0,b=1)=>Math.max(a,Math.min(x,b));
 const smooth=(a,b,x)=>{let t=clamp((x-a)/(b-a));return t*t*(3-2*t);};
 function noise(x,y,z,w){
  const sk=(x+y+z+w)*angles, i=Math.floor(x+sk),j=Math.floor(y+sk),k=Math.floor(z+sk),l=Math.floor(w+sk), un=(i+j+k+l)*inv;
  x+=un-i;y+=un-j;z+=un-k;w+=un-l;
  const rx=+(x>y)+ +(x>z)+ +(x>w),ry=+(y>=x)+ +(y>z)+ +(y>w),rz=+(z>=x)+ +(z>=y)+ +(z>w),rw=6-rx-ry-rz;
  let value=0;
  for(let v=0;v<5;v++){
   const ax=+(rx>=4-v),ay=+(ry>=4-v),az=+(rz>=4-v),aw=+(rw>=4-v),dv=v*inv;
   const a=x-ax+dv,b=y-ay+dv,c=z-az+dv,d=w-aw+dv;
   let t=.60-a*a-b*b-c*c-d*d;if(t<=0)continue;
   let h=Math.imul(i+ax,1597334677)^Math.imul(j+ay,3812015801)^Math.imul(k+az,958689733)^Math.imul(l+aw,2798796415);
   h=Math.imul(h^(h>>>16),2246822519);h=Math.imul(h^(h>>>13),3266489917);h^=h>>>16;
   const skip=(h>>>4)&3;
   t*=t;value+=t*t*((skip===0?0:a)*((h&1)*2-1)+(skip===1?0:b)*(((h>>>1)&1)*2-1)+(skip===2?0:c)*(((h>>>2)&1)*2-1)+(skip===3?0:d)*(((h>>>3)&1)*2-1));
  }
  return 30*value;
 }
 function updateField(c,s,idle,cx,cy){
  const {swirl,scale,sheen}=params,d=1.12+scale*1.18;
  const n=(x,y,o)=>noise(x,y,c*.53+o,s*.53+o*1.23);
  const island=(cx,cy,sx,sy,angle)=>{const ca=Math.cos(angle),sa=Math.sin(angle);
   return (x,y)=>{x-=cx;y-=cy;return Math.exp(-(((x*ca+y*sa)/sx)**2+((-x*sa+y*ca)/sy)**2));};};
  const A=island(-.42+.29*c,.40+.25*s,.48,.29,.66+1.1*s), B=island(.46+.23*s,.24-.30*c,.37,.52,-.75+.72*c);
  const K=island(-.34+.33*s,-.57+.22*c,.54,.28,-.46-1.05*s), E=island(.54-.33*c,-.56-.16*s,.33,.23,.9+s);
  const D=island(-.11+.21*s,.03-.13*c,.51,.33,-1.+.55*s);
  for(let yi=0;yi<side;yi++)for(let xi=0;xi<side;xi++){
   const screenX=2*xi/(side-1)-1,screenY=2*yi/(side-1)-1;
   const x=screenX+(screenX-cx)*.94*idle,y=screenY+(screenY-cy)*.94*idle;
   const wx=n(x*d,y*d,2.1),wy=n(x*d+2,y*d-1.3,6.2);
   const qx=x+(.17+.50*swirl)*wx,qy=y+(.17+.50*swirl)*wy,warp=.09+.24*swirl;
   const u=qx+warp*n(qx*d*.82-1.4,qy*d*.82+.6,3.2),v=qy+warp*n(qx*d*.96+.8,qy*d*.96+3.1,5.7);
   const body=1-(1-A(u,v)*(.71+.29*c))*(1-B(u,v)*(.75+.23*s))*(1-K(u,v)*(.71-.26*c))*(1-E(u,v)*(.56-.33*s));
   const relief=n(u*(1.55+scale*.9),v*(1.55+scale*.9),.21),fold=n(u*(2.8+scale*.86)+.52,v*(2.8+scale*.86)-.3,4.47);
   let volume=Math.max(0,body*(1-.67*D(u,v))+(.19*relief+.08*fold)*Math.sqrt(body));
   if(idle>.0001){
    const dx=screenX+.079*(u-x)+.022*relief,dy=screenY+.079*(v-y)+.0265*fold;
    const g=idleWeave.value(dx*.5+.5,dy*.5+.5);
    const r=.80+.39*smooth(-.27,.27,.77*relief+.51*fold);
    volume=volume*(1-.91*smooth(.10,.96,idle))+.98*g*r*smooth(.02,.88,idle);
   }
   const index=3*(yi*side+xi);buf[index]=clamp(.015+.64*volume**1.42+(.14+.56*sheen)*volume**2.7*(.65+.47*relief+.25*fold));
   buf[index+1]=wx;buf[index+2]=wy;
  }
 }
 function lookup(x,y,c){
  x=clamp((x*.5+.5)*(side-1),0,side-1.0001);y=clamp((y*.5+.5)*(side-1),0,side-1.0001);
  const i=Math.floor(x),j=Math.floor(y),tx=x-i,ty=y-j,idx=(j*side+i)*3+c;
  const a=buf[idx]*(1-tx)+buf[idx+3]*tx,b=buf[idx+side*3]*(1-tx)+buf[idx+side*3+3]*tx;
  return a*(1-ty)+b*ty;
 }


 const knotPaths=[["M529.671,-15.147 L530.720,-22.417 L532.064,-29.139 L533.891,-36.253 L536.112,-43.254 L538.720,-50.120 L541.496,-56.388 L544.829,-62.933 L548.522,-69.281 L552.564,-75.414 L556.640,-80.926 L561.319,-86.588 L565.965,-91.628 L571.227,-96.752 L576.389,-101.263 L580.996,-104.911 L586.165,-108.626 L591.507,-112.087 L596.583,-115.049 L601.785,-117.781 L607.104,-120.278 L612.986,-122.712 L618.514,-124.703 L624.597,-126.580 L630.286,-128.049 L636.517,-129.352 L642.318,-130.287 L648.643,-131.005 L654.507,-131.396 L660.381,-131.524 L666.484,-131.380 L676.816,-136.801 L687.352,-142.686 L698.050,-149.034 L708.296,-155.479 L716.205,-160.711 L723.720,-165.908 L732.000,-171.913 L745.581,-182.196 L751.066,-186.037 L756.698,-189.736 L750.213,-192.893 L742.970,-196.106 L735.613,-199.046 L728.151,-201.711 L721.355,-203.871 L713.723,-206.001 L706.018,-207.846 L698.249,-209.403 L691.212,-210.557 L683.353,-211.561 L675.461,-212.271 L667.549,-212.688 L659.627,-212.810 L652.497,-212.667 L644.586,-212.228 L636.697,-211.496 L629.624,-210.585 L621.806,-209.297 L614.042,-207.718 L606.342,-205.851 L598.716,-203.699 L591.176,-201.265 L584.472,-198.835 L577.123,-195.874 L569.889,-192.641 L562.780,-189.141 L555.807,-185.379 L549.655,-181.774 L542.965,-177.528 L536.438,-173.037 L530.083,-168.305 L524.517,-163.847 L520.293,-160.252 L515.582,-156.011 L511.566,-152.186 L507.650,-148.258 L503.838,-144.229 L499.612,-139.504 L496.031,-135.269 L492.075,-130.316 L488.736,-125.887 L485.514,-121.373 L482.410,-116.776 L479.011,-111.425 L476.169,-106.663 L473.074,-101.131 L470.145,-95.509 L467.721,-90.521 L465.110,-84.745 L462.968,-79.628 L460.960,-74.458 L459.087,-69.238 L457.351,-63.970 L455.536,-57.897 L453.903,-51.772 L452.624,-46.375 L451.486,-40.946 L450.489,-35.490 L449.525,-29.225 L448.835,-23.722 L448.223,-17.413 L447.841,-11.879 L447.581,-5.546 L447.509,0.000 L447.581,5.546 L447.841,11.879 L448.223,17.413 L448.835,23.722 L449.525,29.225 L450.489,35.490 L451.486,40.946 L452.624,46.375 L453.903,51.772 L455.536,57.897 L457.351,63.970 L459.087,69.238 L460.960,74.458 L462.968,79.628 L465.110,84.745 L467.721,90.521 L470.145,95.509 L473.074,101.131 L476.169,106.663 L479.011,111.425 L482.410,116.776 L485.514,121.373 L488.736,125.887 L492.075,130.316 L496.031,135.269 L499.612,139.504 L503.838,144.229 L507.650,148.258 L511.566,152.186 L515.582,156.011 L520.293,160.252 L524.517,163.847 L530.083,168.305 L536.438,173.037 L542.965,177.528 L549.655,181.774 L555.807,185.379 L562.780,189.141 L569.889,192.641 L577.123,195.874 L584.472,198.835 L591.176,201.265 L598.716,203.699 L606.342,205.851 L614.042,207.718 L621.806,209.297 L629.624,210.585 L636.697,211.496 L644.586,212.228 L652.497,212.667 L659.627,212.810 L667.549,212.688 L675.461,212.271 L683.353,211.561 L691.212,210.557 L698.249,209.403 L706.018,207.846 L713.723,206.001 L721.355,203.871 L728.151,201.711 L735.613,199.046 L742.970,196.106 L750.213,192.893 L756.698,189.736 L751.066,186.037 L745.581,182.196 L732.000,171.913 L723.720,165.908 L716.205,160.711 L708.296,155.479 L698.050,149.034 L687.352,142.686 L676.816,136.801 L666.484,131.380 L660.381,131.524 L654.507,131.396 L648.643,131.005 L642.318,130.287 L636.517,129.352 L630.286,128.049 L624.597,126.580 L618.514,124.703 L612.986,122.712 L607.104,120.278 L601.785,117.781 L596.583,115.049 L591.507,112.087 L586.165,108.626 L580.996,104.911 L576.389,101.263 L571.227,96.752 L565.965,91.628 L561.319,86.588 L556.640,80.926 L552.564,75.414 L548.522,69.281 L544.829,62.933 L541.496,56.388 L538.720,50.120 L536.112,43.254 L533.891,36.253 L532.064,29.139 L530.720,22.417 L529.671,15.147 L529.029,7.831 L528.796,0.000 L529.029,-7.831 L529.671,-15.147Z","M795.714,-66.528 L803.705,-61.840 L811.250,-57.573 L818.949,-53.378 L826.793,-49.268 L834.774,-45.254 L842.204,-41.672 L849.735,-38.193 L857.363,-34.827 L865.081,-31.585 L872.885,-28.479 L880.768,-25.518 L888.000,-22.962 L896.023,-20.311 L903.373,-18.057 L910.775,-15.962 L918.226,-14.034 L925.722,-12.284 L932.505,-10.871 L939.320,-9.618 L946.166,-8.535 L953.040,-7.631 L959.941,-6.916 L966.866,-6.398 L973.038,-6.113 L979.226,-6.001 L985.548,-6.084 L991.742,-6.374 L997.883,-6.865 L1003.966,-7.549 L1009.988,-8.420 L1017.260,-9.726 L1025.077,-11.440 L1032.134,-13.262 L1039.709,-15.505 L1047.154,-18.000 L1054.467,-20.730 L1061.648,-23.679 L1069.277,-27.104 L1076.183,-30.463 L1082.957,-33.996 L1108.428,-47.871 L1122.603,-55.832 L1132.244,-61.501 L1140.643,-66.690 L1148.328,-71.708 L1155.787,-76.891 L1162.037,-81.528 L1167.603,-85.932 L1172.955,-90.460 L1177.653,-94.720 L1181.739,-98.682 L1184.711,-101.808 L1187.475,-105.240 L1189.927,-108.902 L1192.049,-112.765 L1193.825,-116.798 L1195.240,-120.972 L1196.283,-125.254 L1196.948,-129.611 L1197.228,-134.009 L1197.122,-138.415 L1196.629,-142.795 L1195.535,-147.968 L1194.212,-152.172 L1192.146,-157.039 L1189.579,-161.662 L1187.078,-165.291 L1183.672,-169.336 L1180.522,-172.418 L1176.403,-175.734 L1171.959,-178.599 L1168.042,-180.619 L1163.130,-182.578 L1158.898,-183.808 L1154.575,-184.663 L1149.313,-185.185 L1144.025,-185.150 L1138.770,-184.559 L1135.314,-183.860 L1131.916,-182.920 L1128.591,-181.744 L1125.358,-180.337 L1122.231,-178.707 L1119.226,-176.862 L1117.062,-175.343 L1114.305,-173.143 L1111.088,-170.131 L1104.371,-162.999 L1098.405,-156.312 L1083.293,-138.964 L1074.458,-129.402 L1069.705,-124.647 L1064.810,-120.101 L1060.122,-116.115 L1055.668,-112.676 L1051.474,-109.760 L1047.176,-107.100 L1041.991,-104.279 L1036.389,-101.471 L1030.385,-98.721 L1024.788,-96.405 L1019.205,-94.338 L1013.641,-92.527 L1006.130,-90.488 L998.669,-88.941 L991.255,-87.895 L983.876,-87.360 L976.151,-87.343 L967.691,-87.834 L959.415,-88.758 L950.334,-90.221 L941.005,-92.165 L930.914,-94.726 L921.236,-97.592 L910.887,-101.068 L900.488,-104.962 L890.096,-109.235 L879.192,-114.108 L868.605,-119.209 L863.017,-118.670 L857.292,-117.841 L851.614,-116.736 L845.996,-115.357 L840.451,-113.709 L835.409,-111.950 L830.041,-109.793 L824.784,-107.379 L820.431,-105.139 L816.174,-102.723 L812.019,-100.135 L808.337,-97.637 L792.349,-85.594 L779.612,-76.522 L787.924,-71.270 L795.714,-66.528Z","M808.337,97.637 L812.019,100.135 L816.174,102.723 L820.431,105.139 L824.784,107.379 L830.041,109.793 L835.409,111.950 L840.451,113.709 L845.996,115.357 L851.614,116.736 L857.292,117.841 L863.017,118.670 L868.605,119.209 L879.192,114.108 L890.096,109.235 L900.488,104.962 L910.887,101.068 L921.236,97.592 L930.914,94.726 L941.005,92.165 L950.334,90.221 L959.415,88.758 L967.691,87.834 L976.151,87.343 L983.876,87.360 L991.255,87.895 L998.669,88.941 L1006.130,90.488 L1013.641,92.527 L1019.205,94.338 L1024.788,96.405 L1030.385,98.721 L1036.389,101.471 L1041.991,104.279 L1047.176,107.100 L1051.474,109.760 L1055.668,112.676 L1060.122,116.115 L1064.810,120.101 L1069.705,124.647 L1074.458,129.402 L1083.293,138.964 L1098.405,156.312 L1104.371,162.999 L1111.088,170.131 L1114.305,173.143 L1117.062,175.343 L1119.226,176.862 L1122.231,178.707 L1125.358,180.337 L1128.591,181.744 L1131.916,182.920 L1135.314,183.860 L1138.770,184.559 L1144.025,185.150 L1149.313,185.185 L1154.575,184.663 L1158.898,183.808 L1163.130,182.578 L1168.042,180.619 L1171.959,178.599 L1176.403,175.734 L1180.522,172.418 L1183.672,169.336 L1187.078,165.291 L1189.579,161.662 L1192.146,157.039 L1194.212,152.172 L1195.535,147.968 L1196.629,142.795 L1197.122,138.415 L1197.228,134.009 L1196.948,129.611 L1196.283,125.254 L1195.240,120.972 L1193.825,116.798 L1192.049,112.765 L1189.927,108.902 L1187.475,105.240 L1184.711,101.808 L1181.739,98.682 L1177.653,94.720 L1172.955,90.460 L1167.603,85.932 L1162.037,81.528 L1155.787,76.891 L1148.328,71.708 L1140.643,66.690 L1132.244,61.501 L1122.603,55.832 L1108.428,47.871 L1082.957,33.996 L1076.183,30.463 L1069.277,27.104 L1061.648,23.679 L1054.467,20.730 L1047.154,18.000 L1039.709,15.505 L1032.134,13.262 L1025.077,11.440 L1017.260,9.726 L1009.988,8.420 L1003.966,7.549 L997.883,6.865 L991.742,6.374 L985.548,6.084 L979.226,6.001 L973.038,6.113 L966.866,6.398 L959.941,6.916 L953.040,7.631 L946.166,8.535 L939.320,9.618 L932.505,10.871 L925.722,12.284 L918.226,14.034 L910.775,15.962 L903.373,18.057 L896.023,20.311 L888.000,22.962 L880.768,25.518 L872.885,28.479 L865.081,31.585 L857.363,34.827 L849.735,38.193 L842.204,41.672 L834.774,45.254 L826.793,49.268 L818.949,53.378 L811.250,57.573 L803.705,61.840 L795.714,66.528 L787.924,71.270 L779.612,76.522 L792.349,85.594 L808.337,97.637Z"],["M459.168,-133.602 L452.708,-140.769 L433.860,-162.305 L426.852,-169.782 L423.295,-173.143 L420.538,-175.343 L418.374,-176.862 L415.369,-178.707 L412.242,-180.337 L409.009,-181.744 L405.684,-182.920 L402.286,-183.860 L398.830,-184.559 L393.575,-185.150 L388.287,-185.185 L383.025,-184.663 L378.702,-183.808 L374.470,-182.578 L369.558,-180.619 L365.641,-178.599 L361.197,-175.734 L357.078,-172.418 L353.928,-169.336 L350.522,-165.291 L348.021,-161.662 L345.454,-157.039 L343.388,-152.172 L342.065,-147.968 L340.971,-142.795 L340.426,-137.535 L340.362,-134.891 L340.494,-131.367 L341.153,-126.120 L341.898,-122.674 L342.614,-120.128 L343.775,-116.798 L344.798,-114.359 L346.359,-111.197 L347.673,-108.902 L350.654,-104.535 L352.313,-102.475 L354.688,-99.869 L358.291,-96.294 L362.057,-92.771 L369.997,-85.932 L378.902,-79.014 L388.264,-72.389 L398.517,-65.705 L409.619,-58.962 L422.601,-51.520 L439.510,-42.220 L441.661,-52.230 L444.224,-61.988 L447.209,-71.578 L450.905,-81.764 L454.447,-90.311 L458.666,-99.376 L461.715,-105.338 L464.550,-110.517 L467.905,-116.260 L471.196,-121.540 L465.162,-127.342 L459.168,-133.602Z","M563.016,-6.069 L570.734,-6.398 L578.427,-6.986 L586.090,-7.816 L593.719,-8.877 L601.313,-10.154 L609.621,-11.796 L617.878,-13.669 L626.082,-15.761 L634.227,-18.057 L642.309,-20.545 L651.051,-23.462 L659.707,-26.577 L668.273,-29.873 L676.740,-33.338 L685.794,-37.263 L694.035,-41.032 L702.826,-45.254 L711.466,-49.607 L719.944,-54.072 L728.882,-58.988 L737.607,-63.996 L752.617,-73.105 L766.828,-82.334 L774.939,-87.885 L782.719,-93.421 L801.816,-107.721 L807.946,-111.765 L814.294,-115.461 L818.197,-117.507 L822.167,-119.420 L826.199,-121.200 L830.289,-122.843 L834.431,-124.349 L838.621,-125.715 L842.855,-126.939 L847.604,-128.133 L854.803,-129.589 L862.072,-130.642 L869.388,-131.287 L876.729,-131.523 L884.072,-131.349 L891.393,-130.765 L898.671,-129.773 L905.882,-128.377 L913.474,-126.446 L920.938,-124.067 L928.699,-121.057 L935.815,-117.781 L942.724,-114.087 L949.400,-109.988 L955.821,-105.499 L962.118,-100.504 L970.125,-99.676 L977.382,-99.315 L981.712,-99.303 L986.176,-99.495 L990.670,-99.904 L995.202,-100.527 L999.780,-101.366 L1004.405,-102.420 L1009.078,-103.689 L1013.799,-105.172 L1018.932,-107.007 L1024.109,-109.086 L1029.323,-111.403 L1034.564,-113.953 L1039.797,-116.712 L1042.852,-118.495 L1046.564,-120.922 L1050.418,-123.740 L1046.009,-129.688 L1041.064,-135.880 L1035.892,-141.882 L1030.501,-147.688 L1024.897,-153.290 L1019.088,-158.678 L1013.083,-163.847 L1006.890,-168.789 L1000.517,-173.497 L993.973,-177.964 L987.267,-182.185 L981.102,-185.767 L974.115,-189.503 L966.993,-192.977 L959.748,-196.182 L952.387,-199.116 L944.923,-201.774 L937.365,-204.152 L929.724,-206.248 L922.010,-208.057 L915.014,-209.439 L907.192,-210.698 L899.328,-211.666 L891.433,-212.340 L883.519,-212.719 L875.596,-212.804 L867.676,-212.594 L860.558,-212.153 L852.673,-211.383 L844.821,-210.321 L837.014,-208.967 L829.263,-207.323 L822.344,-205.598 L815.487,-203.642 L808.698,-201.457 L801.987,-199.046 L794.630,-196.106 L788.106,-193.226 L781.682,-190.130 L775.366,-186.821 L766.446,-181.671 L757.785,-176.095 L751.313,-171.525 L739.167,-162.289 L730.205,-155.797 L719.633,-148.563 L708.873,-141.620 L697.042,-134.440 L685.261,-127.739 L673.673,-121.577 L661.828,-115.717 L650.957,-110.736 L640.001,-106.113 L629.599,-102.110 L619.231,-98.513 L608.952,-95.362 L599.379,-92.826 L589.987,-90.743 L580.665,-89.113 L576.139,-84.850 L572.132,-80.678 L568.048,-75.973 L564.480,-71.420 L560.889,-66.329 L557.796,-61.440 L554.943,-56.408 L552.148,-50.841 L549.645,-45.135 L547.444,-39.308 L545.549,-33.373 L543.966,-27.348 L542.545,-20.372 L541.492,-12.881 L540.986,-6.747 L548.604,-6.220 L555.515,-6.012 L563.016,-6.069Z","M1089.377,-17.413 L1088.788,-23.507 L1081.002,-19.454 L1073.774,-15.960 L1066.367,-12.646 L1058.833,-9.553 L1051.178,-6.695 L1043.965,-4.266 L1036.656,-2.066 L1028.819,0.000 L1036.656,2.066 L1043.965,4.266 L1051.178,6.695 L1058.833,9.553 L1066.367,12.646 L1073.774,15.960 L1081.002,19.454 L1088.788,23.507 L1089.377,17.413 L1089.759,11.879 L1089.996,6.338 L1090.091,0.000 L1089.996,-6.338 L1089.759,-11.879 L1089.377,-17.413Z","M543.966,27.348 L545.549,33.373 L547.444,39.308 L549.645,45.135 L552.148,50.841 L554.943,56.408 L557.796,61.440 L560.889,66.329 L564.480,71.420 L568.048,75.973 L572.132,80.678 L576.139,84.850 L580.665,89.113 L589.987,90.743 L599.379,92.826 L608.952,95.362 L619.231,98.513 L629.599,102.110 L640.001,106.113 L650.957,110.736 L661.828,115.717 L673.673,121.577 L685.261,127.739 L697.042,134.440 L708.873,141.620 L719.633,148.563 L730.205,155.797 L739.167,162.289 L751.313,171.525 L757.785,176.095 L766.446,181.671 L775.366,186.821 L781.682,190.130 L788.106,193.226 L794.630,196.106 L801.987,199.046 L808.698,201.457 L815.487,203.642 L822.344,205.598 L829.263,207.323 L837.014,208.967 L844.821,210.321 L852.673,211.383 L860.558,212.153 L867.676,212.594 L875.596,212.804 L883.519,212.719 L891.433,212.340 L899.328,211.666 L907.192,210.698 L915.014,209.439 L922.010,208.057 L929.724,206.248 L937.365,204.152 L944.923,201.774 L952.387,199.116 L959.748,196.182 L966.993,192.977 L974.115,189.503 L981.102,185.767 L987.267,182.185 L993.973,177.964 L1000.517,173.497 L1006.890,168.789 L1013.083,163.847 L1019.088,158.678 L1024.897,153.290 L1030.501,147.688 L1035.892,141.882 L1041.064,135.880 L1046.009,129.688 L1050.418,123.740 L1046.564,120.922 L1042.852,118.495 L1039.797,116.712 L1034.564,113.953 L1029.323,111.403 L1024.109,109.086 L1018.932,107.007 L1013.799,105.172 L1009.078,103.689 L1004.405,102.420 L999.780,101.366 L995.202,100.527 L990.670,99.904 L986.176,99.495 L981.712,99.303 L977.382,99.315 L970.125,99.676 L962.118,100.504 L955.821,105.499 L949.400,109.988 L942.724,114.087 L935.815,117.781 L928.699,121.057 L920.938,124.067 L913.474,126.446 L905.882,128.377 L898.671,129.773 L891.393,130.765 L884.072,131.349 L876.729,131.523 L869.388,131.287 L862.072,130.642 L854.803,129.589 L847.604,128.133 L842.855,126.939 L838.621,125.715 L834.431,124.349 L830.289,122.843 L826.199,121.200 L822.167,119.420 L818.197,117.507 L814.294,115.461 L807.946,111.765 L801.816,107.721 L782.719,93.421 L774.939,87.885 L766.828,82.334 L752.617,73.105 L737.607,63.996 L728.882,58.988 L719.944,54.072 L711.466,49.607 L702.826,45.254 L694.035,41.032 L685.794,37.263 L676.740,33.338 L668.273,29.873 L659.707,26.577 L651.051,23.462 L642.309,20.545 L634.227,18.057 L626.082,15.761 L617.878,13.669 L609.621,11.796 L601.313,10.154 L593.719,8.877 L586.090,7.816 L578.427,6.986 L570.734,6.398 L563.016,6.069 L555.515,6.012 L548.604,6.220 L540.986,6.747 L541.492,12.881 L542.545,20.372 L543.966,27.348Z","M461.715,105.338 L458.666,99.376 L454.447,90.311 L450.905,81.764 L447.209,71.578 L444.224,61.988 L441.661,52.230 L439.510,42.220 L422.601,51.520 L409.619,58.962 L398.517,65.705 L388.264,72.389 L378.902,79.014 L369.997,85.932 L362.057,92.771 L358.291,96.294 L354.688,99.869 L352.313,102.475 L350.654,104.535 L347.673,108.902 L346.359,111.197 L344.798,114.359 L343.775,116.798 L342.614,120.128 L341.898,122.674 L341.153,126.120 L340.494,131.367 L340.362,134.891 L340.426,137.535 L340.971,142.795 L342.065,147.968 L343.388,152.172 L345.454,157.039 L348.021,161.662 L350.522,165.291 L353.928,169.336 L357.078,172.418 L361.197,175.734 L365.641,178.599 L369.558,180.619 L374.470,182.578 L378.702,183.808 L383.025,184.663 L388.287,185.185 L393.575,185.150 L398.830,184.559 L402.286,183.860 L405.684,182.920 L409.009,181.744 L412.242,180.337 L415.369,178.707 L418.374,176.862 L420.538,175.343 L423.295,173.143 L426.852,169.782 L433.860,162.305 L452.708,140.769 L459.168,133.602 L465.162,127.342 L471.196,121.540 L467.905,116.260 L464.550,110.517 L461.715,105.338Z"]];
 const authoredPaths=knotPaths.map(parts=>parts.map(d=>new Path2D(d)));
 const idleWeave=createIdleKnot(authoredPaths);
 function foldCenter(width,height){
  const t=params.rotation*Math.PI/180,y=.10*height/Math.min(height,width*1.12);
  return [-Math.sin(t)*y,Math.cos(t)*y];
 }
 const GPU_VERTEX="#version 300 es\nprecision highp float;\nout vec2 vUv;\nvoid main(){\n vec2 p=vec2(float((gl_VertexID << 1)&2),float(gl_VertexID&2));\n vUv=p;gl_Position=vec4(2.*p-1.,0.,1.);\n}";
 const GPU_FIELD="#version 300 es\nprecision highp float;\nin vec2 vUv;out vec4 outColor;\nuniform vec2 uPhase,uFoldCenter;\nuniform sampler2D uGuide;\nuniform float uIdle;\nuniform float uSwirl,uScale,uSheen;\nuint hash4(ivec4 x) {\n uvec4 k=uvec4(x)*uvec4(1597334677u,3812015801u,958689733u,2798796415u);\n uint h=k.x^k.y^k.z^k.w;h^=h>>16;h*=2246822519u;h^=h>>13;h*=3266489917u;return h^(h>>16);\n}\nfloat vertex4(ivec4 i,vec4 x){\n float t=max(.60-dot(x,x),0.);\n uint h=hash4(i);vec4 g=vec4(float(h&1u),float((h>>1)&1u),float((h>>2)&1u),float((h>>3)&1u))*2.-1.;\n g[int((h>>4)&3u)]=0.;\n t*=t;return t*t*dot(g,x);\n}\n// Skew the 4-D lattice, rank the coordinates, sample the five simplex vertices.\nfloat simplex4(vec4 p){\n const float F=.3090169944,G=.1381966011;\n vec4 i=floor(p+dot(p,vec4(F))), x=p-i+dot(i,vec4(G));\n vec4 r=vec4(0.);\n for(int a=0;a<4;a++) for(int b=a+1;b<4;b++){\n   if(x[a]>x[b])r[a]+=1.;else r[b]+=1.;\n }\n vec4 a=step(vec4(3.),r), b=step(vec4(2.),r), c=step(vec4(1.),r);\n ivec4 j=ivec4(i);\n return 30.*(vertex4(j,x)+vertex4(j+ivec4(a),x-a+G)+vertex4(j+ivec4(b),x-b+2.*G)\n   +vertex4(j+ivec4(c),x-c+3.*G)+vertex4(j+ivec4(1),x-1.+4.*G));\n}\nfloat n(vec2 p,float shift){return simplex4(vec4(p,uPhase*.53+vec2(shift,shift*1.23)));}\nfloat island(vec2 q, vec2 center, vec2 width, float a){\n vec2 b=q-center;\n vec2 e=vec2(cos(a),sin(a));\n vec2 v=vec2(dot(e,b),dot(vec2(-e.y,e.x),b))/width;\n return exp(-dot(v,v));\n}\nvoid main(){\n vec2 screen=(vUv-.5)*2.;\n // Inverse advection compresses the existing moving reflection toward the center.\n // The guide remains at screen scale; it catches and curls the same field.\n vec2 p=screen+(screen-uFoldCenter)*(.94*uIdle);\n float c=uPhase.x,s=uPhase.y;\n float d=1.12+uScale*1.18;\n vec2 q=p*d;\n vec2 flow=vec2(n(q,2.1),n(q+vec2(2.,-1.3),6.2));\n vec2 w=p+(.17+.50*uSwirl)*flow;\n vec2 curl=vec2(n(w*d*.82+vec2(-1.4,.6),3.2),n(w*d*.96+vec2(.8,3.1),5.7));\n w+=(.09+.24*uSwirl)*curl;\n // A deforming area field, not the distance to a wave line.\n float a=island(w,vec2(-.42+.29*c,.40+.25*s),vec2(.48,.29),.66+1.1*s);\n float b=island(w,vec2(.46+.23*s,.24-.30*c),vec2(.37,.52),-.75+.72*c);\n float k=island(w,vec2(-.34+.33*s,-.57+.22*c),vec2(.54,.28),-.46-1.05*s);\n float e=island(w,vec2(.54-.33*c,-.56-.16*s),vec2(.33,.23),.9+s);\n float relief=n(w*(1.55+uScale*.9),.21);\n float fold=n(w*(2.8+uScale*.86)+vec2(.52,-.3),4.47);\n a*=.71+.29*c;b*=.75+.23*s;k*=.71-.26*c;e*=.56-.33*s;\n float body=1.-(1.-a)*(1.-b)*(1.-k)*(1.-e);\n float dark=island(w,vec2(-.11+.21*s,.03-.13*c),vec2(.51,.33),-1.+.55*s);\n float volume=max(0.,body*(1.-.67*dark)+(.19*relief+.08*fold)*sqrt(body));\n if(uIdle>.0001){\n  // The ribbon only biases the liquid volume before reflection and RGB splitting.\n  vec2 drift=screen+.079*(w-p)+vec2(.022*relief,.0265*fold);\n  float guide=texture(uGuide,drift*.5+.5).r;\n  float ripples=.80+.39*smoothstep(-.27,.27,.77*relief+.51*fold);\n  float wake=guide*ripples;\n  float carried=volume*(1.-.91*smoothstep(.10,.96,uIdle));\n  float gathered=.98*wake*smoothstep(.02,.88,uIdle);\n  volume=carried+gathered;\n }\n float sheen=(.65+.47*relief+.25*fold);\n float base=.015+.64*pow(volume,1.42);\n float white=(.14+.56*uSheen)*pow(volume,2.7)*sheen;\n outColor=vec4(clamp(base+white,0.,1.),.5+.5*flow,1.);\n\n}";
 const GPU_DOTS="#version 300 es\nprecision highp float;\nin vec2 vUv;out vec4 outColor;\nuniform sampler2D uField,uBrand;\nuniform vec2 uCss,uPhase;\nuniform float uArtHeight,uCenterY,uSpreadX;\nuniform float uOpen,uDensity,uRotation,uChromatic,uDot,uFeather,uCorner,uVignette;\nuniform int uHasBrand,uLight;\nuniform float uWeave;\nfloat wave(vec2 p){return texture(uField,p*.5+.5).r;}\nfloat rounded(vec2 p,vec2 halfSize,float radius){\n vec2 q=abs(p)-halfSize+radius;return min(max(q.x,q.y),0.)+length(max(q,0.))-radius;\n}\nbool inside(vec2 uv){return all(greaterThanEqual(uv,vec2(0.)))&&all(lessThan(uv,vec2(1.)));}\nvoid main(){\n float artHeight=uArtHeight;\n float aspect=uCss.x/artHeight;\n vec2 mid=vec2(uCss.x*.5,uCenterY);\n vec2 coords=vec2(vUv.x,1.-vUv.y)*uCss;\n vec2 p=(vec2(coords.x-mid.x,mid.y-coords.y))*2./artHeight;\n // Original V2 lattice and chromatic split, independent of viewport resolution.\n float a=radians(uRotation),gridScale=.5*uDensity;\n mat2 rot=mat2(cos(a),sin(a),-sin(a),cos(a));\n vec2 grid=(rot*p)*gridScale;\n vec2 cell=floor(grid)+.5,within=grid-cell,sampleP=cell/gridScale;\n vec2 uv=vec2(.5,-.5)*transpose(rot)*sampleP*artHeight/uCss+mid/uCss;\n sampleP.x/=uSpreadX;\n vec2 flow=texture(uField,sampleP*.5+.5).gb*2.-1.;\n float origin=wave(sampleP);\n vec2 grad=vec2(wave(sampleP+vec2(.033,0.))-wave(sampleP-vec2(.033,0.)),\n                wave(sampleP+vec2(0.,.033))-wave(sampleP-vec2(0.,.033)));\n float edgeColor=smoothstep(.008,.11,length(grad))*(1.-.80*smoothstep(.56,.92,origin));\n float release=smoothstep(.05,1.,uOpen);\n float chromatic=uChromatic*mix(1.,.34,uWeave);\n vec2 split=chromatic*edgeColor*(vec2(.092,-.074)+.126*flow);\n vec3 bands=vec3(wave(sampleP+split)*.96,wave(sampleP+split*.06),wave(sampleP-split*1.20)*1.04);\n bands=mix(vec3(origin),bands,smoothstep(0.,.24,chromatic)*(.51+.35*edgeColor));\n float radius=uDot*clamp(.12+pow(origin,.68)*1.06,.10,1.);\n float d=length(within),aa=max(.018,length(fwidth(grid)));\n if(uLight==1){radius=min(.42,radius*.86);aa=min(aa,.18);}\n\n float dotMask=1.-smoothstep(radius-aa*.5,radius+aa*.5,d);\n vec2 frame=vec2(min(.86*aspect,1.04),.84);\n float edge=1.-smoothstep(-uFeather,.012,rounded(vec2(p.x/uSpreadX,p.y),frame,uCorner));\n float shade=1.-uVignette*.84*smoothstep(.22,1.01,length(vec2(p.x/uSpreadX,p.y)/frame)*.707);\n // Same low-level reflection and dot light as the standalone demo.\n vec3 pixel=vec3(.010,.012,.018)+.033*bands+pow(max(bands,0.),vec3(.93))*dotMask*1.46;\n vec3 reflectRGB=clamp(vec3(.025,.027,.031)+pixel,0.,1.);\n // Keep a small band of light through the handoff, rather than fading to black.\n float inBetween=4.*uWeave*(1.-uWeave);\n float baseAlpha=min(.925,.89*release+.15*inBetween)*edge*shade*smoothstep(.014,.19,origin);\n if(uLight==1){\n  baseAlpha*=.50;\n  float depth=smoothstep(.10,.75,origin);\n  float tone=dot(reflectRGB,vec3(.299,.587,.114));\n  vec3 hue=clamp(reflectRGB-vec3(tone),vec3(-.24),vec3(.24));\n  // Light-theme pigments travel with the liquid; do not tint the paper between dots.\n  float ribbon=.5+.5*sin(2.65*sampleP.x-1.55*sampleP.y+.78*flow.x-.56*flow.y+dot(uPhase,vec2(.58,.72)));\n  vec3 pigment=mix(vec3(.025,.62,.72),vec3(.075,.34,.92),smoothstep(.10,.44,ribbon));\n  pigment=mix(pigment,vec3(.51,.20,.84),smoothstep(.52,.76,ribbon));\n  pigment=mix(pigment,vec3(.93,.31,.28),smoothstep(.81,.99,ribbon));\n  reflectRGB=clamp(pigment*(.87+.13*depth)+.30*hue,0.,1.);\n }\n float saturation=1.+.86*(uChromatic-.50);\n if(saturation!=1.){\n  float luminance=dot(reflectRGB,vec3(.299,.587,.114));\n  reflectRGB=clamp(mix(vec3(luminance),reflectRGB,saturation),0.,1.);\n }\n bool mobile=uCss.x<540.;\n float markW=min(min(uCss.x*.94,680.),uCss.y*2.3);\n vec2 markUV=(uv-vec2(mobile?.50:.58,mobile?.74:.70))*uCss/vec2(markW,markW*250./660.)+.5;\n float mark=uHasBrand==1&&inside(markUV)?texture(uBrand,markUV).r:0.;\n // Same reflections as generating; no separate logo color or clipped pixels.\n float idleGlow=uWeave*.78*smoothstep(.055,.53,origin);\n float liquidAlpha=baseAlpha+(1.-baseAlpha)*idleGlow;\n // Only the expanded liquid gets its neutral midtone haze cleared.\n // The knot, saturated highlights, and animation field are untouched.\n float openClear=smoothstep(.52,.92,release)*(1.-smoothstep(.015,.13,uWeave))*smoothstep(1.24,1.64,aspect);\n float hueRange=max(max(bands.r,bands.g),bands.b)-min(min(bands.r,bands.g),bands.b);\n float dotCover=dotMask*smoothstep(.09,.43,origin);\n float keep=max(dotCover,smoothstep(.027,.14,hueRange));\n liquidAlpha*=mix(1.,keep,openClear);\n // On a light surface the gap between dots stays clear, not gray.\n if(uLight==1) liquidAlpha=.86*smoothstep(.085,.67,origin)*dotMask;\n float symbol=clamp(mark*(.36+.44*smoothstep(.035,.77,origin)),0.,1.);\n float markMask=1.-smoothstep(.38-aa*.5,.38+aa*.5,d);\n float label=symbol*markMask*(uLight==1?.76:1.);\n vec3 ink=uLight==1?vec3(.23,.34,.62):mix(vec3(.21,.46,.86),vec3(.96,.61,.34),smoothstep(.10,.85,flow.x*.5+.5));\n float alpha=label+liquidAlpha*(1.-label);\n outColor=vec4((ink*label+reflectRGB*liquidAlpha*(1.-label))/max(.001,alpha),alpha);\n}";
 function makeGpu(){
  const surface=document.createElement('canvas');
  surface.className=canvas.className;surface.hidden=true;surface.setAttribute('aria-hidden','true');
  canvas.after(surface);
  let gl;
  try{
   gl=surface.getContext('webgl2',{alpha:true,antialias:false,depth:false,stencil:false,premultipliedAlpha:false,powerPreference:'low-power'});
   if(!gl){surface.remove();return null;}
   const compile=(kind,src)=>{const sh=gl.createShader(kind);gl.shaderSource(sh,src);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));return sh;};
   const quad=compile(gl.VERTEX_SHADER,GPU_VERTEX);
   const make=(src,names)=>{
    const program=gl.createProgram(), fragment=compile(gl.FRAGMENT_SHADER,src);
    gl.attachShader(program,quad);gl.attachShader(program,fragment);gl.linkProgram(program);
    if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));
    gl.deleteShader(fragment);
    return {program,u:Object.fromEntries(names.split(' ').map(n=>[n,gl.getUniformLocation(program,n)]))};
   };
   const field=make(GPU_FIELD,'uPhase uSwirl uScale uSheen uGuide uIdle uFoldCenter');
   const dots=make(GPU_DOTS,'uField uBrand uCss uPhase uOpen uWeave uHasBrand uLight uArtHeight uCenterY uSpreadX uDensity uRotation uChromatic uDot uFeather uCorner uVignette');
   gl.deleteShader(quad);gl.bindVertexArray(gl.createVertexArray());
   gl.pixelStorei(gl.UNPACK_ALIGNMENT,1);
   const texture=()=>{const t=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,t);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);return t;};
   const fieldTexture=texture(), fieldSize=152;
   gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,fieldSize,fieldSize,0,gl.RGBA,gl.UNSIGNED_BYTE,null);
   const buffer=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,buffer);
   gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,fieldTexture,0);
   if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Incomplete fluid buffer');
   gl.bindFramebuffer(gl.FRAMEBUFFER,null);
   const guide=texture();
   gl.texImage2D(gl.TEXTURE_2D,0,gl.R8,idleWeave.W,idleWeave.H,0,gl.RED,gl.UNSIGNED_BYTE,idleWeave.bytes);
   let sentWeave=-1;
   const mark=texture();
   gl.texImage2D(gl.TEXTURE_2D,0,gl.R8,1,1,0,gl.RED,gl.UNSIGNED_BYTE,new Uint8Array(1));
   let sentAlpha=null;
   gl.useProgram(dots.program);
   gl.uniform1i(dots.u.uField,0);gl.uniform1i(dots.u.uBrand,2);
   gl.useProgram(field.program);gl.uniform1i(field.u.uGuide,1);
   const bind=(index,tex)=>{gl.activeTexture(gl.TEXTURE0+index);gl.bindTexture(gl.TEXTURE_2D,tex);};
   surface.hidden=false;canvas.hidden=true;
   surface.addEventListener('webglcontextlost',()=>{
    gpu=null;surface.remove();canvas.hidden=false;sync();
   },{once:true});
   return (rect,W,H,layout)=>{
    if(surface.width!==W||surface.height!==H){surface.width=W;surface.height=H;}
    const c=Math.cos(phase),s=Math.sin(phase);
    gl.bindFramebuffer(gl.FRAMEBUFFER,buffer);gl.viewport(0,0,fieldSize,fieldSize);
    gl.useProgram(field.program);gl.uniform2f(field.u.uPhase,c,s);
    const weave=weaveWeight();
    gl.uniform1f(field.u.uIdle,weave);
    gl.uniform2f(field.u.uFoldCenter,...foldCenter(rect.width,layout.virtualHeight));
    bind(1,guide);
    if(weave>0&&sentWeave!==idleWeave.version){
     gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,idleWeave.W,idleWeave.H,gl.RED,gl.UNSIGNED_BYTE,idleWeave.bytes);sentWeave=idleWeave.version;
    }
    gl.uniform1f(field.u.uSwirl,params.swirl);gl.uniform1f(field.u.uScale,params.scale);gl.uniform1f(field.u.uSheen,params.sheen);
    gl.drawArrays(gl.TRIANGLES,0,3);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.viewport(0,0,W,H);gl.useProgram(dots.program);
    bind(0,fieldTexture);
    bind(2,mark);
    if(brandAlpha&&sentAlpha!==brandAlpha){
     gl.texImage2D(gl.TEXTURE_2D,0,gl.R8,stampW,stampH,0,gl.RED,gl.UNSIGNED_BYTE,brandAlpha);sentAlpha=brandAlpha;
    }
    gl.uniform2f(dots.u.uCss,rect.width,rect.height);gl.uniform2f(dots.u.uPhase,c,s);gl.uniform1f(dots.u.uOpen,openness);
    gl.uniform1f(dots.u.uArtHeight,layout.artHeight);
    gl.uniform1f(dots.u.uCenterY,layout.centerY);
    gl.uniform1f(dots.u.uSpreadX,layout.spreadX);
    gl.uniform1f(dots.u.uWeave,weave);gl.uniform1i(dots.u.uHasBrand,brandAlpha?1:0);
    gl.uniform1i(dots.u.uLight,isLight?1:0);
    gl.uniform1f(dots.u.uDensity,params.density);gl.uniform1f(dots.u.uRotation,params.rotation);
    gl.uniform1f(dots.u.uChromatic,params.chromatic);gl.uniform1f(dots.u.uDot,params.dot);
    gl.uniform1f(dots.u.uFeather,params.feather);gl.uniform1f(dots.u.uCorner,params.corner);gl.uniform1f(dots.u.uVignette,params.vignette);
    gl.drawArrays(gl.TRIANGLES,0,3);
   };
  }catch(error){console.warn('WebGL unavailable:',error.message);surface.remove();return null;}
 }

 const compatibilityOnly=new URLSearchParams(location.search).get('lite')==='1';
 let gpu=compatibilityOnly?null:makeGpu(),softFrame=null;
 function draw(){
  const rect={width:box.clientWidth,height:box.clientHeight};
  // Fit native display pixels on typical Retina screens without an unbounded backing buffer.
  const budget=4600000, ratio=Math.min(devicePixelRatio||1,gpu?4:2,Math.max(1,Math.sqrt(budget/Math.max(1,rect.width*rect.height))));
  const W=Math.round(rect.width*ratio),H=Math.round(rect.height*ratio);
  if(W<1||H<1)return;
  const weave=weaveWeight(), expand=1-weave;
  const overviewHeight=rect.width<540?245:330;
  const idleHeight=rect.width<540?Math.max(overviewHeight,Math.min(390,rect.height*.9)):Math.max(overviewHeight,Math.min(550,rect.height*.88));
  // Center the idle knot in the conversation's reading area, not the full canvas.
  const fullCenter=rect.height*.50;
  let idleCenter=fullCenter;
  if(weave>0&&logoChatMix>0){
   const surfaceTop=box.getBoundingClientRect().top;
   const readingCenter=(tabbar.getBoundingClientRect().bottom+composer.getBoundingClientRect().top)*.5-surfaceTop;
   idleCenter=fullCenter+(readingCenter-fullCenter)*logoChatMix;
  }
  const idleY=idleCenter+.05*idleHeight;
  const virtualHeight=idleHeight+(rect.height-idleHeight)*expand;
  const artHeightCss=Math.min(virtualHeight,rect.width*1.12);
  const centerY=idleY+(rect.height*.53-idleY)*expand;
  const spreadX=1+(Math.max(1,rect.width/artHeightCss)-1)*expand*.88;
  const layout={virtualHeight,artHeight:artHeightCss,centerY,spreadX};
  if(weave>0)idleWeave.render(weaveClock,rect.width,virtualHeight,params.rotation,2.35*(1+.20*logoChatMix));
  if(gpu){gpu(rect,W,H,layout);box.closest(".figure").setAttribute("data-rendered","");return;}
  if(canvas.width!==W||canvas.height!==H){canvas.width=W;canvas.height=H;}
  if(!softFrame||softFrame.width!==W||softFrame.height!==H)softFrame=gfx.createImageData(W,H);
  const pixels=softFrame.data;pixels.fill(0);
  updateField(Math.cos(phase),Math.sin(phase),weave,...foldCenter(rect.width,layout.virtualHeight));
  const mobile=W/ratio<540,artHeight=layout.artHeight*ratio;
  const pitch=artHeight/params.density,theta=params.rotation*Math.PI/180,ca=Math.cos(theta),sa=Math.sin(theta);
  const cx=W*.50,cy=layout.centerY*ratio,cols=Math.ceil((W+H*Math.abs(sa))/2/pitch)+2,rows=Math.ceil((H*1.10+W*Math.abs(sa))/2/pitch)+2;
  const frameX=Math.min(.86*W/artHeight,1.04),frameY=.84;
  const markW=Math.min(W*.94,680*ratio,H*2.3),markH=markW*stampH/stampW;
  const markX=W*(mobile?.50:.58),markY=H*(mobile?.74:.70);
  const release=smooth(.05,1,openness),light=isLight;
  const openClear=smooth(.52,.92,release)*(1-smooth(.015,.13,weave))*smooth(1.24,1.64,W/artHeight);
  const lightCos=light?Math.cos(phase):0,lightSin=light?Math.sin(phase):0;
  const saturation=1+.86*(params.chromatic-.50);
  for(let j=-rows;j<=rows;j++)for(let i=-cols;i<=cols;i++){
   const u=(i+.5)*2/params.density/layout.spreadX,v=(j+.5)*2/params.density;
   const x=cx+((i+.5)*ca+(j+.5)*sa)*pitch,y=cy+((i+.5)*sa-(j+.5)*ca)*pitch;
   if(x<0||y<0||x>W||y>H)continue;
   const px=2*(x-cx)/artHeight,py=2*(cy-y)/artHeight;
   const ex=Math.abs(px/layout.spreadX)-frameX+params.corner,ey=Math.abs(py)-frameY+params.corner;
   const edge=1-smooth(-params.feather,.012,Math.min(Math.max(ex,ey),0)+Math.hypot(Math.max(ex,0),Math.max(ey,0))-params.corner);
   const mx=(x-markX)/markW+.5,my=(y-markY)/markH+.5;
   const mark=brandAlpha&&mx>=0&&mx<1&&my>=0&&my<1?brandAlpha[Math.floor(my*stampH)*stampW+Math.floor(mx*stampW)]/255:0;
   if(edge<.002&&mark===0&&weave===0)continue;
   const f=lookup(u,v,0),wx=lookup(u,v,1),wy=lookup(u,v,2);
   const gx=lookup(u+.033,v,0)-lookup(u-.033,v,0),gy=lookup(u,v+.033,0)-lookup(u,v-.033,0);
   const ec=smooth(.008,.11,Math.hypot(gx,gy))*(1-.80*smooth(.56,.92,f));
   const chromatic=params.chromatic*(1-.66*weave);
   const dx=chromatic*ec*(.092+.126*wx),dy=chromatic*ec*(-.074+.126*wy),sep=smooth(0,.24,chromatic)*(.51+.35*ec);
   const red=f+(lookup(u+dx,v+dy,0)*.96-f)*sep,green=f+(lookup(u+.06*dx,v+.06*dy,0)-f)*sep,blue=f+(lookup(u-1.20*dx,v-1.20*dy,0)*1.04-f)*sep;
   const shade=1-params.vignette*.84*smooth(.22,1.01,Math.hypot(px/layout.spreadX/frameX,py/frameY)*.707);
   const baseAlpha=Math.min(.925,.89*release+.60*weave*(1-weave))*edge*shade*smooth(.014,.19,f)*(light?.50:1);
   const idleGlow=weave*.78*smooth(.055,.53,f);
   const flatAlpha=baseAlpha+(1-baseAlpha)*idleGlow;
   const fieldCover=openClear?smooth(.09,.43,f):1;
   const hueCover=openClear?smooth(.027,.14,Math.max(red,green,blue)-Math.min(red,green,blue)):1;
   const strength=light?smooth(.10,.75,f):0;
   const symbol=clamp(mark*(.36+.44*smooth(.035,.77,f)))*(light?.76:1);
   if(baseAlpha+idleGlow+symbol<.005)continue;
   const rawRadius=pitch*params.dot*clamp(.12+f**.68*1.06,.10,1),reach=pitch*.72+.5;
   const radius=light?Math.min(pitch*.42,rawRadius*.86):rawRadius;
   const lightInk=light?.86*smooth(.085,.67,f):0;
   let pigmentR=0,pigmentG=0,pigmentB=0,inkDepth=0;
   if(light){
    const ribbon=.5+.5*Math.sin(2.65*u-1.55*v+.78*wx-.56*wy+.58*lightCos+.72*lightSin);
    const blue=smooth(.10,.44,ribbon),violet=smooth(.52,.76,ribbon),coral=smooth(.81,.99,ribbon);
    const cyanWeight=(1-blue)*(1-violet)*(1-coral),blueWeight=blue*(1-violet)*(1-coral),violetWeight=violet*(1-coral);
    pigmentR=.025*cyanWeight+.075*blueWeight+.51*violetWeight+.93*coral;
    pigmentG=.62*cyanWeight+.34*blueWeight+.20*violetWeight+.31*coral;
    pigmentB=.72*cyanWeight+.92*blueWeight+.84*violetWeight+.28*coral;
    inkDepth=.87+.13*strength;
   }
   const t=smooth(.10,.85,wx*.5+.5);
   const ir=light?.23:.21+.75*t,ig=light?.34:.46+.15*t,ib=light?.62:.86-.52*t;
   const dotR=1.46*red**.93,dotG=1.46*green**.93,dotB=1.46*blue**.93;
   for(let yy=Math.max(0,Math.floor(y-reach));yy<Math.min(H,Math.ceil(y+reach));yy++){
    for(let xx=Math.max(0,Math.floor(x-reach));xx<Math.min(W,Math.ceil(x+reach));xx++){
     const bx=xx+.5-x,by=yy+.5-y;
     if(Math.max(Math.abs(bx*ca-by*sa),Math.abs(bx*sa+by*ca))>pitch*.50001)continue;
     const r=Math.hypot(bx,by),dm=clamp(radius+.5-r),label=symbol*clamp(pitch*.38+.5-r);
     const flat=light?lightInk*dm:flatAlpha*(1-openClear*(1-Math.max(dm*fieldCover,hueCover)));
     const a=label+flat*(1-label);if(a<.003)continue;
     const idx=(yy*W+xx)*4,remaining=flat*(1-label);
     const r0=clamp(.035+.033*red+dotR*dm),g0=clamp(.039+.033*green+dotG*dm),b0=clamp(.049+.033*blue+dotB*dm);
     const tone=light?.299*r0+.587*g0+.114*b0:0;
     let r1=light?clamp(pigmentR*inkDepth+.30*clamp(r0-tone,-.24,.24)):r0;
     let g1=light?clamp(pigmentG*inkDepth+.30*clamp(g0-tone,-.24,.24)):g0;
     let b1=light?clamp(pigmentB*inkDepth+.30*clamp(b0-tone,-.24,.24)):b0;
     if(saturation!==1){
      const lum=.299*r1+.587*g1+.114*b1;
      r1=clamp(lum+(r1-lum)*saturation);g1=clamp(lum+(g1-lum)*saturation);b1=clamp(lum+(b1-lum)*saturation);
     }
     pixels[idx]=255*(ir*label+r1*remaining)/a;
     pixels[idx+1]=255*(ig*label+g1*remaining)/a;
     pixels[idx+2]=255*(ib*label+b1*remaining)/a;
     pixels[idx+3]=255*a;
    }
   }
  }
  gfx.putImageData(softFrame,0,0);box.closest(".figure").setAttribute("data-rendered","");
 }

 // A seamless time loop. Page scroll never controls the brand mark.
 const motion=matchMedia('(prefers-reduced-motion: reduce)');
 let shown=true,elapsed=0,painted=-1;
 function paint(){
  const p=motion.matches?.14:.14+.60*(.5-.5*Math.cos(2*Math.PI*elapsed/10400));
  const expansion=smooth(.08,.67,p);
  openness=expansion;
  idleMix=1-expansion;
  weaveClock=2410+Math.min(p,.65)*6300;
  phase=.34+3.15*smooth(0,.88,p)+.13*smooth(.76,1,p);
  params.chromatic=.50+.43*smooth(.14,.73,p);
  draw();
 }
 function tick(now){
   raf=0;
   if(!shown||document.hidden||motion.matches){last=0;return;}
   elapsed=(elapsed+(last?Math.min(now-last,72):0))%10400;last=now;
   if(now-painted>36){painted=now;paint();}
   raf=requestAnimationFrame(tick);
 }
 function sync(){
   if(raf){cancelAnimationFrame(raf);raf=0;}
   last=0;
   if(!shown||document.hidden)return;
   paint();
   if(!motion.matches)raf=requestAnimationFrame(tick);
 }
 new ResizeObserver(()=>{if(shown&&!document.hidden)paint()}).observe(box);
 new IntersectionObserver(([entry])=>{shown=entry.isIntersecting;sync()}).observe(box);
 document.addEventListener('visibilitychange',sync);
 motion.addEventListener('change',sync);
 sync();
})();
