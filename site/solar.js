import * as THREE from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {PLANETS,AU_KM,MIN_TIME,MAX_TIME,position,orbit,advanceTime,elements} from './ephemeris.mjs';
const $=id=>document.getElementById(id);
function main(){
const scene=new THREE.Scene();scene.background=new THREE.Color(0x03060f);
const camera=new THREE.PerspectiveCamera(55,innerWidth/innerHeight,.000001,300);
const renderer=new THREE.WebGLRenderer({antialias:true});renderer.setSize(innerWidth,innerHeight);renderer.setPixelRatio(Math.min(2,devicePixelRatio));document.body.prepend(renderer.domElement);
const controls=new OrbitControls(camera,renderer.domElement);controls.enableDamping=true;controls.minDistance=.00002;controls.maxDistance=150;
scene.add(new THREE.AmbientLight(0xffffff,.25));scene.add(new THREE.PointLight(0xffffff,3,0,0));
const geometry=new THREE.SphereGeometry(1,32,24);
const sun=new THREE.Mesh(geometry,new THREE.MeshBasicMaterial({color:0xffdb79}));scene.add(sun);
const meshes=new Map(),lines=new Map();
const toScene=([x,y,z])=>new THREE.Vector3(x,z,-y);
for(const p of PLANETS){
 const mesh=new THREE.Mesh(geometry,new THREE.MeshStandardMaterial({color:p.color,roughness:.95}));meshes.set(p.id,mesh);scene.add(mesh);
 const line=new THREE.Line(new THREE.BufferGeometry(),new THREE.LineBasicMaterial({color:p.color,transparent:true,opacity:.35}));lines.set(p.id,line);scene.add(line);
}
for(const [id,name] of [['Sun','Солнце'],...PLANETS.map(p=>[p.id,p.name])]){$('target').add(new Option(name,id))}
let time=Math.max(MIN_TIME,Math.min(MAX_TIME,Date.now())),playing=false,last=performance.now(),lastOrbit=NaN,lastUI=0,follow='Sun';
function size(){const real=$('sizes').value==='real';sun.scale.setScalar(real?695700/AU_KM:.16);for(const p of PLANETS)meshes.get(p.id).scale.setScalar(real?p.radiusKm/AU_KM:Math.max(.035,Math.min(.22,p.radiusKm/350000)))}
function targetPosition(){return follow==='Sun'?sun.position:meshes.get(follow).position}
function focus(id,range){follow=id;$('target').value=id;const center=targetPosition();controls.target.copy(center);camera.position.copy(center).add(new THREE.Vector3(range*.35,range*.8,range));controls.update()}
function update(force=false){
 const old=targetPosition().clone();
 for(const p of PLANETS)meshes.get(p.id).position.copy(toScene(position(p,time)));
 const center=targetPosition(),delta=center.clone().sub(old);camera.position.add(delta);controls.target.add(delta);
 if(force||!Number.isFinite(lastOrbit)||Math.abs(time-lastOrbit)>30*86400000){for(const p of PLANETS){const line=lines.get(p.id);line.geometry.dispose();line.geometry=new THREE.BufferGeometry().setFromPoints(orbit(p,time).map(toScene))}lastOrbit=time}
}
function ui(){const d=new Date(time).toISOString();$('clock').textContent=d.slice(0,19).replace('T',' ')+' UTC';$('date').value=d.slice(0,10);$('play').textContent=playing?'Пауза':'Пуск';const p=PLANETS.find(p=>p.id===follow);$('detail').textContent=p?p.name+' · '+Math.hypot(...position(p,time)).toFixed(5)+' а.е. от Солнца · радиус '+p.radiusKm.toLocaleString('ru-RU')+' км · e = '+elements(p,time).e.toFixed(5):'Солнце · средний радиус около 695 700 км'}
$('play').onclick=()=>{playing=!playing;last=performance.now();ui()};
$('now').onclick=()=>{time=Math.max(MIN_TIME,Math.min(MAX_TIME,Date.now()));update(true);ui()};
$('date').onchange=()=>{const t=Date.parse($('date').value+'T12:00:00Z');if(Number.isFinite(t)&&t>=MIN_TIME&&t<=MAX_TIME){time=t;update(true)}ui()};
$('target').onchange=()=>{const id=$('target').value;focus(id,id==='Sun'?12:.8);ui()};
$('inner').onclick=()=>{focus('Sun',3.3);ui()};$('all').onclick=()=>{focus('Sun',42);ui()};$('sizes').onchange=size;
const ray=new THREE.Raycaster();let down;
renderer.domElement.addEventListener('pointerdown',e=>down=[e.clientX,e.clientY]);
renderer.domElement.addEventListener('pointerup',e=>{if(!down||Math.hypot(e.clientX-down[0],e.clientY-down[1])>5)return;ray.setFromCamera(new THREE.Vector2(e.clientX/innerWidth*2-1,1-e.clientY/innerHeight*2),camera);const hit=ray.intersectObjects([sun,...meshes.values()])[0];if(hit){const id=hit.object===sun?'Sun':[...meshes].find(([,m])=>m===hit.object)[0];focus(id,id==='Sun'?12:.8);ui()}});
addEventListener('resize',()=>{camera.aspect=innerWidth/innerHeight;camera.updateProjectionMatrix();renderer.setSize(innerWidth,innerHeight)});
size();update(true);focus('Sun',42);ui();
renderer.setAnimationLoop(now=>{const dt=Math.min(.1,(now-last)/1000);last=now;if(playing){time=advanceTime(time,dt,Number($('speed').value));if(time===MIN_TIME||time===MAX_TIME)playing=false;update();if(now-lastUI>150||!playing){ui();lastUI=now}}controls.update();renderer.render(scene,camera)});
}
try{main()}catch(e){$('error').textContent='Ошибка 3D: '+e.message;console.error(e)}
