// Renderer-independent deterministic cube-sphere terrain. All distances are in planet radii.
export const FACES=[
 [[1,0,0],[0,0,-1],[0,1,0]],[[-1,0,0],[0,0,1],[0,1,0]],
 [[0,1,0],[1,0,0],[0,0,-1]],[[0,-1,0],[1,0,0],[0,0,1]],
 [[0,0,1],[1,0,0],[0,1,0]],[[0,0,-1],[-1,0,0],[0,1,0]]
];
export const PRESETS={
 ocean:{label:'Океанический мир',radius:6371,amplitude:.0025,sea:true},
 desert:{label:'Пустынный мир',radius:3390,amplitude:.004,sea:false},
 ice:{label:'Ледяной мир',radius:2500,amplitude:.003,sea:false},
 rock:{label:'Каменистый мир',radius:1800,amplitude:.006,sea:false}
};
const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const normalize=v=>{const r=Math.hypot(...v);return v.map(x=>x/r)};
export function direction(face,u,v){const [n,a,b]=FACES[face];return normalize(n.map((x,i)=>x+u*a[i]+v*b[i]))}
function hash(x,y,z,seed){let h=Math.imul(x,374761393)^Math.imul(y,668265263)^Math.imul(z,1442695041)^Math.imul(seed,1274126177);h=Math.imul(h^(h>>>13),1274126177);return ((h^(h>>>16))>>>0)/4294967295*2-1}
const smooth=t=>t*t*(3-2*t);
const mix=(a,b,t)=>a+(b-a)*t;
export function noise(x,y,z,seed){
 const ix=Math.floor(x),iy=Math.floor(y),iz=Math.floor(z);
 const a=smooth(x-ix),b=smooth(y-iy),c=smooth(z-iz);
 const layer=k=>mix(mix(hash(ix,iy,k,seed),hash(ix+1,iy,k,seed),a),mix(hash(ix,iy+1,k,seed),hash(ix+1,iy+1,k,seed),a),b);
 return mix(layer(iz),layer(iz+1),c);
}
export function relief(d,seed,kind){
 const p=PRESETS[kind];let sum=0,weight=0,f=3,a=1;
 for(let i=0;i<7;i++){sum+=a*noise(d[0]*f,d[1]*f,d[2]*f,seed+i*997);weight+=a;f*=2.03;a*=.5}
 const raw=sum/weight;
 return {raw,height:p.amplitude*(p.sea?Math.max(0,raw):raw)};
}
export function surface(d,seed,kind){const r=1+relief(d,seed,kind).height;return d.map(x=>x*r)}
export function tint(d,raw,kind){
 if(kind==='ocean'){if(raw<=0)return [0.025,.14,.31];if(Math.abs(d[1])>.86||raw>.48)return [.78,.86,.92];return raw<.04?[.54,.46,.25]:[.12+raw*.38,.32+raw*.22,.12]}
 if(kind==='ice')return [.5+raw*.18,.68+raw*.15,.78+raw*.15];
 if(kind==='desert')return [.58+raw*.28,.29+raw*.20,.13+raw*.12];
 return [.34+raw*.22,.31+raw*.2,.29+raw*.19];
}
export function roots(){return FACES.map((_,face)=>({face,u:-1,v:-1,size:2,depth:0,id:String(face)}))}
export function children(n){const s=n.size/2;return Array.from({length:4},(_,i)=>({face:n.face,u:n.u+(i&1)*s,v:n.v+(i>>1)*s,size:s,depth:n.depth+1,id:n.id+String(i)}))}
export function score(n,camera){
 const center=direction(n.face,n.u+n.size/2,n.v+n.size/2);
 const distance=Math.hypot(...center.map((x,i)=>x-camera[i]));
 return n.size/Math.max(.00005,distance);
}
export function selectTiles(camera,{budget=120,threshold=.36,maxDepth=10}={}){
 const nodes=roots();
 while(nodes.length+3<=budget){
  let best=-1,value=threshold;
  for(let i=0;i<nodes.length;i++){const n=nodes[i];if(n.depth>=maxDepth)continue;const s=score(n,camera);if(s>value){best=i;value=s}}
  if(best<0)break;
  nodes.splice(best,1,...children(nodes[best]));
 }
 return nodes;
}
function normalAt(d,seed,kind){
 const ref=Math.abs(d[1])<.9?[0,1,0]:[1,0,0];
 const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
 const t=normalize(cross(ref,d)),b=cross(d,t),eps=.00004;
 const offset=(v,s)=>surface(normalize(d.map((x,i)=>x+s*eps*v[i])),seed,kind);
 const delta=v=>{const a=offset(v,1),b=offset(v,-1);return a.map((x,i)=>x-b[i])};
 return normalize(cross(delta(t),delta(b)));
}
// Patch-local vertices preserve float precision. Radial skirts mask T-junction gaps.
export function patch(n,seed,kind,res=12){
 if(!Number.isInteger(res)||res<2||res>128)throw new RangeError('invalid resolution');
 const origin=surface(direction(n.face,n.u+n.size/2,n.v+n.size/2),seed,kind);
 const positions=[],normals=[],colors=[],indices=[];
 const add=(d,drop=0)=>{const h=relief(d,seed,kind);positions.push(...d.map((x,i)=>x*(1+h.height-drop)-origin[i]));normals.push(...normalAt(d,seed,kind));colors.push(...tint(d,h.raw,kind));return positions.length/3-1};
 const dir=(x,y)=>direction(n.face,n.u+n.size*x/res,n.v+n.size*y/res);
 for(let y=0;y<=res;y++)for(let x=0;x<=res;x++)add(dir(x,y));
 const stride=res+1;
 for(let y=0;y<res;y++)for(let x=0;x<res;x++){const a=y*stride+x;indices.push(a,a+1,a+stride,a+1,a+stride+1,a+stride)}
 const perimeter=[];
 for(let x=0;x<res;x++)perimeter.push([x,0]);
 for(let y=0;y<res;y++)perimeter.push([res,y]);
 for(let x=res;x>0;x--)perimeter.push([x,res]);
 for(let y=res;y>0;y--)perimeter.push([0,y]);
 const skirt=perimeter.map(([x,y])=>add(dir(x,y),Math.max(.00002,n.size*.012)));
 for(let j=0;j<perimeter.length;j++){const k=(j+1)%perimeter.length;const [x,y]=perimeter[j],[X,Y]=perimeter[k];const a=y*stride+x,b=Y*stride+X;indices.push(a,skirt[j],b,b,skirt[j],skirt[k])}
 return {origin,positions:new Float32Array(positions),normals:new Float32Array(normals),colors:new Float32Array(colors),indices:new Uint16Array(indices)};
}
export function safeRadius(d,seed,kind,clearance=.00002){return 1+relief(normalize(d),seed,kind).height+clamp(clearance,.000001,1)}
