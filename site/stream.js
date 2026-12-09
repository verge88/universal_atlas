import * as THREE from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {frontier,TileCache} from './lod.mjs';
const $=id=>document.getElementById(id);
async function json(url){const r=await fetch(url);if(!r.ok)throw Error('HTTP '+r.status);return r.json()}
function main(){
 const scene=new THREE.Scene();scene.background=new THREE.Color(0x030711);
 const camera=new THREE.PerspectiveCamera(60,innerWidth/innerHeight,.005,500000);
 const renderer=new THREE.WebGLRenderer({antialias:true});renderer.setSize(innerWidth,innerHeight);renderer.setPixelRatio(Math.min(2,devicePixelRatio));document.body.prepend(renderer.domElement);
 const controls=new OrbitControls(camera,renderer.domElement);controls.enableDamping=true;
 let manifest=null,cache=null,cloud=null,points=[],generation=0,signature='',busy=false,last=0;
 function home(r){controls.target.set(0,0,0);camera.position.set(r,r*.6,r);controls.update();signature=''}
 function render(rows){
  if(cloud){scene.remove(cloud);cloud.geometry.dispose();cloud.material.dispose()}
  points=rows;const xyz=new Float32Array(rows.length*3),rgb=new Float32Array(rows.length*3);
  rows.forEach((p,i)=>{xyz.set(p.slice(0,3),i*3);const color=p[6]==null?new THREE.Color(0xcfdfff):new THREE.Color().setRGB(1,Math.max(.5,Math.min(1,1-p[6]*.1)),Math.max(.35,Math.min(1,1-p[6]*.18)));rgb.set(color.toArray(),i*3)});
  const g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.BufferAttribute(xyz,3));g.setAttribute('color',new THREE.BufferAttribute(rgb,3));cloud=new THREE.Points(g,new THREE.PointsMaterial({size:2.5,sizeAttenuation:false,vertexColors:true}));scene.add(cloud);
 }
 async function refresh(){
  if(!manifest||busy)return;
  const nodes=frontier(manifest.root,camera.position.toArray(),{maxTiles:128,maxPoints:Number($('budget').value)});
  const key=nodes.map(n=>n.id).join(',');if(key===signature)return;
  busy=true;const g=generation,localCache=cache;signature=key;
  try{
   const rows=[];
   for(let i=0;i<nodes.length;i+=6){const batch=await Promise.all(nodes.slice(i,i+6).map(n=>localCache.get(n.file)));if(g!==generation)return;for(const b of batch)rows.push(...b)}
   if(g!==generation)return;render(rows);
   $('status').textContent=manifest.label+' · '+rows.length.toLocaleString('ru-RU')+' / '+manifest.source_count.toLocaleString('ru-RU')+' · '+nodes.length+' блоков';
  }catch(e){if(g===generation){signature='';$('status').textContent='Ошибка загрузки блоков: '+e.message}}
  finally{busy=false}
 }
 async function dataset(){
  const g=++generation,dir=$('dataset').value;manifest=null;signature='';render([]);$('detail').textContent='Выберите звезду на карте.';$('status').textContent='Загрузка индекса…';
  try{const m=await json('./'+dir+'/manifest.json');if(g!==generation)return;manifest=m;cache=new TileCache(file=>json('./'+dir+'/'+file),144);home(Math.min(2000,m.root.half));await refresh()}
  catch(e){if(g===generation)$('status').textContent='Каталог недоступен. Для Gaia нужен артефакт сборки Gaia DR3. '+e.message}
 }
 $('dataset').onchange=dataset;$('near').onclick=()=>home(30);$('far').onclick=()=>home(manifest?Math.min(2000,manifest.root.half):2000);$('budget').onchange=()=>{signature=''};
 const ray=new THREE.Raycaster();let down;
 renderer.domElement.addEventListener('pointerdown',e=>down=[e.clientX,e.clientY]);
 renderer.domElement.addEventListener('pointerup',e=>{if(!cloud||!down||Math.hypot(e.clientX-down[0],e.clientY-down[1])>5)return;ray.setFromCamera(new THREE.Vector2(e.clientX/innerWidth*2-1,1-e.clientY/innerHeight*2),camera);ray.params.Points.threshold=Math.max(.005,camera.position.distanceTo(controls.target)*.002);const hit=ray.intersectObject(cloud)[0];if(hit){const p=points[hit.index];$('detail').textContent=p[3]+' · '+Math.hypot(...p.slice(0,3)).toFixed(2)+' пк · '+p[7]+(p[5]==null?'':' · G='+p[5].toFixed(2))}});
 addEventListener('resize',()=>{camera.aspect=innerWidth/innerHeight;camera.updateProjectionMatrix();renderer.setSize(innerWidth,innerHeight)});
 renderer.setAnimationLoop(now=>{controls.update();renderer.render(scene,camera);if(now-last>350){last=now;refresh()}});
 dataset();
}
try{main()}catch(e){$('status').textContent='Ошибка WebGL: '+e.message}
