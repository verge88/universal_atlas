// Camera-relative translation. The target follows the same delta to preserve orientation.
export function flightDelta(keys,forward,right,up,speed,dt){
 const axis=(a,b)=>Number(keys.has(a))-Number(keys.has(b));
 const f=axis('KeyW','KeyS'),r=axis('KeyD','KeyA'),u=axis('KeyE','KeyQ'),norm=Math.hypot(f,r,u);
 if(!norm)return [0,0,0];
 const scale=speed*Math.max(0,Math.min(.1,dt))*(keys.has('ShiftLeft')||keys.has('ShiftRight')?5:1)/norm;
 return forward.map((v,i)=>(v*f+right[i]*r+up[i]*u)*scale);
}
