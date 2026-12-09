import * as THREE from 'three';
import {ATMOSPHERES,sunVector} from './atmosphere.mjs';
const vertex=`
 varying vec3 vWorld;
 #include <common>
 #include <logdepthbuf_pars_vertex>
 void main(){
  vWorld=(modelMatrix*vec4(position,1.0)).xyz;
  gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);
  #include <logdepthbuf_vertex>
 }
`;
const atmosphereFragment=`
 varying vec3 vWorld;
 uniform vec3 lightDir,betaR,starColor;
 uniform float betaM,outerRadius,density;
 vec2 sphere(vec3 p,vec3 d,float r){
  float b=dot(p,d),c=dot(p,p)-r*r,h=b*b-c;
  if(h<0.0)return vec2(1e6,-1e6);
  h=sqrt(h);return vec2(-b-h,-b+h);
 }
 vec2 localDensity(vec3 p){
  float h=max(0.0,length(p)-1.0);
  return exp(-h/vec2((outerRadius-1.0)*.24,(outerRadius-1.0)*.09));
 }
 void main(){
  vec3 d=normalize(vWorld-cameraPosition);
  vec2 hit=sphere(cameraPosition,d,outerRadius);
  float start=max(0.0,hit.x),end=hit.y;
  vec2 ground=sphere(cameraPosition,d,1.0);
  if(ground.x>0.0)end=min(end,ground.x);
  if(end<=start)discard;
  float stepLen=(end-start)/16.0;
  vec2 depth=vec2(0.0);
  vec3 total=vec3(0.0);
  float mu=dot(d,lightDir);
  float phaseR=3.0*(1.0+mu*mu)/(16.0*3.14159265);
  float g=.76;
  float phaseM=(1.0-g*g)/(4.0*3.14159265*pow(max(.0001,1.0+g*g-2.0*g*mu),1.5));
  vec3 r=betaR*density/(outerRadius-1.0),m=vec3(betaM*density/(outerRadius-1.0));
  for(int i=0;i<16;i++){
   vec3 p=cameraPosition+d*(start+(float(i)+.5)*stepLen);
   vec2 local=localDensity(p)*stepLen;
   depth+=local;
   vec2 shadow=sphere(p,lightDir,1.0);
   if(shadow.x>0.0&&shadow.y>0.0)continue;
   float sunLength=max(0.0,sphere(p,lightDir,outerRadius).y);
   vec2 sunDepth=vec2(0.0);
   for(int j=0;j<6;j++){
    sunDepth+=localDensity(p+lightDir*(float(j)+.5)*sunLength/6.0)*sunLength/6.0;
   }
   vec2 path=depth+sunDepth;
   vec3 trans=exp(-r*path.x-m*path.y);
   total+=trans*(local.x*r*phaseR+local.y*m*phaseM);
  }
  gl_FragColor=vec4(total*starColor*5.0,1.0);
  #include <colorspace_fragment>
 }
`;
const noiseGLSL=`
 float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
 float noise3(vec3 p){
  vec3 i=floor(p),f=fract(p);f=f*f*(3.0-2.0*f);
  return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
  mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
 }
`;
const cloudFragment=`
 varying vec3 vWorld;
 uniform vec3 lightDir,starColor;
 uniform float seed,clock,coverage;
 #include <common>
 #include <logdepthbuf_pars_fragment>
 ${noiseGLSL}
 void main(){
  #include <logdepthbuf_fragment>
  vec3 n=normalize(vWorld),p=n*7.0+vec3(seed,clock,0.0);
  float f=.55*noise3(p)+.28*noise3(p*2.1)+.12*noise3(p*4.3)+.05*noise3(p*8.7);
  float alpha=smoothstep(1.0-coverage,1.15-coverage,f)*.8;
  float light=max(0.0,dot(n,lightDir));
  gl_FragColor=vec4(starColor*(.045+.85*light),alpha);
  #include <colorspace_fragment>
 }
`;
const ringFragment=`
 varying vec3 vWorld;
 uniform vec3 lightDir,starColor;
 uniform float seed;
 #include <common>
 #include <logdepthbuf_pars_fragment>
 void main(){
  #include <logdepthbuf_fragment>
  float r=length(vWorld),u=(r-1.25)/1.0;
  float bands=.48+.22*sin(r*83.0+seed)+.12*sin(r*341.0)+.08*sin(r*701.0);
  float gap=smoothstep(.018,.035,abs(u-.48));
  float edge=smoothstep(0.0,.07,u)*(1.0-smoothstep(.88,1.0,u));
  float b=dot(vWorld,lightDir);
  float shadow=(b<0.0&&dot(vWorld,vWorld)-b*b<1.0)?.035:1.0;
  gl_FragColor=vec4(vec3(.70,.56,.42)*starColor*shadow*(.18+.82*abs(lightDir.y)),bands*gap*edge*.8);
  #include <colorspace_fragment>
 }
`;
export function createEffects(scene,sun){
 const lightDir=new THREE.Vector3(),starColor=new THREE.Color(0xffffff);
 const common={lightDir:{value:lightDir},starColor:{value:starColor}};
 const atmosphere=new THREE.Mesh(new THREE.SphereGeometry(1,80,48),new THREE.ShaderMaterial({
  uniforms:{...common,betaR:{value:new THREE.Vector3()},betaM:{value:0},outerRadius:{value:1.04},density:{value:1}},
  vertexShader:vertex,fragmentShader:atmosphereFragment,side:THREE.BackSide,transparent:true,depthWrite:false,depthTest:false,
  blending:THREE.AdditiveBlending
 }));
 atmosphere.renderOrder=30;scene.add(atmosphere);
 const clouds=new THREE.Mesh(new THREE.SphereGeometry(1.009,80,48),new THREE.ShaderMaterial({
  uniforms:{...common,seed:{value:0},clock:{value:0},coverage:{value:.55}},
  vertexShader:vertex,fragmentShader:cloudFragment,transparent:true,depthWrite:false
 }));
 clouds.renderOrder=20;scene.add(clouds);
 const rings=new THREE.Mesh(new THREE.RingGeometry(1.25,2.25,256,1),new THREE.ShaderMaterial({
  uniforms:{...common,seed:{value:0}},vertexShader:vertex,fragmentShader:ringFragment,side:THREE.DoubleSide,transparent:true,depthWrite:false
 }));
 rings.rotation.x=-Math.PI/2;rings.renderOrder=10;scene.add(rings);
 function update({kind,seed,angle,temperature,density,cloudCoverage,showAtmosphere,showClouds,showRings}){
  const a=ATMOSPHERES[kind],u=atmosphere.material.uniforms;
  lightDir.fromArray(sunVector(angle));sun.position.copy(lightDir).multiplyScalar(5);
  starColor.set(temperature);sun.color.copy(starColor);
  u.betaR.value.fromArray(a.rayleigh);u.betaM.value=a.mie;u.outerRadius.value=1+a.height;u.density.value=density;
  atmosphere.scale.setScalar(1+a.height);atmosphere.visible=showAtmosphere&&density>0&&a.mie+a.rayleigh[0]>0;
  clouds.material.uniforms.seed.value=seed%8192*.031;clouds.material.uniforms.coverage.value=cloudCoverage;
  clouds.visible=showClouds&&a.clouds&&cloudCoverage>0;
  rings.material.uniforms.seed.value=seed%8192*.031;rings.visible=showRings;
 }
 return {update,tick(dt){clouds.material.uniforms.clock.value=(clouds.material.uniforms.clock.value+dt*.045)%4096}};
}
