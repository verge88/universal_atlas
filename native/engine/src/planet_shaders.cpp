#include "atlas/planet_shaders.hpp"
#include "atlas/light_uniforms.hpp"
#include "atlas/materials.hpp"
#include "atlas/scientific_maps.hpp"
#include "atlas/body_visual.hpp"
#include "rlgl.h"
#include <string>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* common=R"GLSL(
uniform vec3 observer,sun,betaR;
uniform float solarFlux,lightGain;
uniform vec3 extraDir[4],extraRgb[4];
uniform float betaM,scaleR,scaleM,outerRadius,cloudOn,cloudClock,exposure,linearOutput,materialDetail,planetProfile;
uniform vec3 cloudParams;
uniform float cloudSeed,waveTime;
uniform int cloudSamples;
uniform sampler2D texture0;
uniform float mapOn,inspectionFill;
uniform vec3 magneticAxis;
uniform float auroraActivity,auroraTime;
uniform int auroraSamples;
vec3 surfaceAurora(vec3 observerPos,vec3 ray,vec3 lightDir,float limit){
 if(auroraActivity<=0.)return vec3(0.);
 // Earth: roughly 100–300 km, expressed in planetary radii.
 float b=dot(observerPos,ray),p2=dot(observerPos-ray*b,observerPos-ray*b);
 float h=1.048*1.048-p2;
 if(h<=0.)return vec3(0.);
 float lo=max(0.,-b-sqrt(h)),hi=min(limit,-b+sqrt(h));
 float floorH=1.015*1.015-p2;
 if(floorH>0.){
  float innerLo=-b-sqrt(floorH),innerHi=-b+sqrt(floorH);
  if(innerLo>lo)hi=min(hi,innerLo);else if(innerHi>lo)lo=max(lo,innerHi);
 }
 if(hi<=lo)return vec3(0.);
 float ds=(hi-lo)/float(max(auroraSamples,1));
 vec3 bx=normalize(cross(magneticAxis,vec3(0,0,1))),by=cross(magneticAxis,bx),result=vec3(0.);
 for(int i=0;i<16;i++){
  if(i>=auroraSamples)break;
  vec3 p=observerPos+ray*(lo+(float(i)+.5)*ds);
  float r=length(p);vec3 n=p/r;
  float az=atan(dot(n,by),dot(n,bx));
  float oval=acos(clamp(abs(dot(n,magneticAxis)),0.,1.))-.28;
  oval+=.025*sin(az*8.+auroraTime*.35);
  float curtain=.55+.25*sin(az*31.+auroraTime*.7)+.20*sin(az*71.-auroraTime*.4);
  float band=exp(-oval*oval/.002);
  float altitude=clamp((r-1.015)/.033,0.,1.);
  float vertical=smoothstep(0.,.20,altitude)*(1.-smoothstep(.45,1.,altitude));
  float night=1.-smoothstep(-.28,.05,dot(n,lightDir));
  // Field-aligned curtains with fine travelling modulation.
  float particle=.7+.3*sin(az*43.+altitude*18.-auroraTime*1.8);
  vec3 tint=mix(vec3(.045,1.,.23),vec3(.75,.13,.42),altitude);
  result+=tint*band*curtain*vertical*night*particle*ds/.033;
 }
 return result*auroraActivity*.35;
}
vec2 mapUV(vec3 p){p=normalize(p);return vec2(fract(.5-atan(p.z,p.x)/6.283185307),.5-asin(clamp(p.y,-1.,1.))/3.141592654);}

const float PI=3.14159265359;
vec2 hit(vec3 o,vec3 d,float r){
 float b=dot(o,d),h=b*b-dot(o,o)+r*r;
 if(h<0.)return vec2(1e8,-1e8);
 float q=sqrt(max(0.,h));return vec2(-b-q,-b+q);
}
vec2 densityAt(vec3 p){
 float h=max(0.,length(p)-1.);
 return exp(-h/vec2(scaleR,scaleM));
}
float cloudSunTrans(vec3 p,int samples);
vec3 scatter(vec3 d,float limit,out vec3 trans){
 trans=vec3(1.);
 if(max(max(betaR.r,betaR.g),betaR.b)+betaM<=0.)return vec3(0.);
 vec2 h=hit(observer,d,outerRadius);
 float a=max(0.,h.x),b=min(limit,h.y);
 if(b<=a)return vec3(0.);
 float stepSize=(b-a)/10.;
 vec2 optical=vec2(0.);
 vec3 result=vec3(0.);
 float mu=clamp(dot(d,sun),-1.,1.),g=.76;
 float phaseR=3.*(1.+mu*mu)/(16.*PI);
 float phaseM=(1.-g*g)/(4.*PI*pow(max(.0001,1.+g*g-2.*g*mu),1.5));
 for(int i=0;i<10;i++){
  vec3 p=observer+d*(a+(float(i)+.5)*stepSize);
  vec2 local=densityAt(p)*stepSize;
  vec2 viewDepth=optical+local*.5;optical+=local;
  if(hit(p,sun,.994).x>0. && hit(p,sun,.994).y>0.)continue;
  float l=max(0.,hit(p,sun,outerRadius).y);
  vec2 lightDepth=vec2(0.);
  for(int j=0;j<4;j++)lightDepth+=densityAt(p+sun*l*(float(j)+.5)/4.)*l/4.;
  vec2 allDepth=viewDepth+lightDepth;
  vec3 attenuation=exp(-betaR*allDepth.x-vec3(betaM*allDepth.y));
  float shadow=cloudSamples>=32?cloudSunTrans(p,3):1.;
  result+=attenuation*shadow*(betaR*local.x*phaseR+vec3(betaM*local.y*phaseM));
 }
 trans=exp(-betaR*optical.x-vec3(betaM*optical.y));
 return result*7.;
}
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float uaPlanetNoise(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
}

uniform vec4 climateParams,climateStorm0,climateStorm1,climateStorm2;
uniform vec3 climateFront;
uniform float climateRadius,climateFog;
vec3 climateField(vec3 p,float h){
 vec3 d=normalize(p);float lat=d.y-climateParams.z;
 float front=1.-smoothstep(.035,.22,abs(dot(d,climateFront)-.16*sin(d.y*11.)));
 float storm=max(smoothstep(.79,.995,dot(d,climateStorm0.xyz))*climateStorm0.w,max(smoothstep(.79,.995,dot(d,climateStorm1.xyz))*climateStorm1.w,smoothstep(.79,.995,dot(d,climateStorm2.xyz))*climateStorm2.w));
 float humidity=clamp(climateParams.w-.19*abs(lat)+.24*front+.40*storm,0.,1.);
 float cloud=clamp(.65*front+.95*storm+.35*humidity,0.,1.);
 float temp=climateParams.y+18.-58.*lat*lat-.0045*max(0.,h);
 float snow=1.-smoothstep(268.,276.,temp);
 float cover=climateParams.x>1.5||climateParams.y<240.?snow*(.22+.78*humidity):0.;
 float rain=smoothstep(.54,.91,humidity+.28*storm+.12*front)*(1.-snow);
 float wet=climateParams.x>1.5?clamp(.55*rain+.35*humidity,0.,1.):0.;
 return vec3(cloud,wet,cover)*step(.5,climateParams.x);
}

float weatherField(vec3 p,float seed,float clock){
 vec3 q=normalize(p)*8.+vec3(clock+seed,seed*.37,seed*.73);
 q+=.9*vec3(uaPlanetNoise(q*.47+vec3(3,0,0)),uaPlanetNoise(q*.47+vec3(0,7,0)),uaPlanetNoise(q*.47+vec3(0,0,13)));
 return clamp(.6*uaPlanetNoise(q)+.3*uaPlanetNoise(q*2.1)+.1*uaPlanetNoise(q*4.3)+.36*(climateField(p,0.).x-.45)*step(.5,climateParams.x),0.,1.);
}
float cloudField(vec3 p){return weatherField(p,cloudSeed,cloudClock);}
float cloudDensity(vec3 p,vec3 params,float seed,float clock,int quality){
 float thickness=params.y-params.x;if(thickness<=0.)return 0.;
 float h=(length(p)-1.-params.x)/thickness;if(h<=0.||h>=1.)return 0.;
 float coverage=weatherField(p,seed,clock);
 float profile=smoothstep(0.,.16,h)*(1.-smoothstep(.66,1.,h));
 if(quality<16)return smoothstep(params.z,min(.99,params.z+.24),coverage)*profile;
 vec3 q=p*(1./max(.00025,thickness))+vec3(seed*.73,seed*.39,clock*.4);
 // Low-frequency column structure plus true 3D erosion at cloud edges.
 float billow=uaPlanetNoise(q*.65),detail=.65*uaPlanetNoise(q*2.7)+.35*uaPlanetNoise(q*6.1);
 float body=coverage+.19*(billow-.5)-.12*(detail-.35);
 float top=mix(.63,1.05,billow);
 profile=smoothstep(0.,.13,h)*(1.-smoothstep(top-.25,top,h));
 return smoothstep(params.z,min(1.05,params.z+.20),body)*profile;
}
float cloudPhase(float mu){
 float g=.72;float hg=(1.-g*g)/pow(max(.04,1.+g*g-2.*g*mu),1.5);
 return clamp(.55+.35*hg,.5,3.8);
}

float cloudSunTrans(vec3 p,int samples){
 if(cloudOn<.5||cloudParams.y<=cloudParams.x)return 1.;
 vec2 outer=hit(p,sun,1.+cloudParams.y),inner=hit(p,sun,1.+cloudParams.x);
 float lo=max(0.,outer.x),hi=outer.y;if(inner.x>lo)hi=min(hi,inner.x);else if(inner.y>lo)lo=max(lo,inner.y);
 if(hi<=lo)return 1.;
 float ds=(hi-lo)/float(max(1,samples)),tau=0.;
 for(int i=0;i<5;i++){if(i>=samples)break;tau+=cloudDensity(p+sun*(lo+(float(i)+.5)*ds),cloudParams,cloudSeed,cloudClock,cloudSamples)*ds*1200.;}
 return exp(-tau);
}
vec4 clouds(vec3 d,float limit){
 if(cloudOn<.5||cloudParams.y<=cloudParams.x)return vec4(0.);
 vec2 outer=hit(observer,d,1.+cloudParams.y),inner=hit(observer,d,1.+cloudParams.x);
 float a=max(0.,outer.x),b=min(limit,outer.y);
 // Integrate near and far shell sections separately rather than sampling empty interior.
 if(b<=a)return vec4(0.);
 float trans=1.;vec3 result=vec3(0.);
 for(int section=0;section<2;section++){
  float lo=section==0?a:max(a,inner.y),hi=section==0?min(b,inner.x):b;
  if(inner.y<inner.x){if(section==1)break;lo=a;hi=b;}
  if(hi<=lo)continue;
  float stepSize=(hi-lo)/float(max(1,cloudSamples));
  for(int i=0;i<48;i++){
   if(i>=cloudSamples||trans<.008)break;
   vec3 p=observer+d*(lo+(float(i)+.5)*stepSize);
   float den=cloudDensity(p,cloudParams,cloudSeed,cloudClock,cloudSamples);
   if(den<.0005)continue;
   float alpha=1.-exp(-den*stepSize*1200.);
   float daylight=smoothstep(-.09,.12,dot(normalize(p),sun));
   float lit=daylight*(cloudSamples>=32?cloudSunTrans(p,4):exp(-1.1*smoothstep(cloudParams.z,cloudParams.z+.24,cloudField(p+sun*.005))));
   float phase=cloudPhase(dot(d,sun));
   // Bounded multiple-scattering approximation softens deeply shadowed cores.
   vec3 col=vec3(.055,.075,.12)+daylight*vec3(.16,.18,.21)*(1.-lit)+vec3(.98,.94,.88)*lit*phase;
   result+=trans*alpha*col;trans*=1.-alpha;
  }
 }
 return vec4(result,1.-trans);
}
vec3 finishColor(vec3 c){
 c=max(c,vec3(0.));if(linearOutput>.5)return c;
 c*=exp2(exposure);
 // Match the hue-preserving orbital display curve on mapped Solar System
 // terrain, including its brighter toe for faint night-side observations.
 if(mapOn>.5&&planetProfile>0.&&planetProfile<15.){
  float y=dot(c,vec3(.2126,.7152,.0722));
  float mapped=1.-exp(-min(y,80.)*1.6);
  vec3 rgb=c*(y>1e-5?mapped/y:1.6);
  float peak=max(rgb.r,max(rgb.g,rgb.b));
  if(peak>1.)rgb=mix(vec3(mapped),rgb,clamp((1.-mapped)/max(1e-6,peak-mapped),0.,1.));
  c=clamp(rgb,0.,1.);
 }else c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
 return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
}
float cloudShadow(vec3 p){
 if(cloudOn<.5)return 1.;
 if(cloudSamples>=16)return mix(.12,1.,cloudSunTrans(p,cloudSamples>=32?5:3));
 float t=hit(p,sun,1.+.5*(cloudParams.x+cloudParams.y)).y;
 if(t<=0.)return 1.;
 float optical=smoothstep(cloudParams.z,min(.99,cloudParams.z+.24),cloudField(p+sun*t));
 return exp(-optical*1.7/max(.18,dot(normalize(p),sun)));
}
float distributionGGX(float nh,float rough){
 float a=rough*rough,a2=a*a,d=nh*nh*(a2-1.)+1.;
 return a2/max(1e-9,PI*d*d);
}
float smithG1(float nv,float rough){
 float a=rough*rough;return 2.*nv/max(1e-5,nv+sqrt(a*a+(1.-a*a)*nv*nv));
}
vec3 fresnelSchlick(float vh,vec3 f0){return f0+(1.-f0)*pow(1.-vh,5.);}
vec3 brdf(vec3 n,vec3 v,vec3 l,vec3 base,float rough,vec3 f0){
 float nl=max(0.,dot(n,l)),nv=max(.0001,dot(n,v));if(nl<=0.)return vec3(0.);
 vec3 h=normalize(v+l);float nh=max(0.,dot(n,h)),vh=max(0.,dot(v,h));
 vec3 F=fresnelSchlick(vh,f0);
 vec3 spec=distributionGGX(nh,rough)*smithG1(nv,rough)*smithG1(nl,rough)*F/max(.0001,4.*nv*nl);
 return ((1.-F)*base/PI+spec)*nl;
}

)GLSL";
constexpr const char* skyBody=R"GLSL(
uniform vec3 viewForward,viewRight,viewUp;
uniform float compositeSky;
uniform vec2 viewport,subpixelJitter;
out vec4 finalColor;
void main(){
 vec2 uv=(gl_FragCoord.xy+subpixelJitter-.5*viewport)/viewport.y;
 vec3 d=normalize(viewForward+1.1547005*(viewRight*uv.x+viewUp*uv.y));
 vec2 ground=hit(observer,d,.994);
 float limit=ground.x>0.?ground.x:1e6;
 vec3 tr;vec3 air=scatter(d,limit,tr);
 float disc=smoothstep(.99994,.99998,dot(d,sun));
 vec3 base=limit<1e5||compositeSky>.5?vec3(0.):vec3(.001,.002,.006)+vec3(6.,5.2,3.8)*disc;
 vec4 cl=clouds(d,limit);
 vec3 aurora=surfaceAurora(observer,d,sun,limit)*tr*(1.-cl.a);
 vec3 result=(base*tr*(1.-cl.a)+cl.rgb*tr+air)*solarFlux*lightGain+aurora;
 result=mix(result,vec3(.33,.39,.45)*solarFlux*lightGain*(.12+.88*max(0.,dot(normalize(observer),sun))),clamp(climateFog*.65,0.,1.));
 vec3 display=finishColor(result);
 if(compositeSky>.5){float opacity=clamp(max(1.-dot(tr,vec3(.2126,.7152,.0722))*(1.-cl.a)*(1.-clamp(climateFog*.65,0.,1.)),max(display.r,max(display.g,display.b))),0.,1.);if(opacity<.0001)discard;finalColor=vec4(clamp(display/opacity,0.,1.),opacity);}
 else finalColor=vec4(display,1.);
}
)GLSL";
constexpr const char* groundVS=R"GLSL(#version 330 core
in vec3 vertexPosition,vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 patchOrigin,patchRelative,detailOrigin;
uniform float invRadius,waveTime,waveOn,waveGrid;
uniform vec3 waveWind;
out vec3 worldPos,normal,relativePos,detailPos;
out vec4 albedo;
in vec2 vertexTexCoord;
out vec2 pageUV;
float waveHeight(vec3 p,float time,float spacing){
 // Integer harmonics preserve the existing 64 metre floating-origin phase.
 // Total displacement stays below .64 m, inside existing BVH padding.
 vec3 k[6]=vec3[6](vec3(1,0,1),vec3(2,0,1),vec3(-1,1,3),vec3(5,2,-3),vec3(8,-3,5),vec3(-11,7,9));
 float amp[6]=float[6](.21,.17,.12,.075,.042,.023);
 float hz[6]=float[6](.8,1.2,1.6,2.,2.8,3.8);
 float result=0.;
 for(int j=0;j<6;j++){
  float wavelength=64./length(k[j]);float keep=1.-smoothstep(wavelength*.18,wavelength*.43,spacing);
  float wind=length(waveWind),alignment=wind>.001?abs(dot(normalize(k[j]),waveWind/max(wind,.001))):.5;
  float weight=mix(.72,1.,clamp(wind/14.,0.,1.))*mix(.65,1.,alignment);
  result+=amp[j]*weight*sin(dot(p,k[j])*.098174770424681-time*hz[j])*keep;
 }return result;
}
void main(){
 vec3 v=vertexPosition;
 if(vertexColor.a<.5&&waveOn>.5){
  vec3 radial=normalize(patchOrigin+v*invRadius);
  v+=radial*waveHeight(detailOrigin+v,waveTime,waveGrid);
 }
 worldPos=patchOrigin+v*invRadius;
 relativePos=patchRelative+v*invRadius;
 detailPos=detailOrigin+v;
 normal=vertexNormal;albedo=vertexColor;pageUV=vertexTexCoord;
 gl_Position=mvp*vec4(v,1.);
}
)GLSL";
// Shared grid vertex shader: reconstruct a local offset without subtracting
// two planet-scale floats. A one-sample border supplies finite-difference normals.
constexpr const char* heightVS=R"GLSL(#version 330 core
in vec3 vertexPosition;
uniform mat4 mvp;
uniform vec3 patchOrigin,patchRelative,detailOrigin,cubeCenter,cubeU,cubeV;
uniform vec2 atlasOffset;
uniform float invRadius,centerRadius,centerHeight,centerWater,tileSize,oceanOn,waveTime,waveOn;
uniform vec3 waveWind;
uniform sampler2D terrainData;
out vec3 worldPos,normal,relativePos,detailPos;
out vec4 albedo;
out vec2 pageUV;
const float RES=32.;
vec2 sampleHeight(ivec2 p){return texelFetch(terrainData,ivec2(atlasOffset)+p+ivec2(1),0).rg;}
float waveHeight(vec3 p,float time,float spacing){
 // Integer harmonics preserve the existing 64 metre floating-origin phase.
 // Total displacement stays below .64 m, inside existing BVH padding.
 vec3 k[6]=vec3[6](vec3(1,0,1),vec3(2,0,1),vec3(-1,1,3),vec3(5,2,-3),vec3(8,-3,5),vec3(-11,7,9));
 float amp[6]=float[6](.21,.17,.12,.075,.042,.023);
 float hz[6]=float[6](.8,1.2,1.6,2.,2.8,3.8);
 float result=0.;
 for(int j=0;j<6;j++){
  float wavelength=64./length(k[j]);float keep=1.-smoothstep(wavelength*.18,wavelength*.43,spacing);
  float wind=length(waveWind),alignment=wind>.001?abs(dot(normalize(k[j]),waveWind/max(wind,.001))):.5;
  float weight=mix(.72,1.,clamp(wind/14.,0.,1.))*mix(.65,1.,alignment);
  result+=amp[j]*weight*sin(dot(p,k[j])*.098174770424681-time*hz[j])*keep;
 }return result;
}
vec3 localPosition(ivec2 p,float drop,out vec3 radial,out float raw,out float depth){
 vec2 uv=vec2(p)/RES-.5;
 vec3 delta=(cubeU*uv.x+cubeV*uv.y)*tileSize;
 float a=length(cubeCenter),b=length(cubeCenter+delta);
 float diff=(2.*dot(cubeCenter,delta)+dot(delta,delta))/(a+b);
 vec3 dd=delta/b-cubeCenter*(diff/(a*b));
 radial=cubeCenter/a+dd;
 vec2 data=sampleHeight(p);float dh=data.x;
 raw=centerHeight+dh;depth=oceanOn>.5?max(0.,data.y):0.;
 float heightDelta=dh+depth-centerWater;
 vec3 v=dd*centerRadius+radial*(heightDelta-drop);
 if(depth>0.&&waveOn>.5)v+=radial*waveHeight(detailOrigin+v+radial*drop,waveTime,tileSize/(RES*invRadius))*smoothstep(0.,2.,depth);
 return v;
}
void main(){
 ivec2 p=ivec2(vertexPosition.xy+.5);pageUV=vec2(p)/RES;
 float drop=vertexPosition.z>.5?max(.02,tileSize*.025/invRadius):0.;
 vec3 radial,temp;float raw,depth,unused,unusedDepth;
 vec3 v=localPosition(p,drop,radial,raw,depth);
 vec3 u=localPosition(p+ivec2(1,0),0.,temp,unused,unusedDepth)-localPosition(p-ivec2(1,0),0.,temp,unused,unusedDepth);
 vec3 w=localPosition(p+ivec2(0,1),0.,temp,unused,unusedDepth)-localPosition(p-ivec2(0,1),0.,temp,unused,unusedDepth);
 bool water=depth>0.;
 vec3 n=cross(u,w);normal=dot(n,n)<1e-18?radial:normalize(n);
 if(dot(normal,radial)<0.)normal=-normal;
 float h=raw*invRadius;
 vec3 col=h<-.001?vec3(48,91,130):h>.002?vec3(208,215,223):vec3(102,140,83);
 albedo=vec4(col/255.,water?0.:1.);if(water)albedo.r=clamp(log(1.+depth)/log(10001.),0.,1.);
 worldPos=patchOrigin+v*invRadius;relativePos=patchRelative+v*invRadius;
 detailPos=detailOrigin+v;gl_Position=mvp*vec4(v,1.);
}
)GLSL";
constexpr const char* groundBody=R"GLSL(
float groundHash(vec3 p,float period){p=mod(p,period);return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float groundNoise(vec3 p,float frequency){
 vec3 q=p*frequency,i=floor(q),f=fract(q);f=f*f*(3.-2.*f);float period=64.*frequency;
 return mix(mix(mix(groundHash(i,period),groundHash(i+vec3(1,0,0),period),f.x),mix(groundHash(i+vec3(0,1,0),period),groundHash(i+vec3(1,1,0),period),f.x),f.y),mix(mix(groundHash(i+vec3(0,0,1),period),groundHash(i+vec3(1,0,1),period),f.x),mix(groundHash(i+vec3(0,1,1),period),groundHash(i+vec3(1,1,1),period),f.x),f.y),f.z);
}
void localGround(vec3 p,vec3 radial,inout vec3 n,inout vec3 base){
 float footprint=max(length(dFdx(p)),length(dFdy(p)));
 float keep=1.-smoothstep(.2,1.4,footprint),fine=1.-smoothstep(.025,.16,footprint);
 float soil=groundNoise(p,.5),grit=groundNoise(p,8.);
 float grains=1.-smoothstep(.45,.68,groundNoise(p,2.));
 base*=mix(1.,.62+.72*soil,keep)*mix(1.,.73+.54*grit,fine);
 base*=mix(1.,.78+.38*grains,keep);
 vec3 grad=vec3(groundNoise(p+vec3(.06,0,0),8.)-grit,groundNoise(p+vec3(0,.06,0),8.)-grit,groundNoise(p+vec3(0,0,.06),8.)-grit);
 n=normalize(n-(grad-n*dot(grad,n))*.42*fine);
 float slope=1.-smoothstep(.55,.93,max(0.,dot(n,radial)));
 base=mix(base,base*vec3(.78,.74,.69),slope*.6);
}

in vec3 worldPos,normal,relativePos,detailPos;
in vec4 albedo;
in vec2 pageUV;
uniform sampler2D surfacePages;
uniform float surfacePageOn;
uniform vec4 surfacePageTransform;
uniform sampler2D materialColor,materialResponse;
uniform float materialLibraryOn;
out vec4 finalColor;
// Linear, periodic maps with guard texels. No atlas mip bleed; fade unresolved
// material frequencies by world-space pixel footprint before sampling.
vec2 materialUV(int id,vec2 p){
 vec2 slot=vec2(float(id%3),float(id/3))*130.;
 return (slot+1.+fract(p)*128.)/vec2(390.,260.);
}
struct SurfaceMaterial {float multiplier,rough,ao,f0;vec3 gradient;};
SurfaceMaterial sampleMaterialBand(int id,vec3 p,vec3 weights,float footprint,float scale){
 float period=(id==2?2.:id==0||id==3?8.:4.)*scale;
 float nominalRough=id==0?.79:id==1?.91:id==2?.93:id==3?.32:id==4?.84:.88;
 float f0=id==3?.018:id==2?.035:id==5?.045:.04;
 float fade=1.-smoothstep(period/128.*.7,period/128.*3.,footprint);
 SurfaceMaterial m=SurfaceMaterial(1.,nominalRough,1.,f0,vec3(0.));
 if(fade<=.001)return m;
 vec2 a=materialUV(id,p.yz/period),b=materialUV(id,p.xz/period),c=materialUV(id,p.xy/period);
 vec4 ca=texture(materialColor,a),cb=texture(materialColor,b),cc=texture(materialColor,c);
 vec4 ra=texture(materialResponse,a),rb=texture(materialResponse,b),rc=texture(materialResponse,c);
 vec2 ga=ra.rg*2.-1.,gb=rb.rg*2.-1.,gc=rc.rg*2.-1.;
 m.multiplier=mix(1.,1.5*dot(vec3(ca.r,cb.r,cc.r),weights),fade);
 m.rough=mix(nominalRough,dot(vec3(ra.b,rb.b,rc.b),weights),fade);
 m.ao=mix(1.,dot(vec3(ra.a,rb.a,rc.a),weights),fade);
 m.gradient=(vec3(0.,ga.x,ga.y)*weights.x+vec3(gb.x,0.,gb.y)*weights.y+vec3(gc.x,gc.y,0.)*weights.z)*fade;
 return m;
}
SurfaceMaterial sampleMaterial(int id,vec3 p,vec3 weights,float footprint){
 SurfaceMaterial m=sampleMaterialBand(id,p,weights,footprint,1.);
 // Preserve the periodic 64-metre patch origin. Finer bands use offset,
 // axis-permuted coordinates; each fades independently at its pixel footprint.
 float period=id==2?2.:id==0||id==3?8.:4.;
 if(footprint<period/128.*.75){
  SurfaceMaterial fine=sampleMaterialBand(id,p.zxy+vec3(.371,1.119,.533),weights.zxy,footprint,.25);
  m.multiplier*=mix(1.,fine.multiplier,.48);
  m.rough=clamp(m.rough+(fine.rough-(id==3?.32:id==2?.93:id==0?.79:id==1?.91:id==4?.84:.88))*.40,.12,.99);
  m.ao*=mix(1.,fine.ao,.40);m.gradient+=fine.gradient.yzx*.48;
 }
 if(footprint<period/512.*.75){
  SurfaceMaterial grain=sampleMaterialBand(id,p.yzx+vec3(.113,.217,.719),weights.yzx,footprint,.0625);
  m.multiplier*=mix(1.,grain.multiplier,.24);
  m.gradient+=grain.gradient.zxy*.26;m.ao*=mix(1.,grain.ao,.20);
 }
 return m;
}
SurfaceMaterial blendMaterial(SurfaceMaterial a,SurfaceMaterial b,float t){
 return SurfaceMaterial(mix(a.multiplier,b.multiplier,t),mix(a.rough,b.rough,t),mix(a.ao,b.ao,t),mix(a.f0,b.f0,t),mix(a.gradient,b.gradient,t));
}
void main(){
 vec3 delta=relativePos;
 float distanceToSurface=max(1e-9,length(delta));
 vec3 d=delta/distanceToSurface,v=-d,n=normalize(normal),radial=normalize(worldPos);
 float h=length(worldPos)-1.,slope=1.-clamp(dot(n,radial),0.,1.);
 float latitude=abs(radial.y),climate=uaPlanetNoise(radial*19.);
 vec3 base=pow(albedo.rgb,vec3(2.2));
 float rough=.82,ao=1.;vec3 f0=vec3(.04);
 bool water=albedo.a<.5;
 if(water){
  float depth=exp(albedo.r*log(10001.))-1.;
  vec3 bottom=vec3(.21,.30,.22)*exp(-depth*vec3(.32,.095,.055));
  base=vec3(.003,.018,.028)+bottom*.42;rough=.13;f0=vec3(.0204);
  // Shallow surf is a filtered material response, not an extra fluid mesh.
  float shore=(1.-smoothstep(.15,2.4,depth))*smoothstep(.48,.75,uaPlanetNoise(detailPos*.12));
  base=mix(base,vec3(.44,.49,.48),shore*.58);rough=mix(rough,.64,shore);
  vec3 tangent=normalize(cross(abs(radial.y)>.95?vec3(1,0,0):vec3(0,1,0),radial));
  vec3 side=cross(radial,tangent);
  // Screen footprint is computed from the normalized surface position.
  float footprint=max(length(dFdx(worldPos)),length(dFdy(worldPos)));
  float wx=0.,wy=0.;
  for(int k=0;k<4;k++){
   float freq=1800.*pow(2.4,float(k));
   float angle=float(k)*2.39996;vec3 dir=vec3(cos(angle),.37,sin(angle));
   float q=dot(radial,dir)*freq+waveTime*(1.4+.8*float(k));
   float keep=1.-smoothstep(.20,1.,footprint*freq);
   float a=.035*pow(.68,float(k))*cos(q)*keep;
   wx+=a*cos(angle);wy+=a*sin(angle);
  }
  n=normalize(n+tangent*wx+side*wy);
 }else{
  vec3 rock=mix(vec3(.09,.072,.054),vec3(.24,.20,.16),climate);
  if(planetProfile<.5||abs(planetProfile-3.)<.1){
   float dry=smoothstep(.35,.68,climate+latitude*.12);
   vec3 vegetation=mix(vec3(.035,.081,.021),vec3(.14,.11,.047),dry);
   base=mix(vegetation,rock,smoothstep(.025,.25,slope)+.0);
   float snow=smoothstep(.67,.92,latitude+max(0.,h)*105.);
   base=mix(base,vec3(.69,.75,.80),snow*(1.-smoothstep(.2,.65,slope)));
  }else if(planetProfile>3.5)base=mix(vec3(.17,.045,.018),vec3(.36,.14,.057),climate);
  else if(planetProfile>1.5)base=mix(vec3(.12,.077,.032),vec3(.32,.23,.12),climate);
  else base=rock;
  vec4 exoResponse=vec4(.5,.5,.5,.8);bool exoPage=surfacePageOn>.5&&planetProfile>=15.;
  if(mapOn>.5){vec2 page=surfacePageTransform.xy+pageUV*surfacePageTransform.zw;vec3 rgb=surfacePageOn>.5?texture(surfacePages,page).rgb:texture(texture0,mapUV(radial)).rgb;base=pow(rgb,vec3(2.2));if(exoPage)exoResponse=texture(surfacePages,page+vec2(0.,.5));}
  if(materialDetail>.5&&materialLibraryOn>.5){
   float footprint=max(length(dFdx(detailPos)),length(dFdy(detailPos)));
   vec3 weights=pow(abs(n),vec3(4.));weights/=max(1e-5,weights.x+weights.y+weights.z);
   // Illustrative material classification, not a measured geological map.
   // Preserve the measured albedo; material textures only modulate local response.
   int primary=5;float sandWeight=0.;float rockWeight=smoothstep(.025,.28,slope);
   float iceWeight=0.;
   if(planetProfile<.5||abs(planetProfile-3.)<.1){
    primary=4;sandWeight=smoothstep(.42,.68,climate);
    iceWeight=smoothstep(.70,.93,latitude+max(0.,h)*105.)*(1.-smoothstep(.2,.65,slope));
    if(mapOn>.5){float white=min(base.r,min(base.g,base.b));iceWeight*=smoothstep(.30,.65,white);}
   }else if(abs(planetProfile-17.)<.1){primary=4;sandWeight=smoothstep(.35,.68,climate);iceWeight=smoothstep(.68,.92,latitude+max(0.,h)*105.);}
   else if(abs(planetProfile-18.)<.1){primary=3;rockWeight*=.15;}
   else if(abs(planetProfile-16.)<.1){primary=1;}
   else if(abs(planetProfile-19.)<.1){primary=0;}
   else if(abs(planetProfile-4.)<.1){primary=2;}
   else if(abs(planetProfile-2.)<.1){primary=0;}
   else if(abs(planetProfile-11.)<.1||abs(planetProfile-14.)<.1){primary=3;rockWeight*=.15;}
   SurfaceMaterial mat=sampleMaterial(primary,detailPos,weights,footprint);
   if(sandWeight>.001)mat=blendMaterial(mat,sampleMaterial(1,detailPos,weights,footprint),sandWeight);
   if(rockWeight>.001&&primary!=0)mat=blendMaterial(mat,sampleMaterial(0,detailPos,weights,footprint),rockWeight);
   if(iceWeight>.001&&primary!=3)mat=blendMaterial(mat,sampleMaterial(3,detailPos,weights,footprint),iceWeight);
   base=clamp(base*mat.multiplier,0.,1.);
   rough=clamp(mat.rough,.12,.99);f0=vec3(mat.f0);ao=mat.ao;
   // Height-gradient perturbation is projected onto the actual tangent plane.
   vec3 g=mat.gradient-n*dot(mat.gradient,n);
   n=normalize(n-g);
  }
  if(planetProfile>=15.&&materialDetail>.5){
   float pixel=max(length(dFdx(detailPos)),length(dFdy(detailPos)));
   float stone=uaPlanetNoise(detailPos*.65),grain=uaPlanetNoise(detailPos*7.);
   float keep=1.-smoothstep(.12,.75,pixel);
   float micro=1.-smoothstep(.025,.16,pixel);
   base*=mix(1.,.72+.52*stone,keep)*mix(1.,.84+.32*grain,micro);
   vec3 gradient=vec3(uaPlanetNoise((detailPos+vec3(.08,0,0))*7.)-grain,uaPlanetNoise((detailPos+vec3(0,.08,0))*7.)-grain,uaPlanetNoise((detailPos+vec3(0,0,.08))*7.)-grain);
   n=normalize(n-(gradient-n*dot(gradient,n))*.25*micro);
  }
  if(planetProfile>=15.&&materialDetail>.5)localGround(detailPos,radial,n,base);
  if(exoPage){rough=mix(rough,exoResponse.a,.75);vec3 g=exoResponse.rgb*2.-1.;n=normalize(n-(g-n*dot(g,n)));if(abs(planetProfile-18.)<.1)f0=vec3(.018);}
 }
 if(!water&&climateParams.x>.5){
  vec3 weather=climateField(radial,h*climateRadius);
  base=mix(base,base*.57,weather.y);rough=mix(rough,.30,weather.y*.75);
  float snow=weather.z*(1.-smoothstep(.15,.55,slope));
  base=mix(base,vec3(.69,.75,.80),snow);rough=mix(rough,.62,snow);
 }
 float nl=max(0.,dot(n,sun)),nv=max(0.,dot(n,v));
 float day=smoothstep(-.025,.08,dot(radial,sun));
 // No invented sky irradiance on airless bodies or with atmosphere disabled.
 // Optical-depth dependent diffuse sky proxy and direct solar extinction.
 float mu=dot(radial,sun),alt=max(0.,h);
 float pathR=2./max(.001,max(mu,0.)+sqrt(max(mu,0.)*max(mu,0.)+2.*scaleR));
 float pathM=2./max(.001,max(mu,0.)+sqrt(max(mu,0.)*max(mu,0.)+2.*scaleM));
 vec3 tauR=betaR*scaleR*exp(-alt/max(scaleR,1e-6));
 float tauM=betaM*scaleM*exp(-alt/max(scaleM,1e-6));
 vec3 directTrans=exp(-tauR*pathR-vec3(tauM*pathM));
 vec3 skyIrradiance=(1.-exp(-tauR-vec3(tauM)))*day*.65;
 vec3 illumination=vec3(4.5)*cloudShadow(worldPos)*directTrans;
 // A micro-normal cannot illuminate the deep night of the reference body.
 float directHorizon=smoothstep(-.006,.006,mu);
 vec3 color=brdf(n,v,sun,base,rough,f0)*illumination*solarFlux*directHorizon;
 for(int i=0;i<4;i++)if(dot(extraRgb[i],extraRgb[i])>0.)color+=brdf(n,v,extraDir[i],base,rough,f0)*extraRgb[i]*4.5;
 color+=base*skyIrradiance*solarFlux*ao;
 // Preserve observational color on the night side across the orbital handoff.
 color+=mix(base,sqrt(max(base,vec3(0.))),.24)*vec3(.78,.89,1.)*inspectionFill*(1.-smoothstep(-.16,0.,mu));
 if(water){
  vec3 F=fresnelSchlick(nv,f0);color+=F*skyIrradiance*solarFlux;
 }
 vec3 tr;vec3 air=scatter(d,distanceToSurface,tr);
 vec4 cl=clouds(d,distanceToSurface);
 vec3 result=(color*tr*(1.-cl.a)+(cl.rgb*tr+air)*solarFlux)*lightGain;
 float mist=1.-exp(-climateFog*min(distanceToSurface*climateRadius,12000.)*.0014);
 result=mix(result,vec3(.33,.39,.45)*solarFlux*lightGain*(.12+.88*day),mist);
 finalColor=vec4(finishColor(result),1.);
}
)GLSL";
constexpr const char* safeSky=R"GLSL(#version 330 core
uniform vec3 cloudParams;
uniform float cloudSeed,cloudClock,cloudOn;
uniform int cloudSamples;
float scHash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float scNoise(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(scHash(i),scHash(i+vec3(1,0,0)),f.x),mix(scHash(i+vec3(0,1,0)),scHash(i+vec3(1,1,0)),f.x),f.y),mix(mix(scHash(i+vec3(0,0,1)),scHash(i+vec3(1,0,1)),f.x),mix(scHash(i+vec3(0,1,1)),scHash(i+vec3(1,1,1)),f.x),f.y),f.z);
}

uniform vec4 climateParams,climateStorm0,climateStorm1,climateStorm2;
uniform vec3 climateFront;
uniform float climateRadius,climateFog;
vec3 climateField(vec3 p,float h){
 vec3 d=normalize(p);float lat=d.y-climateParams.z;
 float front=1.-smoothstep(.035,.22,abs(dot(d,climateFront)-.16*sin(d.y*11.)));
 float storm=max(smoothstep(.79,.995,dot(d,climateStorm0.xyz))*climateStorm0.w,max(smoothstep(.79,.995,dot(d,climateStorm1.xyz))*climateStorm1.w,smoothstep(.79,.995,dot(d,climateStorm2.xyz))*climateStorm2.w));
 float humidity=clamp(climateParams.w-.19*abs(lat)+.24*front+.40*storm,0.,1.);
 float cloud=clamp(.65*front+.95*storm+.35*humidity,0.,1.);
 float temp=climateParams.y+18.-58.*lat*lat-.0045*max(0.,h);
 float snow=1.-smoothstep(268.,276.,temp);
 float cover=climateParams.x>1.5||climateParams.y<240.?snow*(.22+.78*humidity):0.;
 float rain=smoothstep(.54,.91,humidity+.28*storm+.12*front)*(1.-snow);
 float wet=climateParams.x>1.5?clamp(.55*rain+.35*humidity,0.,1.):0.;
 return vec3(cloud,wet,cover)*step(.5,climateParams.x);
}

float scWeather(vec3 p,float seed,float clock){vec3 q=normalize(p)*8.+vec3(clock+seed,seed*.37,seed*.73);
 q+=.9*vec3(scNoise(q*.47+vec3(3,0,0)),scNoise(q*.47+vec3(0,7,0)),scNoise(q*.47+vec3(0,0,13)));
 return clamp(.6*scNoise(q)+.3*scNoise(q*2.1)+.1*scNoise(q*4.3)+.36*(climateField(p,0.).x-.45)*step(.5,climateParams.x),0.,1.);}
vec2 scHit(vec3 o,vec3 d,float r){float b=dot(o,d),h=r*r-dot(o-d*b,o-d*b);if(h<0.)return vec2(1e8,-1e8);float q=sqrt(h);return vec2(-b-q,-b+q);}
vec4 scCloud(vec3 o,vec3 d,vec3 light,float limit){
 if(cloudOn<.5||cloudParams.y<=cloudParams.x)return vec4(0.);
 vec2 outer=scHit(o,d,1.+cloudParams.y),inner=scHit(o,d,1.+cloudParams.x);
 float a=max(0.,outer.x),b=min(limit,outer.y),trans=1.;vec3 sum=vec3(0.);
 if(b<=a)return vec4(0.);
 for(int section=0;section<2;section++){
  float lo=section==0?a:max(a,inner.y),hi=section==0?min(b,inner.x):b;
  if(inner.y<inner.x){if(section==1)break;lo=a;hi=b;}
  if(hi<=lo)continue;
  int samples=clamp(cloudSamples,1,24);float ds=(hi-lo)/float(samples);
  for(int i=0;i<24;i++){
   if(i>=samples||trans<.008)break;vec3 p=o+d*(lo+(float(i)+.5)*ds);
   float h=clamp((length(p)-1.-cloudParams.x)/(cloudParams.y-cloudParams.x),0.,1.);
   float cover=scWeather(p,cloudSeed,cloudClock),top=.88;
   if(cloudSamples>=16){float width=max(.00025,cloudParams.y-cloudParams.x);vec3 q=p/width+vec3(cloudSeed*.73,cloudSeed*.39,cloudClock*.4);
    float billow=scNoise(q*.65),erosion=.65*scNoise(q*2.7)+.35*scNoise(q*6.1);
    cover+=.19*(billow-.5)-.12*(erosion-.35);top=mix(.63,1.05,billow);}
   float den=smoothstep(cloudParams.z,min(.99,cloudParams.z+.24),cover)*smoothstep(0.,.15,h)*(1.-smoothstep(top-.25,top,h));
   float alpha=1.-exp(-den*ds*1200.);vec3 c=mix(vec3(.06,.08,.13),vec3(.94,.92,.89),sqrt(max(0.,dot(normalize(p),light))));
   sum+=trans*alpha*c;trans*=1.-alpha;
  }
 }
 return vec4(sum,1.-trans);
}
uniform vec3 observer,sun,viewForward,viewRight,viewUp,airTint;
uniform vec2 viewport,subpixelJitter;
uniform float airHeight,airScale,airDensity,solarFlux,lightGain,compositeSky;
uniform vec3 magneticAxis;
uniform float auroraActivity,auroraTime;
uniform int auroraSamples;
vec3 surfaceAurora(vec3 observerPos,vec3 ray,vec3 lightDir,float limit){
 if(auroraActivity<=0.)return vec3(0.);
 // Earth: roughly 100–300 km, expressed in planetary radii.
 float b=dot(observerPos,ray),p2=dot(observerPos-ray*b,observerPos-ray*b);
 float h=1.048*1.048-p2;
 if(h<=0.)return vec3(0.);
 float lo=max(0.,-b-sqrt(h)),hi=min(limit,-b+sqrt(h));
 float floorH=1.015*1.015-p2;
 if(floorH>0.){
  float innerLo=-b-sqrt(floorH),innerHi=-b+sqrt(floorH);
  if(innerLo>lo)hi=min(hi,innerLo);else if(innerHi>lo)lo=max(lo,innerHi);
 }
 if(hi<=lo)return vec3(0.);
 float ds=(hi-lo)/float(max(auroraSamples,1));
 vec3 bx=normalize(cross(magneticAxis,vec3(0,0,1))),by=cross(magneticAxis,bx),result=vec3(0.);
 for(int i=0;i<16;i++){
  if(i>=auroraSamples)break;
  vec3 p=observerPos+ray*(lo+(float(i)+.5)*ds);
  float r=length(p);vec3 n=p/r;
  float az=atan(dot(n,by),dot(n,bx));
  float oval=acos(clamp(abs(dot(n,magneticAxis)),0.,1.))-.28;
  oval+=.025*sin(az*8.+auroraTime*.35);
  float curtain=.55+.25*sin(az*31.+auroraTime*.7)+.20*sin(az*71.-auroraTime*.4);
  float band=exp(-oval*oval/.002);
  float altitude=clamp((r-1.015)/.033,0.,1.);
  float vertical=smoothstep(0.,.20,altitude)*(1.-smoothstep(.45,1.,altitude));
  float night=1.-smoothstep(-.28,.05,dot(n,lightDir));
  // Field-aligned curtains with fine travelling modulation.
  float particle=.7+.3*sin(az*43.+altitude*18.-auroraTime*1.8);
  vec3 tint=mix(vec3(.045,1.,.23),vec3(.75,.13,.42),altitude);
  result+=tint*band*curtain*vertical*night*particle*ds/.033;
 }
 return result*auroraActivity*.35;
}
out vec4 finalColor;
void main(){
 vec2 uv=(gl_FragCoord.xy+subpixelJitter-.5*viewport)/viewport.y;
 vec3 d=normalize(viewForward+1.1547005*(viewRight*uv.x+viewUp*uv.y));
 float b=dot(observer,d),impact2=dot(observer-d*b,observer-d*b),r=1.+airHeight;
 float h=r*r-impact2;
 if(h<0.||airDensity<=0.){if(compositeSky>.5)discard;finalColor=vec4(.001,.002,.006,1.);return;}
 float a=max(0.,-b-sqrt(h)),e=-b+sqrt(h),g=1.-impact2;
 if(g>=0.&&-b-sqrt(g)>0.)e=min(e,-b-sqrt(g));
 float len=max(0.,e-a),density=0.,lit=0.;
 for(int i=0;i<8;i++){vec3 p=observer+d*(a+(float(i)+.5)*len/8.);float q=exp(-max(0.,length(p)-1.)/max(airScale,1e-6))*len/(8.*sqrt(max(airScale,1e-6)));density+=q;lit+=q*smoothstep(-.13,.15,dot(normalize(p),sun));}
 float opacity=1.-exp(-density*airDensity);
 float disc=smoothstep(.99994,.99998,dot(d,sun));
 vec3 c=compositeSky>.5?airTint*opacity*(.04+.96*lit/max(density,1e-6))*pow(max(0.,solarFlux*lightGain),1./2.2):vec3(.001,.002,.006)*(1.-opacity)+(airTint*opacity*(.04+.96*lit/max(density,1e-6))+vec3(1.,.88,.65)*disc)*pow(max(0.,solarFlux*lightGain),1./2.2);
 float groundLimit=(g>=0.&&-b-sqrt(g)>0.)?-b-sqrt(g):1e6;
 vec3 emission=surfaceAurora(observer,d,sun,groundLimit)*(1.-.7*opacity);
 c+=pow(clamp(emission,0.,1.),vec3(1./2.2));
 vec4 cl=scCloud(observer,d,sun,groundLimit);c=c*(1.-cl.a)+cl.rgb*pow(max(0.,solarFlux*lightGain),1./2.2);
 if(compositeSky>.5){float a=clamp(max(1.-(1.-opacity)*(1.-cl.a),max(c.r,max(c.g,c.b))),0.,1.);if(a<.0001)discard;finalColor=vec4(clamp(c/a,0.,1.),a);}else finalColor=vec4(clamp(c,0.,1.),1.);
}
)GLSL";
constexpr const char* safeVS=R"GLSL(#version 330 core
in vec3 vertexPosition,vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 patchOrigin,detailOrigin;
uniform float invRadius;
out vec3 normal,worldPos,detailPos;
out vec4 albedo;
in vec2 vertexTexCoord;
out vec2 pageUV;
void main(){normal=vertexNormal;worldPos=patchOrigin+vertexPosition*invRadius;detailPos=detailOrigin+vertexPosition;albedo=vertexColor;pageUV=vertexTexCoord;gl_Position=mvp*vec4(vertexPosition,1.);}
)GLSL";
constexpr const char* safeFS=R"GLSL(#version 330 core
uniform float planetProfile,materialDetail;
float groundHash(vec3 p,float period){p=mod(p,period);return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float groundNoise(vec3 p,float frequency){
 vec3 q=p*frequency,i=floor(q),f=fract(q);f=f*f*(3.-2.*f);float period=64.*frequency;
 return mix(mix(mix(groundHash(i,period),groundHash(i+vec3(1,0,0),period),f.x),mix(groundHash(i+vec3(0,1,0),period),groundHash(i+vec3(1,1,0),period),f.x),f.y),mix(mix(groundHash(i+vec3(0,0,1),period),groundHash(i+vec3(1,0,1),period),f.x),mix(groundHash(i+vec3(0,1,1),period),groundHash(i+vec3(1,1,1),period),f.x),f.y),f.z);
}
void localGround(vec3 p,vec3 radial,inout vec3 n,inout vec3 base){
 float footprint=max(length(dFdx(p)),length(dFdy(p)));
 float keep=1.-smoothstep(.2,1.4,footprint),fine=1.-smoothstep(.025,.16,footprint);
 float soil=groundNoise(p,.5),grit=groundNoise(p,8.);
 float grains=1.-smoothstep(.45,.68,groundNoise(p,2.));
 base*=mix(1.,.62+.72*soil,keep)*mix(1.,.73+.54*grit,fine);
 base*=mix(1.,.78+.38*grains,keep);
 vec3 grad=vec3(groundNoise(p+vec3(.06,0,0),8.)-grit,groundNoise(p+vec3(0,.06,0),8.)-grit,groundNoise(p+vec3(0,0,.06),8.)-grit);
 n=normalize(n-(grad-n*dot(grad,n))*.42*fine);
 float slope=1.-smoothstep(.55,.93,max(0.,dot(n,radial)));
 base=mix(base,base*vec3(.78,.74,.69),slope*.6);
}

uniform vec3 cloudParams;
uniform float cloudSeed,cloudClock,cloudOn;
uniform int cloudSamples;
float scHash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float scNoise(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(scHash(i),scHash(i+vec3(1,0,0)),f.x),mix(scHash(i+vec3(0,1,0)),scHash(i+vec3(1,1,0)),f.x),f.y),mix(mix(scHash(i+vec3(0,0,1)),scHash(i+vec3(1,0,1)),f.x),mix(scHash(i+vec3(0,1,1)),scHash(i+vec3(1,1,1)),f.x),f.y),f.z);
}

uniform vec4 climateParams,climateStorm0,climateStorm1,climateStorm2;
uniform vec3 climateFront;
uniform float climateRadius,climateFog;
vec3 climateField(vec3 p,float h){
 vec3 d=normalize(p);float lat=d.y-climateParams.z;
 float front=1.-smoothstep(.035,.22,abs(dot(d,climateFront)-.16*sin(d.y*11.)));
 float storm=max(smoothstep(.79,.995,dot(d,climateStorm0.xyz))*climateStorm0.w,max(smoothstep(.79,.995,dot(d,climateStorm1.xyz))*climateStorm1.w,smoothstep(.79,.995,dot(d,climateStorm2.xyz))*climateStorm2.w));
 float humidity=clamp(climateParams.w-.19*abs(lat)+.24*front+.40*storm,0.,1.);
 float cloud=clamp(.65*front+.95*storm+.35*humidity,0.,1.);
 float temp=climateParams.y+18.-58.*lat*lat-.0045*max(0.,h);
 float snow=1.-smoothstep(268.,276.,temp);
 float cover=climateParams.x>1.5||climateParams.y<240.?snow*(.22+.78*humidity):0.;
 float rain=smoothstep(.54,.91,humidity+.28*storm+.12*front)*(1.-snow);
 float wet=climateParams.x>1.5?clamp(.55*rain+.35*humidity,0.,1.):0.;
 return vec3(cloud,wet,cover)*step(.5,climateParams.x);
}

float scWeather(vec3 p,float seed,float clock){vec3 q=normalize(p)*8.+vec3(clock+seed,seed*.37,seed*.73);
 q+=.9*vec3(scNoise(q*.47+vec3(3,0,0)),scNoise(q*.47+vec3(0,7,0)),scNoise(q*.47+vec3(0,0,13)));
 return clamp(.6*scNoise(q)+.3*scNoise(q*2.1)+.1*scNoise(q*4.3)+.36*(climateField(p,0.).x-.45)*step(.5,climateParams.x),0.,1.);}
vec2 scHit(vec3 o,vec3 d,float r){float b=dot(o,d),h=r*r-dot(o-d*b,o-d*b);if(h<0.)return vec2(1e8,-1e8);float q=sqrt(h);return vec2(-b-q,-b+q);}
vec4 scCloud(vec3 o,vec3 d,vec3 light,float limit){
 if(cloudOn<.5||cloudParams.y<=cloudParams.x)return vec4(0.);
 vec2 outer=scHit(o,d,1.+cloudParams.y),inner=scHit(o,d,1.+cloudParams.x);
 float a=max(0.,outer.x),b=min(limit,outer.y),trans=1.;vec3 sum=vec3(0.);
 if(b<=a)return vec4(0.);
 for(int section=0;section<2;section++){
  float lo=section==0?a:max(a,inner.y),hi=section==0?min(b,inner.x):b;
  if(inner.y<inner.x){if(section==1)break;lo=a;hi=b;}
  if(hi<=lo)continue;
  int samples=clamp(cloudSamples,1,24);float ds=(hi-lo)/float(samples);
  for(int i=0;i<24;i++){
   if(i>=samples||trans<.008)break;vec3 p=o+d*(lo+(float(i)+.5)*ds);
   float h=clamp((length(p)-1.-cloudParams.x)/(cloudParams.y-cloudParams.x),0.,1.);
   float cover=scWeather(p,cloudSeed,cloudClock),top=.88;
   if(cloudSamples>=16){float width=max(.00025,cloudParams.y-cloudParams.x);vec3 q=p/width+vec3(cloudSeed*.73,cloudSeed*.39,cloudClock*.4);
    float billow=scNoise(q*.65),erosion=.65*scNoise(q*2.7)+.35*scNoise(q*6.1);
    cover+=.19*(billow-.5)-.12*(erosion-.35);top=mix(.63,1.05,billow);}
   float den=smoothstep(cloudParams.z,min(.99,cloudParams.z+.24),cover)*smoothstep(0.,.15,h)*(1.-smoothstep(top-.25,top,h));
   float alpha=1.-exp(-den*ds*1200.);vec3 c=mix(vec3(.06,.08,.13),vec3(.94,.92,.89),sqrt(max(0.,dot(normalize(p),light))));
   sum+=trans*alpha*c;trans*=1.-alpha;
  }
 }
 return vec4(sum,1.-trans);
}
in vec3 normal,worldPos,detailPos;
in vec4 albedo;
in vec2 pageUV;
uniform sampler2D surfacePages;
uniform float surfacePageOn;
uniform vec4 surfacePageTransform;
uniform vec3 sun;
uniform sampler2D texture0;
uniform float mapOn,inspectionFill;
uniform vec3 observer,airTint;
uniform float airScale,airDensity,solarFlux,lightGain;
uniform vec3 extraDir[4],extraRgb[4];
out vec4 finalColor;
void main(){
 vec3 n=normalize(normal);
 // Compatibility mode still uses the resident procedural material normal.
 if(surfacePageOn>.5&&planetProfile>=15.&&albedo.a>.5){
  vec3 grad=texture(surfacePages,surfacePageTransform.xy+pageUV*surfacePageTransform.zw+vec2(0.,.5)).rgb*2.-1.;
  n=normalize(n-(grad-n*dot(grad,n)));
 }
 vec3 light=vec3(solarFlux*max(0.,dot(n,sun)));
 for(int i=0;i<4;i++)light+=extraRgb[i]*max(0.,dot(n,extraDir[i]));
 vec3 base=albedo.a<.5?vec3(.07,.22,.38):albedo.rgb;
 if(mapOn>.5){vec3 p=normalize(worldPos);vec2 uv=vec2(fract(.5-atan(p.z,p.x)/6.283185307),.5-asin(clamp(p.y,-1.,1.))/3.141592654);base=surfacePageOn>.5?texture(surfacePages,surfacePageTransform.xy+pageUV*surfacePageTransform.zw).rgb:texture(texture0,uv).rgb;}
 if(albedo.a>.5&&planetProfile>=15.&&materialDetail>.5){localGround(detailPos,normalize(worldPos),n,base);light=vec3(solarFlux*(.055+.945*max(0.,dot(n,sun))));for(int j=0;j<4;j++)light+=extraRgb[j]*max(0.,dot(n,extraDir[j]));}
 if(albedo.a<.5){float depth=exp(albedo.r*log(10001.))-1.;base=mix(vec3(.10,.43,.45),vec3(.035,.12,.25),1.-exp(-depth*.09));}
 if(albedo.a>.5&&climateParams.x>.5){vec3 cw=climateField(worldPos,(length(worldPos)-1.)*climateRadius);base=mix(base,base*.73,cw.y);base=mix(base,vec3(.84,.89,.92),cw.z);}
 vec3 linearBase=pow(max(base,vec3(0.)),vec3(2.2));
 vec3 inspection=mix(linearBase,sqrt(linearBase),.24)*vec3(.78,.89,1.)*inspectionFill*(1.-smoothstep(-.16,0.,dot(normalize(worldPos),sun)));
 float path=length(worldPos-observer);float fog=1.-exp(-min(path,.2)*airDensity*exp(-max(0.,length(observer)-1.)/max(airScale,1e-6))*8.);fog=1.-(1.-fog)*exp(-climateFog*min(path*climateRadius,12000.)*.0014);vec3 haze=airTint*(.08+.92*smoothstep(-.13,.15,dot(normalize(worldPos),sun)));vec3 lit=pow(max(vec3(0.),(linearBase*light+inspection)*lightGain),vec3(1./2.2));vec3 col=mix(lit,haze*pow(max(0.,solarFlux*lightGain),1./2.2),fog);vec4 cl=scCloud(observer,normalize(worldPos-observer),sun,path);col=col*(1.-cl.a)+cl.rgb*pow(max(0.,solarFlux*lightGain),1./2.2);finalColor=vec4(clamp(col,0.,1.),1.);
}
)GLSL";
void setVec(Shader s,const char* name,Vec p){const float a[]={float(p.x),float(p.y),float(p.z)};int l=GetShaderLocation(s,name);if(l>=0)SetShaderValue(s,l,a,SHADER_UNIFORM_VEC3);}
void setFloat(Shader s,const char* name,double x){float v=float(x);int l=GetShaderLocation(s,name);if(l>=0)SetShaderValue(s,l,&v,SHADER_UNIFORM_FLOAT);}
Shader compile(const char* vs,const char* body){
 std::string source=std::string("#version 330 core\n")+common+body;
 Shader s=LoadShaderFromMemory(vs,source.c_str());
 if(!s.id||s.id==rlGetShaderIdDefault())throw std::runtime_error("Planet shader compilation failed");
 return s;
}
}
PlanetShaders::~PlanetShaders(){if(materialColor_.id)UnloadTexture(materialColor_);if(materialResponse_.id)UnloadTexture(materialResponse_);if(surfaceMap_.id)UnloadTexture(surfaceMap_);if(safeSky_.id&&safeSky_.id!=rlGetShaderIdDefault())UnloadShader(safeSky_);if(sky_.id)UnloadShader(sky_);if(ground_.id)UnloadShader(ground_);if(heightGround_.id)UnloadShader(heightGround_);if(safeHeightGround_.id)UnloadShader(safeHeightGround_);if(safeGround_.id&&safeGround_.id!=rlGetShaderIdDefault())UnloadShader(safeGround_);}
void PlanetShaders::init(bool compatibility,bool displacement){
 displacement_=false;
 safe_=compatibility||advancedFailed_;
 if(!safe_){
  try{if(!sky_.id)sky_=compile(nullptr,skyBody);if(!ground_.id)ground_=compile(groundVS,groundBody);}
  catch(const std::exception& e){TraceLog(LOG_WARNING,"Advanced planet shader failed: %s; compatibility fallback",e.what());advancedFailed_=true;safe_=true;}
 }
 if(safe_&&!safeSky_.id&&!safeSkyFailed_){safeSky_=LoadShaderFromMemory(nullptr,safeSky);if(!safeSky_.id||safeSky_.id==rlGetShaderIdDefault()){safeSky_={};safeSkyFailed_=true;}}
 if(safe_&&!safeGround_.id){
  safeGround_=LoadShaderFromMemory(safeVS,safeFS);
  if(!safeGround_.id||safeGround_.id==rlGetShaderIdDefault()){
   safeGround_={rlGetShaderIdDefault(),rlGetShaderLocsDefault()};
   TraceLog(LOG_WARNING,"Compatibility planet shader failed; default material fallback");
  }
 }
 for(Shader target:{ground_,safeGround_})if(target.id&&target.id!=rlGetShaderIdDefault())target.locs[SHADER_LOC_MAP_NORMAL]=GetShaderLocation(target,"surfacePages");
 if(displacement){
  Shader& target=safe_?safeHeightGround_:heightGround_;
  bool& failed=safe_?safeHeightFailed_:heightFailed_;
  if(!target.id&&!failed){
   try{
    if(safe_){target=LoadShaderFromMemory(heightVS,safeFS);if(!target.id||target.id==rlGetShaderIdDefault()){target={};throw std::runtime_error("Safe displacement shader");}}
    else target=compile(heightVS,groundBody);
    int loc=GetShaderLocation(target,"terrainData");if(loc<0){UnloadShader(target);target={};throw std::runtime_error("Height sampler unavailable");}
    target.locs[SHADER_LOC_MAP_METALNESS]=loc;
    target.locs[SHADER_LOC_MAP_NORMAL]=GetShaderLocation(target,"surfacePages");
    TraceLog(LOG_INFO,"GPU terrain displacement shader ready (compatibility=%d)",int(safe_));
   }catch(const std::exception& e){failed=true;TraceLog(LOG_WARNING,"Height displacement unavailable: %s; CPU fallback",e.what());}
  }
  displacement_=target.id&&!failed;
 }
}
void PlanetShaders::prepareMaterials(){
 if(safe_||materialAttempted_)return;
 materialAttempted_=true;
 auto maps=buildMaterialAtlas();
 materialColor_={rlLoadTexture(maps.color.data(),materialWidth,materialHeight,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),materialWidth,materialHeight,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
 materialResponse_={rlLoadTexture(maps.response.data(),materialWidth,materialHeight,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),materialWidth,materialHeight,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
 if(!materialColor_.id||!materialResponse_.id){TraceLog(LOG_WARNING,"PBR material maps unavailable; base surface retained");return;}
 for(auto t:{materialColor_,materialResponse_}){SetTextureFilter(t,TEXTURE_FILTER_BILINEAR);SetTextureWrap(t,TEXTURE_WRAP_CLAMP);}
 TraceLog(LOG_INFO,"PBR material library: %d materials, two %dx%d RGBA8 atlases",materialCount,materialWidth,materialHeight);
}
void PlanetShaders::bindMaterials(Material& material){
 material.maps[MATERIAL_MAP_ROUGHNESS].texture={};
 material.maps[MATERIAL_MAP_OCCLUSION].texture={};
 if(safe_||!materialColor_.id||!materialResponse_.id)return;
 Shader sh=ground();
 int c=GetShaderLocation(sh,"materialColor"),r=GetShaderLocation(sh,"materialResponse");
 if(c<0||r<0)return;
 sh.locs[SHADER_LOC_MAP_ROUGHNESS]=c;sh.locs[SHADER_LOC_MAP_OCCLUSION]=r;
 material.maps[MATERIAL_MAP_ROUGHNESS].texture=materialColor_;
 material.maps[MATERIAL_MAP_OCCLUSION].texture=materialResponse_;
}
void PlanetShaders::loadSurface(int profile,const std::optional<ExoSurface>& model){
 constexpr const char* names[]={"","mercury","venus_surface","earth_daymap","mars","","","","","moon","io","europa","ganymede","callisto","enceladus"};
 auto base=std::filesystem::path(GetApplicationDirectory())/"data";
 auto science=profile>0&&profile<=14?scienceData(base,names[profile]):base;
 const auto modelSeed=model?std::optional<std::uint32_t>(model->seed):std::nullopt;
 if(loadedProfile_==profile&&loadedScience_==science&&loadedExoSeed_==modelSeed)return;
 if(surfaceMap_.id)UnloadTexture(surfaceMap_);
 surfaceMap_={};surfacePages_.clear();loadedProfile_=profile;loadedScience_=science;loadedExoSeed_=modelSeed;
 if(model){
  auto pixels=exoColorMap(*model);Image im{pixels.data(),512,256,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
  surfaceMap_=LoadTextureFromImage(im);if(surfaceMap_.id){GenTextureMipmaps(&surfaceMap_);SetTextureFilter(surfaceMap_,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(surfaceMap_,TEXTURE_WRAP_REPEAT);rlTextureParameters(surfaceMap_.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);}
  return;
 }
 if(profile<=0||profile>14||!names[profile][0])return;
 std::error_code ec;
 for(const auto& path:planetMapCandidates(base,names[profile],true)){
  if(!std::filesystem::is_regular_file(path,ec))continue;
  surfaceMap_=LoadTexture(path.string().c_str());
  if(surfaceMap_.id){auto root=path.parent_path();if(root.filename()=="ultra")root=root.parent_path();surfacePages_=root.parent_path()/"surface-pages"/names[profile];break;}
 }
 if(surfaceMap_.id){GenTextureMipmaps(&surfaceMap_);SetTextureFilter(surfaceMap_,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(surfaceMap_,TEXTURE_WRAP_REPEAT);rlTextureParameters(surfaceMap_.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Terrain map loaded: %s (%dx%d)",names[profile],surfaceMap_.width,surfaceMap_.height);}
 if(!surfaceMap_.id)TraceLog(LOG_WARNING,"Terrain map unavailable: %s",names[profile]);

}
void PlanetShaders::update(const SurfaceCamera& c,const PlanetEffects& e){
 init(e.compatibility,e.gpuTerrain&&!e.pathTracing);loadSurface(e.profile,e.exoplanet);if(ground().id!=rlGetShaderIdDefault())setFloat(ground(),"surfacePageOn",0.);
 Vec light=e.actualSun.length()>0?e.actualSun.unit():sunDirection(e.sunAngle);
 if(ground().id!=rlGetShaderIdDefault())setFloat(ground(),"inspectionFill",e.nightInspection&&e.profile>0&&e.profile<=14?e.lighting.solar*planetInspectionLevel(e.profile):0.);
 const auto weather=e.exoplanet?e.exoplanet->weather():ExoWeather{.007,.010,.48,0};
 auto weatherUniforms=[&](Shader s){
  const auto& climate=e.climate;
  auto vec4=[&](const char* name,Vec xyz,double w){float f[]={float(xyz.x),float(xyz.y),float(xyz.z),float(w)};int loc=GetShaderLocation(s,name);if(loc>=0)SetShaderValue(s,loc,f,SHADER_UNIFORM_VEC4);};
  vec4("climateParams",{climate.enabled?(climate.liquid?2.:1.):0.,climate.meanK,climate.declination},climate.humidity);
  for(int i=0;i<3;++i)vec4(TextFormat("climateStorm%d",i),climate.storms[i].center,climate.storms[i].strength);
  setVec(s,"climateFront",climate.front);setFloat(s,"climateRadius",c.radiusM);
  setFloat(s,"climateFog",e.atmosphere?e.localWeather.fog*std::exp(-std::max(0.,c.altitude())/1500.):0.);
  setVec(s,"cloudParams",{weather.base,weather.top,weather.coverage});setFloat(s,"cloudSeed",weather.seed);
  setFloat(s,"cloudClock",e.clock);setFloat(s,"cloudOn",e.clouds&&e.atmosphere&&atmospherePreset(e.profile).clouds?1:0);
  int samples=std::clamp(e.cloudSamples,1,48);int location=GetShaderLocation(s,"cloudSamples");if(location>=0)SetShaderValue(s,location,&samples,SHADER_UNIFORM_INT);
 };
 auto auroraUniforms=[&](Shader s){
  setVec(s,"magneticAxis",e.magneticAxis.unit());setFloat(s,"auroraActivity",e.atmosphere?e.auroraActivity:0.);
  setFloat(s,"auroraTime",e.auroraTime);int count=std::clamp(e.auroraSamples,1,16);
  SetShaderValue(s,GetShaderLocation(s,"auroraSamples"),&count,SHADER_UNIFORM_INT);
 };
 if(safe_){
  Vec tint=e.profile==2?Vec{1.,.79,.43}:e.profile==4?Vec{.95,.44,.22}:Vec{.19,.43,1.};
  double scale=e.profile==2?.00263:e.profile==4?.00319:.00133;
  double height=e.profile==2?.018:e.profile==4?.025:.016;
  double density=!e.atmosphere||e.profile==1||e.profile>=9?0.:e.profile==2?3.8:e.profile==4?.7:2.1;
  if(e.exoplanet){auto air=atmospherePreset(e.profile);double maxChannel=std::max({air.rayleigh.x,air.rayleigh.y,air.rayleigh.z,1.});tint=air.rayleigh/maxChannel;scale=air.scaleR;height=air.height;density=e.atmosphere?(air.mie+maxChannel)*.025:0.;if(air.mie==0&&air.rayleigh.length()==0)density=0.;}
  for(auto s:{safeSky_,ground()})if(s.id&&s.id!=rlGetShaderIdDefault()){
   weatherUniforms(s);setFloat(s,"compositeSky",e.compositeSky?1:0);setFloat(s,"planetProfile",e.profile);setFloat(s,"materialDetail",e.materialDetail?1:0);setVec(s,"observer",c.position/c.radiusM);setVec(s,"sun",light);setVec(s,"airTint",tint);setFloat(s,"airScale",scale);setFloat(s,"airDensity",density);setFloat(s,"airHeight",height);setLightUniforms(s,e.lighting,e.exposure);
  }
  if(ground().id!=rlGetShaderIdDefault())setFloat(ground(),"mapOn",surfaceMap_.id?1:0);
  if(safeSky_.id&&safeSky_.id!=rlGetShaderIdDefault())auroraUniforms(safeSky_);
  if(safeSky_.id){Vec f=c.forward(),up=c.viewUp();setVec(safeSky_,"viewForward",f);setVec(safeSky_,"viewUp",up);setVec(safeSky_,"viewRight",f.cross(up).unit());float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};SetShaderValue(safeSky_,GetShaderLocation(safeSky_,"viewport"),viewport,SHADER_UNIFORM_VEC2);float jitter[]={float(e.jitterX),float(e.jitterY)};SetShaderValue(safeSky_,GetShaderLocation(safeSky_,"subpixelJitter"),jitter,SHADER_UNIFORM_VEC2);}
  return;
 }
 if(e.materialDetail)prepareMaterials();
 setFloat(ground(),"materialLibraryOn",e.materialDetail&&materialColor_.id&&materialResponse_.id?1.:0.);
 auto p=atmospherePreset(e.profile);setFloat(ground(),"mapOn",surfaceMap_.id?1:0);
 for(auto s:{sky_,ground()}){
  setFloat(s,"compositeSky",e.compositeSky?1:0);setVec(s,"observer",c.position/c.radiusM);setVec(s,"sun",light);setVec(s,"betaR",e.atmosphere?p.rayleigh:Vec{});
  setFloat(s,"betaM",e.atmosphere?p.mie:0);setFloat(s,"scaleR",p.scaleR);setFloat(s,"scaleM",p.scaleM);setFloat(s,"outerRadius",1+p.height);
  weatherUniforms(s);setFloat(s,"waveOn",c.ocean?1.:0.);setFloat(s,"waveTime",e.waveTime>=0?e.waveTime:e.clock);setVec(s,"waveWind",e.localWeather.wind);
  setFloat(s,"exposure",e.exposure);setFloat(s,"linearOutput",e.hdr?1:0);setFloat(s,"materialDetail",e.materialDetail?1:0);setFloat(s,"planetProfile",e.profile);setLightUniforms(s,e.lighting);
 }
 auroraUniforms(sky_);
 Vec f=c.forward(),up=c.viewUp();setVec(sky_,"viewForward",f);setVec(sky_,"viewUp",up);setVec(sky_,"viewRight",f.cross(up).unit());
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};SetShaderValue(sky_,GetShaderLocation(sky_,"viewport"),viewport,SHADER_UNIFORM_VEC2);float jitter[]={float(e.jitterX),float(e.jitterY)};SetShaderValue(sky_,GetShaderLocation(sky_,"subpixelJitter"),jitter,SHADER_UNIFORM_VEC2);
}
void PlanetShaders::sky(){Shader s=safe_?safeSky_:sky_;if(!s.id)return;BeginShaderMode(s);DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),WHITE);EndShaderMode();}
void PlanetShaders::patch(Vec origin,Vec observer,double radius,double spacing){
 Shader s=ground();if(!s.id||s.id==rlGetShaderIdDefault())return;
 setVec(s,"patchOrigin",origin/radius);setVec(s,"patchRelative",(origin-observer)/radius);
 setVec(s,"detailOrigin",{materialPhase(origin.x),materialPhase(origin.y),materialPhase(origin.z)});setFloat(s,"invRadius",1/radius);setFloat(s,"waveGrid",spacing);
}
void PlanetShaders::colorPatch(const std::optional<std::array<float,4>>& uv){
 Shader s=ground();setFloat(s,"surfacePageOn",uv?1.:0.);if(uv)SetShaderValue(s,GetShaderLocation(s,"surfacePageTransform"),uv->data(),SHADER_UNIFORM_VEC4);
}
void PlanetShaders::heightPatch(const HeightTile& t,int slot){
 Shader s=ground();
 setVec(s,"cubeCenter",t.cubeCenter);setVec(s,"cubeU",t.axisU);setVec(s,"cubeV",t.axisV);
 setFloat(s,"centerRadius",t.centerRadius);setFloat(s,"centerHeight",t.centerHeight);setFloat(s,"centerWater",t.centerWater);setFloat(s,"tileSize",t.tile.size);setFloat(s,"oceanOn",t.ocean?1.:0.);
 float xy[]={float((slot%heightAtlasColumns)*heightSide),float((slot/heightAtlasColumns)*heightSide)};
 SetShaderValue(s,GetShaderLocation(s,"atlasOffset"),xy,SHADER_UNIFORM_VEC2);
}
}
