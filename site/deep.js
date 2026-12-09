import * as THREE from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {cartesian} from './geometry.mjs';
import {galaxyPoints,mapRecords} from './deep-space.mjs';
const $=id=>document.getElementById(id);
async function json(url){const r=await fetch(url);if(!r.ok)throw Error('HTTP '+r.status);return r.json()}
function main(){
 const scene=new THREE.Scene();scene.background=new THREE.Color(0x030610);
 const camera=new THREE.PerspectiveCamera(55,innerWidth/innerHeight,.001,20000);
 const renderer=new THREE.WebGLRenderer({antialias:true});renderer.setSize(innerWidth,innerHeight);renderer.setPixelRatio(Math.min(2,devicePixelRatio));document.body.prepend(renderer.domElement);
 const controls=new OrbitControls(camera,renderer.domElement);controls.enableDamping=true;
 let records=[],shown=[],label='Загрузка каталога',mesh=null,mode='map';
 const dot=document.createElement('canvas');dot.width=dot.height=32;const c=dot.getContext('2d'),g=c.createRadialGradient(16,16,0,16,16,16);g.addColorStop(0,'white');g.addColorStop(.15,'white');g.addColorStop(1,'rgba(255,255,255,0)');c.fillStyle=g;c.fillRect(0,0,32,32);const tex=new THREE.CanvasTexture(dot);
 function clear(){if(mesh){scene.remove(mesh);mesh.geometry.dispose();mesh.material.dispose();mesh=null}}
 function home(){const r=mode==='map'?Math.max(20,...shown.map(o=>o.distance/1e6))*.85:2.7;controls.target.set(0,0,0);camera.position.set(r*.5,r*.55,r);controls.update()}
 function cloud(rows,colors,size){const geo=new THREE.BufferGeometry();geo.setAttribute('position',new THREE.Float32BufferAttribute(rows.flat(),3));geo.setAttribute('color',new THREE.Float32BufferAttribute(colors.flat(),3));mesh=new THREE.Points(geo,new THREE.PointsMaterial({size,sizeAttenuation:false,vertexColors:true,map:tex,transparent:true,depthWrite:false,blending:THREE.AdditiveBlending}));scene.add(mesh)}
 function nebula(seed){
  const mat=new THREE.ShaderMaterial({side:THREE.BackSide,transparent:true,depthWrite:false,uniforms:{seed:{value:seed%8192*.031}},
  vertexShader:`varying vec3 p;void main(){p=(modelMatrix*vec4(position,1.)).xyz;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
  fragmentShader:`varying vec3 p;uniform float seed;
  float hash(vec3 v){return fract(sin(dot(v,vec3(127.1,311.7,74.7)))*43758.5453);}
  float n(vec3 v){vec3 i=floor(v),f=fract(v);f=f*f*(3.-2.*f);return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);}
  void main(){vec3 o=cameraPosition,d=normalize(p-o);float b=dot(o,d),h=b*b-dot(o,o)+1.;if(h<0.)discard;float a=max(0.,-b-sqrt(h)),e=-b+sqrt(h),stepSize=(e-a)/64.;if(stepSize<=0.)discard;
  vec3 color=vec3(0.);float trans=1.;
  for(int i=0;i<64;i++){vec3 q=o+d*(a+(float(i)+.5)*stepSize);vec3 v=q*4.+vec3(seed);float f=.58*n(v)+.27*n(v*2.1)+.15*n(v*4.3);float density=max(0.,f-.32)*pow(max(0.,1.-length(q)),1.1)*12.;float alpha=1.-exp(-density*stepSize);vec3 tint=mix(vec3(.16,.42,1.),vec3(1.,.19,.39),smoothstep(.2,.8,n(v*.7)));color+=trans*alpha*tint;trans*=1.-alpha;}
  gl_FragColor=vec4(color/max(.0001,1.-trans),1.-trans);
  #include <colorspace_fragment>
  }`});
  mesh=new THREE.Mesh(new THREE.SphereGeometry(1,64,40),mat);scene.add(mesh);
 }
 function draw(reset=true){
  clear();mode=$('mode').value;$('map-controls').hidden=mode!=='map';$('model-controls').hidden=mode==='map';$('detail').textContent='';
  if(mode==='map'){shown=mapRecords(records,Number($('redshift').value));cloud(shown.map(o=>cartesian(o.ra,o.dec,o.distance/1e6)),shown.map(o=>new THREE.Color(o.z==null?0xffbe83:0x84b9ff).toArray()),4);$('status').textContent=label+' · '+shown.length.toLocaleString('ru-RU')+' объектов';}
  else{shown=[];const raw=Number($('seed').value),seed=Number.isInteger(raw)&&raw>=0&&raw<=2147483647?raw:42;$('seed').value=seed;
   if(mode==='nebula'){nebula(seed);$('status').textContent='Синтетическая объёмная туманность · 64 шага интегрирования';}
   else{const points=galaxyPoints(seed,Number($('count').value),mode);cloud(points.map(p=>p.slice(0,3)),points.map(p=>new THREE.Color(p[3]?0xffd1a0:0x9abaff).toArray()),2.8);$('status').textContent='Синтетическая модель · '+points.length.toLocaleString('ru-RU')+' частиц';}}
  if(reset)home();
 }
 function describe(o){$('detail').textContent=o.name+' · '+(o.distance/1e6).toFixed(3)+' Мпк · '+(o.z==null?'Приближённое расстояние':'z='+o.z.toFixed(5)+' · сопутствующее расстояние')+' · '+o.source}
 $('mode').onchange=()=>draw();$('redshift').onchange=()=>draw();$('generate').onclick=()=>draw(false);$('count').onchange=()=>draw(false);$('home').onclick=home;
 $('find').onclick=()=>{const q=$('search').value.trim().toLowerCase();if(!q)return;const o=shown.find(o=>(o.name+' '+o.id).toLowerCase().includes(q));if(!o){$('detail').textContent='Нет совпадения в текущей выборке';return}const p=new THREE.Vector3(...cartesian(o.ra,o.dec,o.distance/1e6));controls.target.copy(p);camera.position.copy(p).add(new THREE.Vector3(10,10,20));controls.update();describe(o)};
 const ray=new THREE.Raycaster();let down;
 renderer.domElement.addEventListener('pointerdown',e=>down=[e.clientX,e.clientY]);renderer.domElement.addEventListener('pointerup',e=>{if(mode!=='map'||!mesh||!down||Math.hypot(e.clientX-down[0],e.clientY-down[1])>5)return;ray.setFromCamera(new THREE.Vector2(e.clientX/innerWidth*2-1,1-e.clientY/innerHeight*2),camera);ray.params.Points.threshold=Math.max(.02,camera.position.distanceTo(controls.target)*.003);const hit=ray.intersectObject(mesh)[0];if(hit&&shown[hit.index])describe(shown[hit.index])});
 addEventListener('resize',()=>{camera.aspect=innerWidth/innerHeight;camera.updateProjectionMatrix();renderer.setSize(innerWidth,innerHeight)});
 camera.position.set(1,1,3);controls.update();renderer.setAnimationLoop(()=>{controls.update();renderer.render(scene,camera)});
 (async()=>{try{const seed=await json('./seed.json');records=seed.objects.filter(o=>o.kind==='galaxy');label='Стартовый каталог (SDSS недоступен)';try{const data=await json('./galaxies.json');records.push(...data.objects);label=data.label+' + ближайшие галактики'}catch{}if(mode==='map')draw()}catch(e){$('status').textContent='Ошибка каталога: '+e.message}})();
}
try{main()}catch(e){$('status').textContent='Ошибка 3D: '+e.message;console.error(e)}
