#include "atlas/body_gpu.hpp"
#include "atlas/solar.hpp"
#include "atlas/universe.hpp"
#include "atlas/light_uniforms.hpp"
#include "atlas/stellar_surface.hpp"
#include "atlas/orbital_relief.hpp"
#include "atlas/scientific_maps.hpp"
#include "atlas/atmosphere_lut.hpp"
#include "atlas/orbital_air.hpp"
#include <limits>
#include "rlgl.h"
#include <algorithm>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform sampler2D texture0,nightMap,cloudMap,orbitalAtlas,orbitalTable,reliefMap,atmosphereLut;
uniform int mapOn;
uniform vec3 fallbackColor;
uniform int atmosphereLutOn;
uniform int reliefOn;
uniform float reliefMin,reliefMax,rockRoughness;
uniform int orbitalOn,orbitalDepth,orbitalColumns;
uniform float orbitalBaseDepth;
uniform vec2 viewport;
uniform vec3 center,axisRight,axisUp,axisForward,sun;
uniform float spin,emissive,airHeight,airScale,airDensity,nightOn,cloudOn,ringOn;
uniform vec3 ringNormal;
uniform vec3 airTint;
uniform vec3 magneticAxis;
uniform float auroraStrength,auroraOval,auroraTime,auroraHeight;
uniform float solarFlux,lightGain;
uniform int bodyId,planetQuality,airSamples,cloudSamples;
uniform float weatherTime,sunAngularRadius,inspectionFill;
uniform vec3 extraDir[4],extraRgb[4];
uniform vec4 eclipseBlockers[4];
out vec4 finalColor;
const float PI=3.141592654;
vec2 uvMap(vec3 p){return vec2(.5-atan(p.z,p.x)/(2.*PI)+spin,.5-asin(clamp(p.y,-1.,1.))/PI);}
vec3 localVector(vec3 v){return axisRight*v.x+axisUp*v.y+axisForward*v.z;}
vec3 spinPoint(vec3 n){
 float a=spin*2.*PI,c=cos(a),s=sin(a);return vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
}
bool gasBody(){return bodyId==2||(bodyId>=5&&bodyId<=8);}
float hashP(vec3 p){
 uvec3 k=uvec3(ivec3(floor(p)));uint h=k.x*73856093u^k.y*19349663u^k.z*83492791u;
 h=(h^(h>>16u))*0x7feb352du;h=(h^(h>>15u))*0x846ca68bu;return float(h^(h>>16u))/4294967295.;
}
float noiseP(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*f*(f*(f*6.-15.)+10.);
 return mix(mix(mix(hashP(i),hashP(i+vec3(1,0,0)),f.x),mix(hashP(i+vec3(0,1,0)),hashP(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hashP(i+vec3(0,0,1)),hashP(i+vec3(1,0,1)),f.x),mix(hashP(i+vec3(0,1,1)),hashP(i+vec3(1,1,1)),f.x),f.y),f.z);
}
vec3 vortex(vec3 p,vec3 axis,float radius,float phase,float aspect){
 axis=normalize(axis);
 vec3 east=normalize(cross(vec3(0,1,0),axis)),north=cross(axis,east);
 vec2 uv=vec2(dot(p,east)/aspect,dot(p,north));
 float r=length(uv);
 if(dot(p,axis)<=0.||r>=radius)return p;
 float w=1.-smoothstep(.15*radius,radius,r);
 float a=w*w*(.55+.28*sin(phase));
 float c=cos(a),s=sin(a);
 vec2 v=vec2(c*uv.x-s*uv.y,s*uv.x+c*uv.y)*vec2(aspect,1.);
 return normalize(axis*sqrt(max(0.,1.-dot(v,v)))+east*v.x+north*v.y);
}
vec3 jetFlow(vec3 p){
 // Small latitude-dependent shear, bounded over long animation sessions.
 float lat=asin(clamp(p.y,-1.,1.));
 float a=.035*sin(lat*18.+weatherTime*.085)+.012*sin(lat*43.-weatherTime*.13);
 float c=cos(a),s=sin(a);
 p=vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
 if(planetQuality>0&&bodyId>=5){
  vec3 q=spinPoint(p);
  q=vortex(q,vec3(.90,-.35,.2),.12,weatherTime*.08,1.7);
  q=vortex(q,vec3(-.2,.48,.85),.09,-weatherTime*.11,1.3);
  float ca=cos(spin*2.*PI),sa=sin(spin*2.*PI);
  p=vec3(ca*q.x-sa*q.z,q.y,sa*q.x+ca*q.z);
 }
 return p;
}
vec3 mapPoint(vec3 p){
 if(ringOn>.5){
  vec3 x=normalize(cross(ringNormal,vec3(0,0,1))),z=cross(x,ringNormal);
  p=vec3(dot(p,x),dot(p,ringNormal),dot(p,z));
 }
 return gasBody()?jetFlow(p):p;
}
// Same face order and orientation as the CPU virtual color pages.
vec3 cubeUV(vec3 p){
 vec3 a=abs(p);vec2 uv;float face;
 if(a.x>=a.y&&a.x>=a.z){face=p.x>=0.?0.:1.;uv=vec2(p.x>=0.?-p.z:p.z,p.y)/max(a.x,1e-8);}
 else if(a.y>=a.z){face=p.y>=0.?2.:3.;uv=vec2(p.x,p.y>=0.?-p.z:p.z)/max(a.y,1e-8);}
 else{face=p.z>=0.?4.:5.;uv=vec2(p.z>=0.?p.x:-p.x,p.y)/max(a.z,1e-8);}
 return vec3(clamp(uv*.5+.5,vec2(0.),vec2(.99999994)),face);
}
vec3 orbitalLevel(vec3 cube,int level,vec3 base){
 int n=1<<level,maxSide=1<<orbitalDepth;
 ivec2 ij=ivec2(floor(cube.xy*float(n)));
 int row=int(cube.z)*(2*maxSide-1)+n-1+ij.y;
 ivec4 entry=ivec4(floor(texelFetch(orbitalTable,ivec2(ij.x,row),0)*255.+.5));
 if(entry.a==0||float(entry.b)<=orbitalBaseDepth)return base;
 vec2 local=fract(cube.xy*float(1<<entry.b));
 vec2 uv=(vec2(entry.xy)*130.+1.+local*128.)/(float(orbitalColumns)*130.);
 return textureLod(orbitalAtlas,uv,0.).rgb;
}
vec3 orbitalMaterial(vec3 p,vec3 base,float resolution){
 if(orbitalOn==0)return base;
 vec3 cube=cubeUV(p);
 // One cube-face spans roughly two normal-coordinate units. Continuous
 // adjacent-level blending reduces visible transitions during zoom.
 float lod=clamp(log2(max(1.,2.*resolution/128.)),0.,float(orbitalDepth));
 int lo=int(floor(lod)),hi=min(orbitalDepth,lo+1);
 return mix(orbitalLevel(cube,lo,base),orbitalLevel(cube,hi,base),fract(lod));
}
vec2 uvDelta(vec2 a,vec2 b){vec2 d=a-b;d.x-=floor(d.x+.5);return d;}
vec3 normalDelta(vec3 ray,vec3 n,vec3 dray,float t){
 return t*(dray-ray*dot(n,dray)/min(-1e-5,dot(n,ray)));
}
// DEM convention: north-up, east longitude 0..360 (same as ElevationGrid).
float heightAt(vec3 p,float lod){
 vec3 n=spinPoint(normalize(p));
 vec2 uv=vec2(atan(-n.z,n.x)/(2.*PI),.5-asin(clamp(n.y,-1.,1.))/PI);
 float halfY=.5/float(textureSize(reliefMap,0).y);
 uv.y=clamp(uv.y,halfY,1.-halfY);
 return textureLod(reliefMap,uv,lod).r;
}
float reliefField(vec3 q){
 return length(q)-1.-heightAt(localVector(q),0.);
}
// Intersect a bounded radial heightfield. Near and far are in radius units;
// use the closest-point form to avoid subtracting two distant coordinates.
bool reliefIntersection(vec3 ray,vec3 closest,float b,float impact2,out float hit){
 float outer=1.+reliefMax,inner=1.+reliefMin;
 float h=outer*outer-impact2;if(h<0.)return false;
 float a=max(-b,-sqrt(h)),z=sqrt(h);
 if(z<=a)return false;
 float innerH=inner*inner-impact2;
 if(innerH>=0.&&-sqrt(innerH)>a)z=min(z,-sqrt(innerH));
 float prev=a,prevF=reliefField(closest+ray*a);
 if(prevF<=0.){hit=b+a;return hit>0.;}
 int count=planetQuality==2?32:16;
 for(int k=1;k<=32;k++){
  if(k>count)break;
  float next=mix(a,z,float(k)/float(count));
  float value=reliefField(closest+ray*next);
  if(value<=0.){
   float lo=prev,hi=next;
   for(int j=0;j<8;j++){
    float mid=.5*(lo+hi);
    if(reliefField(closest+ray*mid)>0.)lo=mid;else hi=mid;
   }
   hit=b+.5*(lo+hi);return hit>0.;
  }
  prev=next;prevF=value;
 }
 return false;
}
vec3 reliefNormal(vec3 p,float resolution){
 vec3 east=normalize(cross(abs(p.y)>.95?vec3(1,0,0):vec3(0,1,0),p)),north=cross(p,east);
 float e=max(2.*PI/float(textureSize(reliefMap,0).x),1./max(1.,resolution));
 float lod=max(0.,log2(e*float(textureSize(reliefMap,0).x)/(2.*PI)));
 float gx=(heightAt(normalize(p+east*e),lod)-heightAt(normalize(p-east*e),lod))/(2.*e);
 float gy=(heightAt(normalize(p+north*e),lod)-heightAt(normalize(p-north*e),lod))/(2.*e);
 return normalize(p-east*gx-north*gy);
}
// Sample terrain along the actual light direction; a finite solar disk
// softens the transition at a ridge. Limited to local terrain, not full GI.
float reliefSun(vec3 p,float surfaceHeight,float resolution){
 float incidence=dot(p,sun);
 if(incidence<-.15)return 0.;
 if(incidence>.65)return 1.;
 float stepSize=max(2.*PI/float(textureSize(reliefMap,0).x),.75/max(1.,resolution));
 vec3 origin=p*(1.+surfaceHeight+stepSize*.12);
 float distance=stepSize,visibility=1.;
 int count=planetQuality==2?18:10;
 for(int i=0;i<18;i++){
  if(i>=count||distance>.24)break;
  vec3 q=origin+sun*distance;
  float altitude=length(q)-1.;
  float terrain=heightAt(q,0.);
  float clearance=altitude-terrain;
  float penumbra=max(stepSize*.12,distance*sunAngularRadius);
  visibility=min(visibility,smoothstep(-penumbra,penumbra,clearance));
  if(visibility<.002)break;
  distance*=1.38;
 }
 return visibility;
}
float detailWeight(float res,float f){return smoothstep(2.5,5.,res/f);}
vec3 noiseRotate(vec3 p){return mat3(.36,.48,-.80,-.80,.60,0.,.48,.64,.60)*p;}
float surfaceDetail(vec3 p,float resolution){
 float sum=0.,freq=48.;
 int levels=planetQuality==0?2:planetQuality==1?4:7;
 for(int k=0;k<7;k++){
  if(k>=levels)break;
  float weight=detailWeight(resolution,freq);if(weight<=0.)break;
  vec3 q=p*freq+vec3(float(bodyId)*7.3,float(k)*11.3,3.);
  p=noiseRotate(p);
  sum+=(noiseP(q)-.5)*weight*(.22/(1.+.22*float(k)));
  freq*=2.;
 }
 return sum;
}
float cloudCoverage(vec3 p,float resolution){
 // Advect the observation map gently; extra structure is synthetic, not weather data.
 float a=.012*sin(p.y*11.+weatherTime*.10)+mod(weatherTime*.0012,2.*PI);
 float c=cos(a),s=sin(a);vec3 q=vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);
 vec2 uv=uvMap(q);
 float lod=max(0.,log2(float(textureSize(cloudMap,0).x)/max(1.,resolution*5.)));
 float map=textureLod(cloudMap,uv,lod).r;
 float edge=smoothstep(.16,.36,map)*(1.-smoothstep(.68,.92,map));
 float detail=0.;
 if(edge>.001){
  // Cloud detail uses only three decorrelated scales, not the seven
  // ground octaves in every volume sample and shadow query.
  vec3 z=noiseRotate(spinPoint(q));float freq=72.;
  for(int j=0;j<3;j++){
   float weight=detailWeight(resolution,freq);if(weight<=0.)break;
   detail+=(noiseP(z*freq+vec3(17.,31.,float(j)*13.))-.5)*weight*(.17/(1.+float(j)));
   z=noiseRotate(z);freq*=2.;
  }
 }
 return smoothstep(.15,.80,map+detail*.23*edge);
}
const float CLOUD_BASE=1.00035,CLOUD_TOP=1.0028;
float cloudVertical(float altitude){
 return smoothstep(.00035,.00090,altitude)*(1.-smoothstep(.0017,.0028,altitude));
}
float cloudShadow(vec3 p,float resolution){
 float b=dot(p,sun);float h=b*b+1.0014*1.0014-dot(p,p);
 if(b<=0.||h<=0.)return 1.;
 vec3 at=normalize(p+sun*(-b+sqrt(h)));
 return exp(-cloudCoverage(at,resolution)*.85/max(.22,b));
}
vec3 srgbLinear(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));}
float discVisibility(float a,float b,float d){
 if(d>=a+b)return 1.;
 if(d<=abs(a-b))return b>=a?0.:1.-b*b/(a*a);
 float x=clamp((d*d+a*a-b*b)/(2.*d*a),-1.,1.);
 float y=clamp((d*d+b*b-a*a)/(2.*d*b),-1.,1.);
 float overlap=a*a*acos(x)+b*b*acos(y)-.5*sqrt(max(0.,(-d+a+b)*(d+a-b)*(d-a+b)*(d+a+b)));
 return clamp(1.-overlap/(PI*a*a),0.,1.);
}
float eclipseAt(vec3 p){
 float visibility=1.;
 for(int i=0;i<4;i++){
  vec4 blocker=eclipseBlockers[i];if(blocker.w<=0.)continue;
  vec3 q=blocker.xyz-p;float distance=length(q);
  if(dot(q,sun)<=0.||distance<=blocker.w)continue;
  vec3 axis=q/distance;
  float separation=atan(length(cross(axis,sun)),dot(axis,sun));
  visibility=min(visibility,discVisibility(max(sunAngularRadius,1e-5),asin(clamp(blocker.w/distance,0.,1.)),separation));
 }
 return visibility;
}
vec3 illumination(vec3 n,float shadow){
 vec3 l=vec3(solarFlux*max(0.,dot(n,sun))*shadow);
 for(int i=0;i<4;i++)l+=extraRgb[i]*max(0.,dot(n,extraDir[i]));
 return l;
}
// Finite solar disk: integrate the positive part of incidence over a disk
// using a smooth approximation, without leaking light deep into the night.
float solarIncidence(float mu){
 float a=max(sunAngularRadius,1e-5);
 if(mu>=a)return mu;
 if(mu<=-a)return 0.;
 float x=clamp(mu/a,-1.,1.),s=sqrt(max(0.,1.-x*x));
 // Mean positive incidence over a uniformly bright small solar disk.
 return max(0.,a*(x*(acos(-x)+x*s)+(2./3.)*s*s*s)/PI);
}
float lunarLambert(float mu0,float mu,float weight){
 return mix(mu0,2.*mu0/max(.015,mu0+max(mu,0.)),weight);
}
float surfaceScatteringWeight(){
 if(bodyId==4)return .58;
 if(bodyId==1||bodyId>=9)return .70;
 if(gasBody())return .25;
 return .12;
}
// Approximate atmospheric slant optical depth with finite spherical horizon.
float airMass(float mu){
 float H=max(airScale,1e-6);
 float c=max(mu,0.);
 return 2./max(.001,c+sqrt(c*c+2.*H));
}
vec3 extinctionColor(){
 if(bodyId==4)return vec3(.75,.95,1.20);
 if(bodyId==3)return vec3(.45,.80,1.45);
 return vec3(.85,1.,1.15);
}
float verticalTau(){return airDensity*sqrt(max(airScale,1e-6));}
vec3 opticalColumns(float altitude,float mu){
 float r=1.+max(0.,altitude),horizon=-sqrt(max(0.,1.-1./(r*r)));
 if(atmosphereLutOn==0){
  float column=exp(-max(0.,altitude)/max(airScale,1e-6))*airMass(mu-horizon);
  return vec3(column,column,1.-exp(-verticalTau()*exp(-max(0.,altitude)/max(airScale,1e-6))));
 }
 float x=sqrt(clamp((mu-horizon)/(1.-horizon),0.,1.));
 float y=clamp(altitude/max(airHeight,1e-6),0.,1.);
 vec2 size=vec2(textureSize(atmosphereLut,0));
 return textureLod(atmosphereLut,(vec2(x,y)*(size-1.)+.5)/size,0.).rgb;
}
vec3 solarTransmission(vec3 columns){
 return exp(-verticalTau()*(extinctionColor()*.85*columns.r+vec3(.15)*columns.g));
}
// Atmospheric twilight is bounded by the height of the sunlit tangent
// point. It is an irradiance approximation, not direct light below ground.
float twilightSky(float mu,float H,float thickness){
 if(H<=0.||thickness<=0.)return 0.;
 if(mu>=0.)return .42+.58*smoothstep(0.,.35,mu);
 float depression=1./sqrt(max(1e-6,1.-mu*mu))-1.;
 return .42*exp(-depression/max(H*.85,1e-6))*(1.-smoothstep(thickness*.65,thickness,depression));
}
float inspectionNight(float mu){return 1.-smoothstep(-.16,0.,mu);}
float cityNight(float mu){return 1.-smoothstep(-.18,-.035,mu);}
vec3 cityRadiance(float peak,float mu){
 // A photographic brightness composite, not calibrated radiometry.
 float level=pow(clamp((peak-.025)/.975,0.,1.),1.6);
 return vec3(1.,.79,.49)*(.12*level*cityNight(mu));
}
vec3 inspectionMaterial(vec3 material){
 // Lift very dark albedo gently without removing its spatial contrast.
 return mix(material,sqrt(max(material,vec3(0.))),.24)*vec3(.78,.89,1.);
}
// Integrate a small pixel footprint in addition to the solar disk. It prevents
// a one-pixel hard terminator from shimmering during camera motion.
float pixelSolarIncidence(float mu,float footprint){
 return .5*(solarIncidence(mu-.288675*footprint)+solarIncidence(mu+.288675*footprint));
}
vec3 surfaceLighting(vec3 p,vec3 n,vec3 viewDir,float shadow,float footprint){
 float geometric=dot(p,sun);
 float direct=pixelSolarIncidence(geometric,footprint);
 float shading=pixelSolarIncidence(dot(n,sun),footprint);
 float mu0=reliefOn==1?shading:min(shading,direct*2.);
 float mu=max(0.,dot(n,viewDir));
 float altitude=reliefOn==1?max(0.,heightAt(p,0.)):0.;
 vec3 transmission=airDensity>0.?solarTransmission(opticalColumns(altitude,geometric)):vec3(1.);
 vec3 result=vec3(solarFlux*shadow*lunarLambert(mu0,mu,surfaceScatteringWeight()))*transmission;
 // Diffuse sky irradiance fades through the actual optical horizon.
 float twilight=airDensity>0.?twilightSky(geometric,airScale,airHeight):0.;
 vec3 skyTint=mix(airTint,vec3(1.,.64,.35),.24*(1.-smoothstep(-.02,.12,geometric)));
 result+=solarFlux*skyTint*min(.12,verticalTau()*.8)*twilight*eclipseAt(p)*(.60+.40*shadow);
 for(int i=0;i<4;i++)result+=extraRgb[i]*max(0.,dot(n,extraDir[i]));
 return result;
}
// Low dielectric Fresnel for rough rock. Independent of display-only fill.
vec3 rockSpecular(vec3 n,vec3 viewDir,float shadow){
 float nl=max(0.,dot(n,sun)),nv=max(0.,dot(n,viewDir));
 if(nl<=0.||nv<=0.)return vec3(0.);
 vec3 halfVector=normalize(sun+viewDir+vec3(1e-7));
 float nh=max(0.,dot(n,halfVector)),vh=max(0.,dot(viewDir,halfVector));
 float a=rockRoughness*rockRoughness,a2=a*a;
 float den=nh*nh*(a2-1.)+1.;
 float D=a2/(PI*den*den);
 float k=(rockRoughness+1.)*(rockRoughness+1.)/8.;
 float G=nl/(nl*(1.-k)+k)*nv/(nv*(1.-k)+k);
 float F=.04+.96*pow(1.-vh,5.);
 return vec3(solarFlux*shadow*D*G*F/(4.*max(nv,.02)));
}
vec3 planetTone(vec3 c){
 c=max(c,vec3(0.));
 float y=dot(c,vec3(.2126,.7152,.0722));
 // Exponential shoulder with a linear dark toe. Scale RGB together to
 // preserve the hue of weak emission and the contrast of dark terrain.
 float mapped=1.-exp(-min(y,80.)*1.6);
 vec3 rgb=c*(y>1e-5?mapped/y:1.6);
 float peak=max(rgb.r,max(rgb.g,rgb.b));
 // Compress only out-of-gamut highlights toward the mapped luminance.
 if(peak>1.)rgb=mix(vec3(mapped),rgb,clamp((1.-mapped)/max(1e-6,peak-mapped),0.,1.));
 return clamp(rgb,0.,1.);
}
vec3 display(vec3 linear){
 vec3 c=planetTone(linear);
 return mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
}
// Emission per unit of planetary radius. Airglow is chemical/excitation
// emission, independent of the inspection fill and incident sunlight.
float emissionBand(float height,float center,float width){
 float x=(height-center)/width;
 return exp(-x*x);
}
vec3 upperEmission(int id,vec3 p,vec3 sunDir,vec3 axis,float oval,float activity,float time,float top){
 float r=length(p),alt=r-1.;
 if(top<=0.||alt<top*.15||alt>=top)return vec3(0.);
 vec3 n=p/r;
 float mu=dot(n,sunDir);
 float night=1.-smoothstep(-.19,.05,mu);
 float envelope=smoothstep(top*.15,top*.22,alt)*(1.-smoothstep(top*.85,top,alt));
 vec3 result=vec3(0.);
 if(id==3){
  // Green O I-like layer near 95 km, red upper layer near 240 km.
  float green=emissionBand(alt,.015,.003);
  float red=emissionBand(alt,.038,.010);
  result+=(vec3(.18,1.,.32)*green*.075+vec3(1.,.20,.12)*red*.012)*night;
 }
 if(activity>0.){
  float lat=acos(clamp(abs(dot(n,axis)),0.,1.));
  vec3 bx=normalize(cross(axis,abs(axis.z)>.95?vec3(1,0,0):vec3(0,0,1)));
  vec3 by=cross(axis,bx);
  float az=atan(dot(n,by),dot(n,bx));
  float t=alt/top;
  // Folded, vertically coherent curtains instead of a uniform oval.
  float fold=.022*sin(az*7.+time*.22)+.010*sin(az*19.-time*.31);
  float warped=lat-oval-fold-.016*(t-.35);
  float width=.020+.014*t;
  float arc=warped/width,arc2=(warped+.047)/.013;
  float core=exp(-arc*arc);
  float secondary=exp(-arc2*arc2)*.28;
  float curtain=.34+.36*pow(.5+.5*sin(az*31.+time*.85+2.*sin(az*9.-time*.19)),2.)
                    +.30*pow(.5+.5*sin(az*57.-time*.47),4.);
  vec3 green=vec3(.10,1.,.25)*emissionBand(t,.33,.15);
  vec3 red=vec3(1.,.12,.13)*emissionBand(t,.67,.20)*.35;
  vec3 blue=vec3(.20,.15,1.)*emissionBand(t,.24,.085)*.22;
  // Gas giant colors are illustrative visible-band proxies, not UV data.
  if(id!=3){green=vec3(.28,.62,1.)*emissionBand(t,.35,.19);red=vec3(.70,.20,.90)*emissionBand(t,.66,.20)*.45;}
  result+=(green+red+blue)*(core+secondary)*curtain*(.10+.90*night)*activity*.065/top;
 }
 return result*envelope;
}
void insertShellCuts(inout float cuts[10],int i,float b,float impact2,float radius,float lo,float hi){
 float h=radius*radius-impact2;
 if(h>0.){float r=sqrt(h);cuts[i]=clamp(b-r,lo,hi);cuts[i+1]=clamp(b+r,lo,hi);}
 else{cuts[i]=hi;cuts[i+1]=hi;}
}
void sortShellCuts(inout float cuts[10]){
 for(int i=1;i<10;i++){float x=cuts[i];int j=i-1;for(int k=0;k<9;k++){if(j<0||cuts[j]<=x)break;cuts[j+1]=cuts[j];j--;}cuts[j+1]=x;}
}
float ringOpacity(float r,float footprint){
 float km=r*58232.;
 if(km<74658.||km>140220.)return 0.;
 float bands=.85+.10*sin(km*.032)*(1.-smoothstep(.5,3.,footprint*58232.*.032))+.05*sin(km*.091)*(1.-smoothstep(.5,3.,footprint*58232.*.091));
 if(km<92000.)return .27*bands;
 if(km<117580.)return .89*bands;
 if(km<122170.)return .055*bands;
 if(km<136775.)return .66*bands;
 if(km>139900.)return .3*bands;
 return .02;
}
// Integrate atmosphere and cloud extinction in the same front-to-back order.
// Split at the cloud shell intersections so a thin layer is never missed by
// widely spaced atmospheric samples along a grazing ray.
vec3 cityAt(vec3 n,float lod){
 vec3 c=textureLod(nightMap,uvMap(n),lod).rgb;
 return cityRadiance(max(c.r,max(c.g,c.b)),dot(n,sun));
}
vec3 cityDiffuse(vec3 n,float altitude){
 if(nightOn<.5||dot(n,sun)>-.035)return vec3(0.);
 vec3 east=normalize(cross(abs(n.y)>.95?vec3(1,0,0):vec3(0,1,0),n)),north=cross(n,east);
 float spread=max(.001,altitude*1.6);
 float lod=max(0.,log2(float(textureSize(nightMap,0).x)*spread/(2.*PI)));
 vec3 c=cityAt(n,lod)*.40;
 c+=.15*(cityAt(normalize(n+east*spread),lod)+cityAt(normalize(n-east*spread),lod)+cityAt(normalize(n+north*spread),lod)+cityAt(normalize(n-north*spread),lod));
 return c;
}
void volumeSegment(vec3 ray,float lo,float hi,float resolution,bool cloudBand,inout vec3 light,inout float trans,inout vec3 emitted){
 if(hi<=lo||trans<.002)return;
 float midR=length(ray*(.5*(lo+hi))-center);
 bool upper=auroraHeight>0.&&midR>1.+auroraHeight*.15;
 int samples=cloudBand?cloudSamples:clamp(int(ceil(float(airSamples)*(hi-lo)/max(.001,airHeight*3.))),upper?min(12,airSamples):3,airSamples);
 float ds=(hi-lo)/float(max(samples,1));
 vec3 rayE=localVector(ray);
 float mu=dot(rayE,sun),g=.72;
 float rayleigh=.75*(1.+mu*mu);
 float mie=(1.-g*g)/pow(max(.025,1.+g*g-2.*g*mu),1.5);
 float cloudG=.68;
 float cloudPhase=(1.-cloudG*cloudG)/pow(max(.07,1.+cloudG*cloudG-2.*cloudG*mu),1.5);
 for(int i=0;i<24;i++){
  if(i>=samples||trans<.002)break;
  // Transform the relative vector, NOT the ray and center separately.
  vec3 q=localVector(ray*(lo+(float(i)+.5)*ds)-center);
  float r=length(q),alt=max(0.,r-1.);
  vec3 n=q/max(r,.001);
  vec3 emission=upperEmission(bodyId,q,sun,magneticAxis,auroraOval,auroraStrength,auroraTime,auroraHeight);
  if(r>=1.+airHeight&&!cloudBand){vec3 e=trans*emission*ds;light+=e;emitted+=e;continue;}
  float lightCos=dot(n,sun);
  float horizon=-sqrt(max(0.,1.-1./max(1.,r*r)));
  float diskX=clamp((lightCos-horizon)/max(sunAngularRadius,1e-5),-1.,1.);
  float lit=(acos(-diskX)+diskX*sqrt(max(0.,1.-diskX*diskX)))/PI*eclipseAt(q);
  float scale=max(airScale,1e-6);
  float dens=airDensity>0.&&r<1.+airHeight?exp(-alt/scale)/sqrt(scale):0.;
  float aerosol=exp(-alt/(scale*.45))/sqrt(scale);
  float airExt=dens*airDensity;
  vec3 columns=airDensity>0.?opticalColumns(alt,lightCos):vec3(0.);
  vec3 warm=solarTransmission(columns);
  vec3 airSource=airExt>0.? (airTint*rayleigh+vec3(.8,.71,.58)*mie*.075*aerosol/max(dens,1e-7))*warm*solarFlux*lit:vec3(0.);
  // Bounded second-order scattering approximation, proportional to
  // local optical depth and lit sky fraction; no constant night emission.
  if(airExt>0.&&planetQuality>0){
   float sky=twilightSky(lightCos-horizon,scale,airHeight)*eclipseAt(q);
   airSource+=airTint*solarFlux*sky*columns.b*.28;
  }
  float cloudExt=0.;vec3 cloudSource=vec3(0.);
  if(cloudBand&&cloudOn>.5){
   float mask=cloudCoverage(n,resolution);
   // Height-dependent local erosion forms independently animated cloud wisps.
   float fine=0.;
   if(planetQuality>0&&resolution>200.){
    vec3 advect=spinPoint(n)*160.+vec3(alt*2700.,weatherTime*.035,bodyId);
    fine=(noiseP(noiseRotate(advect))-.5)*detailWeight(resolution,160.)*smoothstep(.10,.45,mask)*(1.-smoothstep(.7,1.,mask));
   }
   float vertical=cloudVertical(alt);
   cloudExt=clamp(mask+fine*.12,0.,1.)*vertical*1050.;
   float above=clamp((CLOUD_TOP-r)/(CLOUD_TOP-CLOUD_BASE),0.,1.);
   float sunTrans=exp(-mask*above*1.1/max(.18,lightCos+.2));
   if(planetQuality==2&&lit>.001){
    // Sample the real curved solar path through the cloud layer.
    float bs=dot(q,sun),exitH=bs*bs+CLOUD_TOP*CLOUD_TOP-dot(q,q);
    float span=max(0.,-bs+sqrt(max(0.,exitH))),dsSun=span/3.;
    float optical=0.;
    for(int j=0;j<3;j++){
     vec3 cq=q+sun*((float(j)+.5)*dsSun);
     float cr=length(cq);
     optical+=cloudCoverage(cq/max(cr,.001),min(resolution,180.))*cloudVertical(cr-1.)*1050.*dsSun;
    }
    sunTrans=exp(-optical);
   }
   cloudSource=vec3(.90,.94,1.)*warm*solarFlux*(lit*(.22+.78*sunTrans)*(.65+.13*cloudPhase));
   // Physical reflected sources remain independent of inspection lighting.
   for(int j=0;j<4;j++)cloudSource+=extraRgb[j]*max(0.,dot(n,extraDir[j]))*.22;
   cloudSource+=solarFlux*airTint*min(.10,verticalTau()*.6)*twilightSky(lightCos,scale,airHeight)*eclipseAt(q)*.7;
   cloudSource+=vec3(.78,.89,1.)*inspectionFill*.75*inspectionNight(lightCos);
  }
  if(bodyId==3&&nightOn>.5&&lightCos<-.035&&alt<.008){
   vec3 city=cityDiffuse(n,alt);
   airSource+=city*.06*(1.-smoothstep(.003,.008,alt));
   cloudSource+=city*.22;
  }
  float extinction=airExt+cloudExt;
  float opacity=1.-exp(-extinction*ds);
  vec3 source=(airExt*airSource+cloudExt*cloudSource)/max(extinction,1e-7);
  vec3 e=trans*emission*(extinction*ds>.001?opacity/extinction:ds*(1.-.5*extinction*ds));
  light+=trans*opacity*source+e;emitted+=e;
  trans*=1.-opacity;
 }
}
void integrateWeather(vec3 ray,float b,float impact2,float solidLimit,float resolution,inout vec3 color,inout float alpha){
 float outer=max(1.+max(airHeight,auroraHeight),cloudOn>.5?CLOUD_TOP:1.);
 if(airDensity<=0.&&cloudOn<.5&&auroraHeight<=0.)return;
 float h=outer*outer-impact2;if(h<=0.)return;
 float lo=max(0.,b-sqrt(h)),hi=min(solidLimit,b+sqrt(h));
 if(hi<=lo)return;
 float cuts[10];cuts[0]=lo;cuts[9]=hi;
 insertShellCuts(cuts,1,b,impact2,cloudOn>.5?CLOUD_BASE:0.,lo,hi);
 insertShellCuts(cuts,3,b,impact2,cloudOn>.5?CLOUD_TOP:0.,lo,hi);
 insertShellCuts(cuts,5,b,impact2,1.+airHeight,lo,hi);
 insertShellCuts(cuts,7,b,impact2,1.+auroraHeight*.15,lo,hi);
 sortShellCuts(cuts);
 vec3 light=vec3(0.),emitted=vec3(0.);float trans=1.;
 for(int j=0;j<9;j++){
  float a=cuts[j],z=cuts[j+1];if(z<=a)continue;
  float r=length(ray*(.5*(a+z))-center);
  bool band=cloudOn>.5&&r>=CLOUD_BASE&&r<=CLOUD_TOP;
  volumeSegment(ray,a,z,resolution,band,light,trans,emitted);
 }
 float combined=1.-trans+alpha*trans;
 // Scalar-alpha compositor cannot express pure additive light. Reserve a
 // small coverage only for the accumulated emissive radiance.
 combined=max(combined,clamp(sqrt(max(0.,max(emitted.r,max(emitted.g,emitted.b))*lightGain)),0.,1.));
 color=(light+color*alpha*trans)/max(combined,1e-6);alpha=combined;
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 ray=normalize(vec3(uv*1.1547005,1.));
 float b=dot(ray,center);
 vec3 closest=ray*b-center;
 float impact2=dot(closest,closest),h=1.-impact2,outer=1.+airHeight,ha=outer*outer-impact2;
 float auroraOuter=1.+auroraHeight,hm=auroraOuter*auroraOuter-impact2;
 float hc=CLOUD_TOP*CLOUD_TOP-impact2;
 bool solid=h>=0.&&b-sqrt(max(0.,h))>0.;
 float t=solid?b-sqrt(max(0.,h)):1e8;
 if(reliefOn==1){solid=reliefIntersection(ray,closest,b,impact2,t);if(!solid)t=1e8;}
 bool airHit=airDensity>0.&&ha>=0.&&b+sqrt(max(0.,ha))>0.;
 bool cloudHit=cloudOn>.5&&hc>=0.&&b+sqrt(max(0.,hc))>0.;
 bool auroraHit=auroraHeight>0.&&hm>=0.&&b+sqrt(max(0.,hm))>0.;
 if(!solid&&!airHit&&!cloudHit&&!auroraHit&&ringOn<.5)discard;
 float focal=viewport.y/1.1547005;
 float resolution=focal/max(.001,length(center)-1.);
 vec3 color=vec3(0.);float alpha=0.;
 if(solid){
  vec3 n=normalize(closest+ray*(t-b)),p=localVector(n);
  vec3 texPoint=mapPoint(p);
  vec2 tex=uvMap(texPoint);
  float inv=ray.z/focal;
  vec3 dx=normalDelta(ray,n,(vec3(1,0,0)-ray*ray.x)*inv,t);
  vec3 dy=normalDelta(ray,n,(vec3(0,1,0)-ray*ray.y)*inv,t);
  resolution=1./max(1e-7,max(length(dx),length(dy)));
  vec2 du=uvDelta(uvMap(mapPoint(normalize(p+localVector(dx)))),tex);
  vec2 dv=uvDelta(uvMap(mapPoint(normalize(p+localVector(dy)))),tex);
  vec3 base=mapOn==1?textureGrad(texture0,tex,du,dv).rgb:fallbackColor;
  base=orbitalMaterial(spinPoint(texPoint),base,resolution);
  float solarFootprint=abs(dot(localVector(dx),sun))+abs(dot(localVector(dy),sun));
  float day=pixelSolarIncidence(dot(p,sun),solarFootprint),shadow=eclipseAt(p);
  if(ringOn>.5){float k=dot(sun,ringNormal);if(abs(k)>1e-5){float rs=-dot(p,ringNormal)/k;if(rs>0.)shadow*=pow(max(.01,1.-ringOpacity(length(p+sun*rs),1./max(resolution,1.))),1./max(.025,abs(k)));}}
  if(cloudOn>.5)shadow*=cloudShadow(p,resolution);
  vec3 material=srgbLinear(base);
  vec3 local=spinPoint(texPoint);
  // Blue/cyan ocean proxy: suppress synthetic land detail on water entirely.
  float water=bodyId==3?smoothstep(.018,.075,base.b-base.r)*smoothstep(-.025,.035,base.g-base.r)*(1.-smoothstep(.35,.65,base.r)):0.;
  float land=1.-water;
  float fine=land>.02?surfaceDetail(local,resolution):0.;
  float strength=gasBody()?.45:bodyId==3?.32:.75;
  material*=1.+fine*strength*land;
  vec3 normal=p;
  if(reliefOn==1){
   float terrainHeight=heightAt(p,0.);
   normal=reliefNormal(p,resolution);
   shadow*=reliefSun(p,terrainHeight,resolution);
  }
  if(!gasBody()&&bodyId!=0&&planetQuality>0&&land>.02){
   // Analytic local bump detail, no change to physical body radius or terrain.
   vec3 tangent=normalize(cross(abs(p.y)>.95?vec3(1,0,0):vec3(0,1,0),p));
   vec3 bitangent=cross(p,tangent);
   float e=max(.0005,1.5/max(resolution,1.));
   float gx=surfaceDetail(spinPoint(normalize(mapPoint(p+tangent*e))),resolution)-fine;
   float gy=surfaceDetail(spinPoint(normalize(mapPoint(p+bitangent*e))),resolution)-fine;
   normal=normalize(normal-(bodyId==3?.08:.20)*(gx*tangent+gy*bitangent)*land);
  }
  color=material*surfaceLighting(p,normal,-localVector(ray),shadow,solarFootprint);
  if(!gasBody()&&bodyId!=0&&planetQuality>0)color+=rockSpecular(normal,-localVector(ray),shadow)*(1.-water)*smoothstep(0.,max(sunAngularRadius,.002),day);
  // Inspection fill is a display aid, not incident radiation or thermal emission.
  // Controlled independently of distance-adapted exposure.
  color+=inspectionMaterial(material)*inspectionFill*inspectionNight(dot(p,sun));
  if(water>0.){
   vec3 viewDir=-localVector(ray),halfway=normalize(sun+viewDir+vec3(1e-6));
   float nv=max(0.,dot(p,viewDir)),nh=max(0.,dot(p,halfway));
   float phase=weatherTime*.65;
   vec3 tangent=normalize(cross(abs(p.y)>.95?vec3(1,0,0):vec3(0,1,0),p));
   vec3 side=cross(p,tangent);
   float wx=sin(dot(local,vec3(117.,41.,-93.))+phase)*detailWeight(resolution,120.);
   float wy=sin(dot(local,vec3(-227.,193.,73.))-phase*1.3)*detailWeight(resolution,260.);
   vec3 wn=normalize(p+.025*(wx*tangent+wy*side));
   nh=max(0.,dot(wn,halfway));nv=max(0.,dot(wn,viewDir));
   float fresnel=.0204+.9796*pow(1.-nv,5.);
   float rough=.10+.10*(1.-detailWeight(resolution,120.));
   float a2=rough*rough;float den=nh*nh*(a2-1.)+1.;
   float distribution=a2/max(.001,PI*den*den);
   color+=vec3(.85,.94,1.)*solarFlux*shadow*day*water*fresnel*min(distribution,8.)*.7;
  }
  if(nightOn>.5){vec3 city=textureGrad(nightMap,tex,du,dv).rgb;
   color+=cityRadiance(max(city.r,max(city.g,city.b)),dot(p,sun));
  }
  if(emissive>.5)color=pow(base,vec3(2.2))*4.*(.65+.35*sqrt(max(0.,-dot(ray,n))));
  alpha=1.;
 }
 if(airHit||cloudHit||auroraHit)integrateWeather(ray,b,impact2,t,resolution,color,alpha);
 if(ringOn>.5){
  vec3 rayE=axisRight*ray.x+axisUp*ray.y+axisForward*ray.z;
  vec3 centerE=axisRight*center.x+axisUp*center.y+axisForward*center.z;
  float k=dot(rayE,ringNormal);
  if(abs(k)>1e-6){
   float rt=dot(centerE,ringNormal)/k;
   if(rt>0.&&(!solid||rt<t)){
    vec3 rp=rayE*rt-centerE;
    float footprint=rt/(focal*max(.06,abs(k)));
    float op=ringOpacity(length(rp),footprint);
    float tau=-log(max(.01,1.-op));
    float ra=1.-exp(-tau/max(.025,abs(k)));
    float ps=dot(rp,sun),blocked=(ps<0.&&dot(rp,rp)-ps*ps<1.)?0.:1.;
    float radial=length(rp);
    float bands=.5+.5*sin(radial*340.)*(1.-smoothstep(.003,.012,footprint));
    float phase=.65+.35*pow(max(0.,dot(rayE,sun)),4.);
    vec3 ringColor=mix(vec3(.60,.54,.45),vec3(.87,.78,.62),bands)*solarFlux*blocked*eclipseAt(rp)*phase*(max(.025,abs(dot(sun,ringNormal)))*(1.-exp(-tau/max(.025,abs(dot(sun,ringNormal)))))/max(.001,tau));
    for(int i=0;i<4;i++)ringColor+=extraRgb[i]*abs(dot(extraDir[i],ringNormal))*.5;
    float combined=ra+alpha*(1.-ra);
    color=(ringColor*ra+color*alpha*(1.-ra))/max(combined,1e-6);alpha=combined;
   }
  }
 }
 if(alpha<.001)discard;
 // Optical shells may be translucent; every solid surface intersection is opaque.
 finalColor=vec4(display(color*lightGain),solid?1.:clamp(alpha,0.,1.));
}
)GLSL";
constexpr const char* names[]={"sun","mercury","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune","moon","io","europa","ganymede","callisto","enceladus"};

void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* name,double x){float v=float(x);SetShaderValue(s,GetShaderLocation(s,name),&v,SHADER_UNIFORM_FLOAT);}
}
void BodyGpu::prepareRelief(int id,double radiusM){
 if(reliefBody_==id)return;
 if(relief_.id)UnloadTexture(relief_);relief_={};reliefBody_=id;reliefMin_=reliefMax_=0.;
 relief_=loadOrbitalRelief(id,radiusM,reliefMin_,reliefMax_);
}
BodyGpu::~BodyGpu(){if(relief_.id)UnloadTexture(relief_);if(night_.id)UnloadTexture(night_);if(cloudMap_.id)UnloadTexture(cloudMap_);for(auto t:maps_)if(t.id)UnloadTexture(t);for(auto t:airLuts_)if(t.id)UnloadTexture(t);for(auto t:ultra_)if(t.id)UnloadTexture(t);if(shader_.id)UnloadShader(shader_);}
bool BodyGpu::draw(int id,Vec position,double radius,const Camera& cam,int w,int h,double jd,bool world){
 if(id<0||id>=int(maps_.size())||shaderFailed_||radius<=0)return false;
 Vec delta=position-cam.position,f=cam.forward(),r=cam.right(),u=cam.up();
 Vec c{delta.dot(r),delta.dot(u),delta.dot(f)};
 if(c.length()<=radius)return false;
 const auto air=atmosphere_?airProfiles[id]:OrbitalAir{};
 auto magnetic=planetMagnetosphere(id);
 double distanceAu=position.length()*(world?pcAu:1.);
 double wind=solarWindActivity(distanceAu,plasmaTime_,plasmaActivity_);
 double auroraStrength=atmosphere_&&aurora_?magnetic.strength*wind:0.;
 double auroraHeight=planetEmissionTop(id,atmosphere_,auroraStrength);
 bool useRelief=quality_>0&&(id==4||id==moonId)&&h/(2*std::tan(pi/6))*radius/std::max(radius,c.length()-radius)>100.;
 if(useRelief)prepareRelief(id,solarBodyRadius(id)*1000.);
 useRelief=useRelief&&relief_.id&&reliefBody_==id;
 auto bounds=bodyBounds(c,radius*(id==6?2.42:1+std::max({air.thickness,auroraHeight,id==3&&clouds_?earthCloudTop:0.,useRelief?reliefMax_:0.})),w,h);if(!bounds)return false;
 if(!attempted_[id]){
  attempted_[id]=true;
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/(std::string(names[id])+".jpg");
  if(std::filesystem::exists(path)){maps_[id]=LoadTexture(path.string().c_str());if(maps_[id].id){GenTextureMipmaps(&maps_[id]);SetTextureFilter(maps_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(maps_[id],TEXTURE_WRAP_REPEAT);rlTextureParameters(maps_[id].id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);SetTextureFilter(maps_[id],TEXTURE_FILTER_ANISOTROPIC_8X);TraceLog(LOG_INFO,"Planet map loaded: %s (%dx%d)",names[id],maps_[id].width,maps_[id].height);}}
  if(!maps_[id].id)TraceLog(LOG_WARNING,"Planet map missing: %s",names[id]);
 }
 auto t=maps_[id];
 auto baseData=std::filesystem::path(GetApplicationDirectory())/"data";
 auto data=scienceData(baseData,names[id]);
 if(ultraRoot_[id]!=data){if(ultra_[id].id)UnloadTexture(ultra_[id]);ultra_[id]={};ultraAttempted_[id]=false;ultraRoot_[id]=data;}
 // Prefer high-resolution maps for nearby planets only. Keep at most two
 // resident to bound memory, and preserve the ordinary map as fallback.
 double projected=h/(2*std::tan(pi/6))*radius/std::max(radius*.001,c.length()-radius);
 if(!t.id||planetUltraMap(projected,quality_)){
  if(!ultra_[id].id&&!ultraAttempted_[id]){
   ultraAttempted_[id]=true;
   for(const auto& path:planetMapCandidates(baseData,names[id],true)){
    if(path==baseData/"textures"/(std::string(names[id])+".jpg")||!std::filesystem::is_regular_file(path))continue;
    int count=0,victim=-1;
    for(int k=0;k<int(ultra_.size());++k)if(ultra_[k].id){++count;if(victim<0||ultraUsed_[k]<ultraUsed_[victim])victim=k;}
    if(count>=2&&victim>=0){UnloadTexture(ultra_[victim]);ultra_[victim]={};ultraAttempted_[victim]=false;}
    ultra_[id]=LoadTexture(path.string().c_str());
    if(ultra_[id].id){GenTextureMipmaps(&ultra_[id]);SetTextureFilter(ultra_[id],TEXTURE_FILTER_TRILINEAR);SetTextureWrap(ultra_[id],TEXTURE_WRAP_REPEAT);rlTextureParameters(ultra_[id].id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);SetTextureFilter(ultra_[id],TEXTURE_FILTER_ANISOTROPIC_8X);TraceLog(LOG_INFO,"Ultra planet map: %s (%dx%d)",names[id],ultra_[id].width,ultra_[id].height);break;}
   }
  }
  if(ultra_[id].id){t=ultra_[id];ultraUsed_[id]=++mapTick_;}
 }
 const bool mapped=t.id!=0;
 // An unavailable image must not make a whole planet vanish.
 if(!mapped)t={rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
 if(id==virtualBody_)activeMapWidth_=mapped?t.width:0;
 if(id==3&&!earthExtrasAttempted_){earthExtrasAttempted_=true;auto load=[](const char* name,bool grayscale){auto p=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/name;Texture2D t{};auto ultra=p.parent_path()/"ultra"/p.filename();auto upload=[&](const std::filesystem::path& path){Image image=LoadImage(path.string().c_str());if(!image.data)return Texture2D{};if(grayscale)ImageFormat(&image,PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);auto texture=LoadTextureFromImage(image);UnloadImage(image);return texture;};if(std::filesystem::exists(ultra))t=upload(ultra);if(!t.id&&std::filesystem::exists(p))t=upload(p);if(t.id){GenTextureMipmaps(&t);SetTextureFilter(t,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(t,TEXTURE_WRAP_REPEAT);rlTextureParameters(t.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);SetTextureFilter(t,TEXTURE_FILTER_ANISOTROPIC_8X);TraceLog(LOG_INFO,"Earth layer loaded: %s (%dx%d)",name,t.width,t.height);}return t;};night_=load("earth_nightmap.jpg",false);cloudMap_=load("earth_clouds.jpg",true);}
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};shaderFailed_=true;TraceLog(LOG_WARNING,"Globe shader unavailable; using body markers");return false;}}
 auto axis=[&](Vec p){return world?worldToEcliptic(p).unit():p.unit();};
 vec(shader_,"center",c/radius);vec(shader_,"axisRight",axis(r));vec(shader_,"axisUp",axis(u));vec(shader_,"axisForward",axis(f));vec(shader_,"sun",axis(position*-1));
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 vec(shader_,"magneticAxis",magnetic.axis);scalar(shader_,"auroraStrength",auroraStrength);
 scalar(shader_,"auroraOval",magnetic.oval);scalar(shader_,"auroraTime",plasmaTime_);scalar(shader_,"auroraHeight",auroraHeight);
 scalar(shader_,"airHeight",air.thickness);scalar(shader_,"airScale",air.scaleHeight);scalar(shader_,"airDensity",air.density);vec(shader_,"airTint",air.tint);
 static const std::vector<StellarEmitter> empty;
 auto lights=solarLighting(id,jd,reflected_,adapt_,emitters_?*emitters_:empty);
 // The old whole-body eclipse scalar is replaced by local disk overlap.
 // Select up to four possible occluders in double precision before upload.
 float blockers[16]{};std::vector<std::pair<double,int>> candidates;
 if(id>0){
  Vec here=solarBodyPosition(id,jd),light=(here*-1).unit();double bodyR=solarBodyRadius(id)/auKm;
  double sunDist=here.length(),sunAngle=std::asin(std::min(1.,695700./auKm/std::max(sunDist,.0047)));
  for(int j=1;j<=lastSolarBody;++j)if(j!=id){
   Vec q=solarBodyPosition(j,jd)-here;double along=q.dot(light),r=solarBodyRadius(j)/auKm;
   if(along<=0.||along>=sunDist)continue;
   double lateral=(q-light*along).length(),reach=bodyR*2.5+r+along*std::tan(sunAngle);
   if(lateral<=reach)candidates.push_back({lateral/std::max(reach,1e-15),j});
  }
  std::sort(candidates.begin(),candidates.end());
  for(std::size_t k=0;k<std::min<std::size_t>(4,candidates.size());++k){
   int j=candidates[k].second;Vec q=(solarBodyPosition(j,jd)-here)/bodyR;
   blockers[k*4]=float(q.x);blockers[k*4+1]=float(q.y);blockers[k*4+2]=float(q.z);blockers[k*4+3]=float(solarBodyRadius(j)/auKm/bodyR);
  }
  lights.visible=1.;
 }
 SetShaderValueV(shader_,GetShaderLocation(shader_,"eclipseBlockers[0]"),blockers,SHADER_UNIFORM_VEC4,4);
 setLightUniforms(shader_,lights,exposure_);
 auto integer=[&](const char* name,int value){SetShaderValue(shader_,GetShaderLocation(shader_,name),&value,SHADER_UNIFORM_INT);};
 integer("mapOn",mapped?1:0);
 unsigned rgb=id==0?0xffd05b:id<=8?planets[std::size_t(id-1)].rgb:0xb1b0ab;
 vec(shader_,"fallbackColor",Vec{double((rgb>>16)&255)/255.,double((rgb>>8)&255)/255.,double(rgb&255)/255.});
 integer("bodyId",id);integer("planetQuality",quality_);integer("airSamples",planetAtmosphereSamples(quality_));integer("cloudSamples",planetCloudSamples(quality_));
 scalar(shader_,"weatherTime",plasmaTime_);
 scalar(shader_,"sunAngularRadius",std::asin(std::min(1.,695700./auKm/std::max(distanceAu,.0047))));
 scalar(shader_,"inspectionFill",nightInspection_&&id!=0?lights.solar*planetInspectionLevel(id):0.);
 scalar(shader_,"spin",bodySpin(id,jd));scalar(shader_,"emissive",id==0?1:0);
 // Constant approximate Saturn pole in ecliptic coordinates (no IAU precession).
 vec(shader_,"ringNormal",Vec{std::sin(26.73*pi/180),std::cos(26.73*pi/180),0});
 scalar(shader_,"ringOn",id==6?1:0);
 scalar(shader_,"nightOn",id==3&&night_.id?1:0);
 scalar(shader_,"cloudOn",id==3&&clouds_&&cloudMap_.id?1:0);
 Texture2D table{},atlas{};
 if(mapped&&virtualColor_&&virtualBody_==id&&quality_>0&&id>0&&projected>100.){
  auto source=data/"surface-pages"/names[id];
  Vec observer=spinVector(axis(delta*-1)*(delta.length()/radius),bodySpin(id,jd));
  double focal=h/(2*std::tan(pi/6));
  auto wanted=orbitalColorTiles(observer,focal,quality_==2?96:42,7);
  orbitalColor_.prepareObserver(source,colorBudget_,observer,wanted);
  // A low-resolution package need not allocate an indirection table if its
  // highest level is already covered by the resident equirectangular map.
  double baseDepth=std::log2(std::max(1.,double(t.width)/512.));
  if(orbitalColor_.depth()>baseDepth){table=orbitalColor_.pageTable();atlas=orbitalColor_.texture();}
  scalar(shader_,"orbitalBaseDepth",baseDepth);
 }
 integer("reliefOn",useRelief?1:0);scalar(shader_,"reliefMin",reliefMin_);scalar(shader_,"reliefMax",reliefMax_);scalar(shader_,"rockRoughness",planetReliefRoughness(id));
 // raylib's default batch supports four additional texture slots. Avoid
 // exhausting them on Earth with night, cloud and two VT textures active.
 int extraCount=(table.id&&atlas.id?2:0)+(useRelief?1:0)+(id==3&&night_.id?1:0)+(id==3&&cloudMap_.id?1:0);
 bool useAirLut=air.density>0.&&quality_>0&&extraCount<4;
 if(useAirLut&&!airLutAttempted_[id]){
  airLutAttempted_[id]=true;
  auto pixels=makeAtmosphereLut(air.scaleHeight,air.thickness,air.density);
  Image image{pixels.data(),atmosphereLutWidth,atmosphereLutHeight,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
  airLuts_[id]=LoadTextureFromImage(image);
  if(airLuts_[id].id){SetTextureFilter(airLuts_[id],TEXTURE_FILTER_BILINEAR);SetTextureWrap(airLuts_[id],TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Atmospheric optical depth LUT: body %d",id);}
 }
 useAirLut=useAirLut&&airLuts_[id].id;
 integer("atmosphereLutOn",useAirLut?1:0);
 integer("orbitalOn",table.id&&atlas.id?1:0);
 if(table.id&&atlas.id){integer("orbitalDepth",orbitalColor_.depth());integer("orbitalColumns",orbitalColor_.columns());activeOrbitalPages_=orbitalColor_.cached();}
 BeginShaderMode(shader_);
 if(useRelief)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"reliefMap"),relief_);
 if(useAirLut)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"atmosphereLut"),airLuts_[id]);
 if(table.id&&atlas.id){
  SetShaderValueTexture(shader_,GetShaderLocation(shader_,"orbitalAtlas"),atlas);
  SetShaderValueTexture(shader_,GetShaderLocation(shader_,"orbitalTable"),table);
 }
 if(id==3&&night_.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"nightMap"),night_);
 if(id==3&&cloudMap_.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"cloudMap"),cloudMap_);
 DrawTexturePro(t,{0,0,float(t.width),float(t.height)},{float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},{0,0},0,WHITE);
 EndShaderMode();return true;
}
}
