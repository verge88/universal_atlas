import * as THREE from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {PRESETS,roots,selectTiles,patch,safeRadius,relief} from './terrain.mjs';
import {createEffects} from './planet-effects.js';
const $=id=>document.getElementById(id);
function main(){
 const scene=new THREE.Scene();scene.background=new THREE.Color(0x030610);
 const camera=new THREE.PerspectiveCamera(54,innerWidth/innerHeight,.000005,100);
 const renderer=new THREE.WebGLRenderer({antialias:true,logarithmicDepthBuffer:true});renderer.setSize(innerWidth,innerHeight);renderer.setPixelRatio(Math.min(2,devicePixelRatio));document.body.prepend(renderer.domElement);
 const controls=new OrbitControls(camera,renderer.domElement);controls.enableDamping=true;controls.enablePan=false;controls.minDistance=.9;controls.maxDistance=12;
 scene.add(new THREE.AmbientLight(0xffffff,.25));const sun=new THREE.DirectionalLight(0xfff1de,2.4);sun.position.set(3,2,4);scene.add(sun);
 const effects=createEffects(scene,sun);
 let previous=performance.now();
 const material=new THREE.MeshStandardMaterial({vertexColors:true,roughness:.95,side:THREE.DoubleSide});
 let kind='ocean',seed=42,cache=new Map(),active=[],pending=[],desired='',last=0;
 for(const [id,p] of Object.entries(PRESETS))$('kind').add(new Option(p.label,id));
 function meshFor(n){
  if(cache.has(n.id)){const m=cache.get(n.id);cache.delete(n.id);cache.set(n.id,m);return m}
  const p=patch(n,seed,kind),g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.BufferAttribute(p.positions,3));g.setAttribute('normal',new THREE.BufferAttribute(p.normals,3));g.setAttribute('color',new THREE.BufferAttribute(p.colors,3));g.setIndex(new THREE.BufferAttribute(p.indices,1));
  const m=new THREE.Mesh(g,material);m.position.fromArray(p.origin);cache.set(n.id,m);return m;
 }
 function swap(nodes){for(const id of active)scene.remove(cache.get(id));active=nodes.map(n=>n.id);for(const n of nodes)scene.add(meshFor(n));const keep=new Set(active);for(const [id,m] of cache){if(cache.size<=400)break;if(!keep.has(id)){m.geometry.dispose();cache.delete(id)}}}
 function requestTiles(){const tiles=selectTiles(camera.position.toArray(),{budget:Number($('budget').value),threshold:.33,maxDepth:10});const sig=tiles.map(n=>n.id).join(',');if(sig!==desired){desired=sig;pending=tiles}}
 function buildSome(){if(!pending.length)return;let built=0;for(const n of pending){if(!cache.has(n.id)){meshFor(n);if(++built>=6)return}}swap(pending);pending=[]}
 function collision(){const d=camera.position.length();if(!d){camera.position.set(0,0,2);return}const min=safeRadius(camera.position.toArray(),seed,kind);if(d<min)camera.position.multiplyScalar(min/d)}
 function jump(alt){const d=camera.position.clone().normalize();camera.position.copy(d.multiplyScalar(safeRadius(d.toArray(),seed,kind,alt)));controls.update();collision();requestTiles()}
 function updateEffects(){effects.update({kind,seed,angle:Number($('sun-angle').value),temperature:$('star-color').value,density:Number($('density').value),cloudCoverage:Number($('cloud-cover').value),showAtmosphere:$('atmosphere').checked,showClouds:$('clouds').checked,showRings:$('rings').checked})}
 function generate(){const s=Number($('seed').value);if(!Number.isInteger(s)||s<0||s>2147483647){$('error').textContent='Seed должен быть целым числом 0…2147483647';return}kind=$('kind').value;seed=s;$('error').textContent='';for(const m of cache.values()){scene.remove(m);m.geometry.dispose()}cache.clear();active=[];pending=[];desired='';swap(roots());collision();requestTiles();updateEffects()}
 function status(){const d=camera.position.length(),unit=camera.position.clone().normalize().toArray();const alt=(d-1-relief(unit,seed,kind).height)*PRESETS[kind].radius;$('status').textContent='Высота: '+Math.max(0,alt).toFixed(2)+' км · радиус '+PRESETS[kind].radius+' км · '+active.length+' участков · '+cache.size+' в кеше'+(pending.length?' · уточнение…':'')}
 for(const id of ['sun-angle','star-color','density','cloud-cover','atmosphere','clouds','rings'])$(id).oninput=updateEffects;
 $('generate').onclick=generate;$('kind').onchange=generate;$('budget').onchange=requestTiles;$('wire').onchange=()=>material.wireframe=$('wire').checked;$('orbit').onclick=()=>jump(2);$('near').onclick=()=>jump(.003);
 addEventListener('resize',()=>{camera.aspect=innerWidth/innerHeight;camera.updateProjectionMatrix();renderer.setSize(innerWidth,innerHeight)});
 camera.position.set(2,1.3,2);controls.update();generate();
 renderer.setAnimationLoop(now=>{const dt=Math.max(0,Math.min(.1,(now-previous)/1000));previous=now;if($('cloud-motion').checked)effects.tick(dt);controls.update();collision();if(now-last>250){last=now;requestTiles();status()}buildSome();renderer.render(scene,camera)});
}
try{main()}catch(e){$('error').textContent='Ошибка 3D: '+e.message;console.error(e)}
