// Deterministic artistic galaxy samples; no catalog object positions are modified.
export function rng(seed){let a=seed>>>0;return ()=>{a=(a+0x6D2B79F5)>>>0;let t=a;t=Math.imul(t^(t>>>15),t|1);t^=t+Math.imul(t^(t>>>7),t|61);return ((t^(t>>>14))>>>0)/4294967296}}
export function galaxyPoints(seed,count,type='spiral'){
 if(!['spiral','elliptical','irregular'].includes(type))throw RangeError('unknown morphology');
 if(!Number.isInteger(count)||count<0||count>200000)throw RangeError('invalid count');
 const random=rng(seed),normal=()=>Math.sqrt(-2*Math.log(Math.max(1e-12,random())))*Math.cos(2*Math.PI*random());
 const points=[];
 for(let i=0;i<count;i++){
  const bulge=random()<.22;
  let x,y,z;
  if(type==='elliptical'||bulge){
   const s=type==='elliptical'?.32:.12;
   x=normal()*s;y=normal()*s*.62;z=normal()*s*.8;
  }else if(type==='spiral'){
   const r=.04+.96*Math.sqrt(random()),a=(i%4)*Math.PI/2+5.4*r+normal()*(.13+.12*r);
   x=r*Math.cos(a);z=r*Math.sin(a);y=normal()*.025*(1+.5*r);
  }else{
   const a=random()*Math.PI*2,r=Math.sqrt(random());
   x=r*Math.cos(a)+normal()*.08;z=r*Math.sin(a)*.67;y=normal()*.12;
  }
  points.push([x,y,z,bulge?1:0]);
 }
 return points;
}
export function mapRecords(records,maxZ=1){
 return records.filter(o=>Number.isFinite(o.distance)&&o.distance>=0&&(o.z==null||o.z<=maxZ));
}
