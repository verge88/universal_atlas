import * as THREE from 'three';
import {scales,shadowAngle} from './relativity.mjs';
const $=id=>document.getElementById(id);
const fragment=`
uniform vec2 resolution;
uniform float observer,inclination,brightness,time;
uniform bool lensing,showDisk;
const float PI=3.14159265359;
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
vec3 sky(vec3 d){
 vec3 p=d*220.;vec3 f=fract(p)-.5;float h=hash(floor(p));
 float star=exp(-dot(f,f)*100.)*step(.987,h);
 return vec3(.002,.003,.008)+star*vec3(.8,.87,1.)*1.6;
}
float acceleration(float u){return 3.*u*u-u;}
vec2 rk(vec2 q,float h){
 vec2 a=vec2(q.y,acceleration(q.x));
 vec2 p=q+a*h*.5;vec2 b=vec2(p.y,acceleration(p.x));
 p=q+b*h*.5;vec2 c=vec2(p.y,acceleration(p.x));
 p=q+c*h;vec2 d=vec2(p.y,acceleration(p.x));
 return q+h*(a+2.*b+2.*c+d)/6.;
}
vec3 diskColor(vec3 p,vec3 dir){
 float r=length(p),a=atan(p.z,p.x);
 float edge=smoothstep(6.,6.6,r)*(1.-smoothstep(17.,20.,r));
 float waves=.65+.23*sin(a*7.+r*2.7-time)+.12*sin(a*17.-r*5.+time*.8);
 float temp=pow(6./r,.75);
 vec3 col=mix(vec3(1.,.11,.018),vec3(1.,.91,.63),temp);
 vec3 velocity=normalize(vec3(-p.z,0.,p.x));
 float shift=sqrt(max(.01,1.-3./r))/max(.3,1.+dot(velocity,dir)/sqrt(r-2.));
 return col*edge*waves*pow(6./r,2.)*pow(shift,3.)*brightness*5.;
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*resolution)/resolution.y;
 vec3 er=vec3(0.,cos(inclination),sin(inclination));
 vec3 right=vec3(1.,0.,0.),up=normalize(cross(er,right));
 vec3 direction=normalize(-er+uv.x*right*1.1+uv.y*up*1.1);
 float radial=-dot(er,direction);
 vec3 lateral=direction+er*radial;float sine=length(lateral);
 vec3 tangent=sine>1e-6?lateral/sine:right;
 vec3 color=vec3(0.);
 if(!lensing){
  vec3 o=er*observer;float b=dot(o,direction),d=b*b-dot(o,o)+4.;
  float hit=d>=0.?-b-sqrt(d):1e8;
  color=hit>0.&&hit<1e7?vec3(0.):sky(direction);
  if(showDisk&&abs(direction.y)>1e-6){float t=-o.y/direction.y;vec3 p=o+t*direction;float r=length(p);if(t>0.&&t<hit&&r>=6.&&r<=20.)color=diskColor(p,direction);}
 }else if(sine>1e-5){
  float impact=observer*sine/sqrt(1.-2./observer);
  vec2 q=vec2(1./observer,radial/impact);
  float phi=0.;vec3 prev=er*observer;
  for(int i=0;i<440;i++){
   float h=.025;vec2 next=rk(q,h);float angle=phi+h;
   if(next.x>=.5)break;
   if(next.x<=0.|| (next.x<=1./observer&&next.y<0.)){
    vec3 outRad=er*cos(angle)+tangent*sin(angle);
    vec3 outTan=-er*sin(angle)+tangent*cos(angle);
    float s=clamp(impact*next.x*sqrt(max(0.,1.-2.*next.x)),0.,1.);
    color=sky(normalize(outRad*sqrt(max(0.,1.-s*s))+outTan*s));break;
   }
   vec3 p=(er*cos(angle)+tangent*sin(angle))/next.x;
   if(showDisk&&prev.y*p.y<0.){
    vec3 crossP=mix(prev,p,prev.y/(prev.y-p.y));float r=length(crossP);
    if(r>=6.&&r<=20.){color=diskColor(crossP,normalize(p-prev));break;}
   }
   prev=p;phi=angle;q=next;
  }
 }
 gl_FragColor=vec4(1.-exp(-color),1.);
 #include <colorspace_fragment>
}
`;
function main(){
 const scene=new THREE.Scene(),camera=new THREE.Camera();
 const renderer=new THREE.WebGLRenderer({antialias:false});renderer.setPixelRatio(1);document.body.prepend(renderer.domElement);
 const uniforms={resolution:{value:new THREE.Vector2()},observer:{value:28},inclination:{value:72*Math.PI/180},brightness:{value:1.2},time:{value:0},lensing:{value:true},showDisk:{value:true}};
 const material=new THREE.ShaderMaterial({uniforms,vertexShader:'void main(){gl_Position=vec4(position.xy,0.,1.);}',fragmentShader:fragment});
 const mesh=new THREE.Mesh(new THREE.PlaneGeometry(2,2),material);mesh.frustumCulled=false;scene.add(mesh);
 function resize(){const s=Number($('quality').value);renderer.setSize(Math.max(1,Math.floor(innerWidth*s)),Math.max(1,Math.floor(innerHeight*s)),false);renderer.getDrawingBufferSize(uniforms.resolution.value)}
 function update(){
  const m=Number($('mass').value),r=Number($('distance').value),s=scales(m);
  uniforms.observer.value=r;uniforms.inclination.value=Number($('inclination').value)*Math.PI/180;uniforms.brightness.value=Number($('brightness').value);uniforms.showDisk.value=$('disk').checked;uniforms.lensing.value=$('lensing').checked;
  $('status').textContent='Горизонт: '+s.horizonKm.toLocaleString('ru-RU',{maximumFractionDigits:0})+' км\nФотонная сфера: '+s.photonKm.toLocaleString('ru-RU',{maximumFractionDigits:0})+' км\nВнутренняя стабильная орбита: '+s.iscoKm.toLocaleString('ru-RU',{maximumFractionDigits:0})+' км\nУгловой радиус тени: '+(shadowAngle(r)*180/Math.PI).toFixed(2)+'°';
 }
 for(const id of ['mass','distance','inclination','brightness','disk','lensing'])$(id).oninput=update;
 $('quality').onchange=resize;addEventListener('resize',resize);
 renderer.debug.onShaderError=(gl,program,vs,fs)=>{$('error').textContent='Ошибка компиляции GLSL: '+gl.getShaderInfoLog(fs);console.error(gl.getProgramInfoLog(program),gl.getShaderInfoLog(vs),gl.getShaderInfoLog(fs))};
 resize();update();let last=performance.now();renderer.setAnimationLoop(now=>{const dt=Math.max(0,Math.min(.1,(now-last)/1000));last=now;if($('motion').checked)uniforms.time.value+=dt;renderer.render(scene,camera)});
}
try{main()}catch(e){$('error').textContent='Ошибка WebGL: '+e.message;console.error(e)}
