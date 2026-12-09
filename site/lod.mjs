// Select a disjoint frontier. A parent and its descendants are never displayed together.
export function priority(node,camera){
 const distance=Math.hypot(...node.center.map((v,i)=>Math.max(0,Math.abs(camera[i]-v)-node.half)));
 return node.half/Math.max(distance,1e-9);
}
export function frontier(root,camera,{maxTiles=64,maxPoints=32768,threshold=.25}={}){
 if(root.count>maxPoints||maxTiles<1)return [];
 const selected=[root];let count=root.count;
 while(true){
  const candidates=selected.filter(n=>n.children.length&&priority(n,camera)>=threshold)
   .sort((a,b)=>priority(b,camera)-priority(a,camera)||a.id.localeCompare(b.id));
  const n=candidates.find(n=>selected.length-1+n.children.length<=maxTiles&&count-n.count+n.children.reduce((s,c)=>s+c.count,0)<=maxPoints);
  if(!n)break;
  count+=n.children.reduce((s,c)=>s+c.count,0)-n.count;
  selected.splice(selected.indexOf(n),1,...n.children);
 }
 return selected.sort((a,b)=>a.id.localeCompare(b.id));
}
export class TileCache{
 constructor(load,limit=96){this.load=load;this.limit=limit;this.items=new Map()}
 async get(key){
  if(this.items.has(key)){const p=this.items.get(key);this.items.delete(key);this.items.set(key,p);return p}
  const p=Promise.resolve().then(()=>this.load(key));this.items.set(key,p);
  while(this.items.size>this.limit)this.items.delete(this.items.keys().next().value);
  try{return await p}catch(e){if(this.items.get(key)===p)this.items.delete(key);throw e}
 }
}
