#include "atlas/path_gpu.hpp"
#include "atlas/path_math.hpp"
#include "atlas/body_visual.hpp"
#include "atlas/orbital_relief.hpp"
#include "atlas/scientific_maps.hpp"
#include "atlas/orbital_air.hpp"
#include "atlas/stellar_surface.hpp"
#include "rlgl.h"
#include <algorithm>
#include <filesystem>
namespace ua {
namespace {
constexpr int N=lastSolarBody+1;
static_assert(N==15);
constexpr const char* maps[]={"sun","mercury","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune","moon","io","europa","ganymede","callisto","enceladus"};
constexpr const char* traceFS=R"GLSL(#version 330 core
uniform sampler2D texture0,bodyAtlas,orbitalAtlas,orbitalTable,reliefMap;
uniform int reliefBody;
uniform float reliefMin,reliefMax;
uniform int orbitalOn,orbitalDepth,orbitalColumns,orbitalBody;
uniform float orbitalBaseDepth;
uniform vec4 spheres[15];
uniform vec3 centerHigh[15],centerLow[15];
uniform vec4 starDirections[8];
uniform vec3 starFlux[8];
uniform float spins[15];
uniform vec4 airProfile[15]; // H, outer altitude, density, reserved
uniform vec3 airTint[15];
uniform vec4 magneticProfile[15];
uniform float auroraActivity[15],plasmaClock;
uniform int airQuality,cloudsOn,cityOn,nightInspectionOn;
uniform int eclipseMask[15],ringMask;
uniform float cloudPhase;
uniform vec3 forwardDir,rightDir,upDir;
uniform vec2 viewport;
uniform int sampleCount,maxBounces,reflectedOn,guideMode;
out vec4 finalColor;
const float PI=3.141592653589793;
const vec3 SUN=vec3(1.,.96,.90)*14722.;
uint state;
float rnd(){state=state*747796405u+2891336453u;uint w=((state>>((state>>28u)+4u))^state)*277803737u;w=(w>>22u)^w;return float(w>>8u)/16777216.;}
// Primary origins are subtracted on the CPU in double precision.
// Secondary rays use split heliocentric coordinates independent of camera
// distance. Subtract high and low parts separately before adding local offset.
vec3 bodyDelta(int id,int anchor){
 return (centerHigh[id]-centerHigh[anchor])+(centerLow[id]-centerLow[anchor]);
}
vec3 relativeCenter(int id,int anchor,vec3 offset){
 if(anchor<0)return spheres[id].xyz-offset;
 return (centerHigh[id]-centerHigh[anchor])+((centerLow[id]-centerLow[anchor])-offset);
}
float heightAt(vec3 p,float lod){
 vec3 n=normalize(p);float a=spins[reliefBody]*2.*PI,c=cos(a),s=sin(a);
 n=vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
 vec2 uv=vec2(atan(-n.z,n.x)/(2.*PI),.5-asin(clamp(n.y,-1.,1.))/PI);
 float halfY=.5/float(textureSize(reliefMap,0).y);
 uv.y=clamp(uv.y,halfY,1.-halfY);
 return textureLod(reliefMap,uv,lod).r;
}
float reliefField(vec3 p){return length(p)-1.-heightAt(p,0.);}
bool displacedHit(vec3 d,vec3 p,float b,out float t,out vec3 surface){
 float impact2=dot(p,p),outer=1.+reliefMax,inner=1.+reliefMin;
 float h=outer*outer-impact2;if(h<0.)return false;
 float a=max(-b+1e-5,-sqrt(h)),z=sqrt(h);
 float ih=inner*inner-impact2;
 if(ih>=0.&&-sqrt(ih)>a)z=min(z,-sqrt(ih));
 if(z<=a)return false;
 float prev=a;
 if(reliefField(d*a-p)<=0.){surface=d*a-p;t=b+a;return true;}
 for(int i=1;i<=32;i++){
  float next=mix(a,z,float(i)/32.);
  if(reliefField(d*next-p)<=0.){
   float lo=prev,hi=next;
   for(int j=0;j<8;j++){float mid=.5*(lo+hi);if(reliefField(d*mid-p)>0.)lo=mid;else hi=mid;}
   float m=.5*(lo+hi);surface=d*m-p;t=b+m;return t>1e-5;
  }
  prev=next;
 }
 return false;
}
vec3 displacedNormal(vec3 p,float resolution){
 vec3 east=normalize(cross(abs(p.y)>.95?vec3(1,0,0):vec3(0,1,0),p)),north=cross(p,east);
 float e=max(2.*PI/float(textureSize(reliefMap,0).x),1./max(1.,resolution));
 float lod=max(0.,log2(e*float(textureSize(reliefMap,0).x)/(2.*PI)));
 float gx=(heightAt(normalize(p+east*e),lod)-heightAt(normalize(p-east*e),lod))/(2.*e);
 float gy=(heightAt(normalize(p+north*e),lod)-heightAt(normalize(p-north*e),lod))/(2.*e);
 return normalize(p-east*gx-north*gy);
}
// Local self-occlusion must be explicit because intersectScene excludes
// the anchor body. Trace the sampled solar direction, not a fixed shadow.
bool terrainClear(int id,vec3 origin,vec3 direction){
 if(id!=reliefBody)return dot(normalize(origin),direction)>=0.;
 vec3 p=origin/spheres[id].w;
 float b=dot(p,direction);
 float h=b*b+(1.+reliefMax)*(1.+reliefMax)-dot(p,p);
 if(h<=0.)return true;
 float end=-b+sqrt(h);
 float stepSize=2.*PI/float(textureSize(reliefMap,0).x)*.35;
 float t=stepSize;
 for(int k=0;k<32;k++){
  if(t>=end)break;
  if(reliefField(p+direction*t)<0.)return false;
  t+=max(stepSize,t*.22);
 }
 // A ray directed into the guaranteed solid interior cannot escape.
 float inner=1.+reliefMin;
 return b>=0.||dot(p,p)-b*b>=inner*inner;
}
struct Hit{int id;float t;vec3 n;float radial;};
Hit intersectScene(int anchor,vec3 offset,vec3 d){
 Hit hit=Hit(-1,1e30,vec3(0.),1.);
 for(int i=0;i<15;i++){
  if(i==anchor)continue;
  float r=spheres[i].w;
  vec3 q=relativeCenter(i,anchor,offset)/r;
  float b=dot(q,d);
  if(b<0.)continue;
  vec3 p=q-b*d;
  if(i==reliefBody){
   float t;vec3 surface;
   if(displacedHit(d,p,b,t,surface)&&t*r<hit.t)hit=Hit(i,t*r,normalize(surface),length(surface));
   continue;
  }
  float h=1.-dot(p,p);
  if(h<0.)continue;
  float root=sqrt(h),signRoot=-root,t=b-root;
  if(t<=1e-5){signRoot=root;t=b+root;}
  if(t<=1e-5||t*r>=hit.t)continue;
  hit=Hit(i,t*r,normalize(d*signRoot-p),1.);
 }
 return hit;
}
vec3 basis(vec3 n){return normalize(cross(abs(n.y)<.9?vec3(0,1,0):vec3(1,0,0),n));}
vec3 directionAround(vec3 n,float s,float c,float phi){vec3 u=basis(n);return normalize(n*c+s*(u*cos(phi)+cross(n,u)*sin(phi)));}
vec3 cosineSample(vec3 n){float a=rnd();return directionAround(n,sqrt(a),sqrt(1.-a),2.*PI*rnd());}
float solidAngle(float radius,vec3 delta){
 float d=length(delta);if(d<=radius)return 0.;
 float s=radius/d,s2=s*s;return 2.*PI*s2/(1.+sqrt(max(0.,1.-s2)));
}
vec3 coneSample(vec3 delta,float omega){
 float m=rnd()*omega/(2.*PI);
 return directionAround(normalize(delta),sqrt(max(0.,m*(2.-m))),1.-m,2.*PI*rnd());
}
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
const vec3 RING_NORMAL=vec3(.4498,.89313,0.);
const float RING_INNER=74658./58232.,RING_OUTER=140220./58232.;
// A finite optical slab (roughly 116 m full thickness at Saturn).
const float RING_HALF_HEIGHT=.000001;
float ringTau(float r,float footprint){
 float km=r*58232.;
 if(km<74658.||km>140220.)return 0.;
 float op=km<92000.?.27:km<117580.?.89:km<122170.?.055:km<136775.?.66:km>139900.?.30:.02;
 float bands=.85+.10*sin(km*.032)*(1.-smoothstep(.5,3.,footprint*58232.*.032))+.05*sin(km*.091)*(1.-smoothstep(.5,3.,footprint*58232.*.091));
 return -log(max(.02,1.-op*bands));
}
// Clip a ray against a cylinder in the ring plane.
bool cylinderInterval(vec3 p,vec3 d,float radius,out float lo,out float hi){
 float dd=dot(d,d);
 if(dd<1e-12){lo=-1e30;hi=1e30;return dot(p,p)<=radius*radius;}
 float b=-dot(p,d)/dd;vec3 closest=p+d*b;
 float h=(radius*radius-dot(closest,closest))/dd;
 if(h<0.)return false;
 lo=b-sqrt(h);hi=b+sqrt(h);return true;
}
// Two radial intervals after removing the inner hole. This also handles a
// ray inside the slab and almost parallel to the ring plane.
vec4 ringIntervals(vec3 p,vec3 direction,float limit){
 float z=dot(p,RING_NORMAL),k=dot(direction,RING_NORMAL);
 float lo=0.,hi=limit;
 if(abs(k)<1e-9){if(abs(z)>RING_HALF_HEIGHT)return vec4(0.);}
 else{
  float a=(-RING_HALF_HEIGHT-z)/k,b=(RING_HALF_HEIGHT-z)/k;
  lo=max(lo,min(a,b));hi=min(hi,max(a,b));
 }
 if(hi<=lo)return vec4(0.);
 vec3 rp=p-RING_NORMAL*z,rd=direction-RING_NORMAL*k;
 float a,b;
 if(!cylinderInterval(rp,rd,RING_OUTER,a,b))return vec4(0.);
 lo=max(lo,a);hi=min(hi,b);
 if(hi<=lo)return vec4(0.);
 if(cylinderInterval(rp,rd,RING_INNER,a,b)){
  float cut0=clamp(a,lo,hi),cut1=clamp(b,cut0,hi);
  if(cut1>cut0)return vec4(lo,cut0,cut1,hi);
 }
 return vec4(lo,hi,0.,0.);
}
float ringTransmission(vec3 p,vec3 direction){
 vec4 cuts=ringIntervals(p,direction,1e8);
 float optical=0.;
 for(int j=0;j<2;j++){
  float lo=cuts[j*2],hi=cuts[j*2+1];if(hi<=lo)continue;
  float ds=(hi-lo)/6.;
  for(int i=0;i<6;i++)optical+=ringTau(length(p+direction*(lo+(float(i)+.5)*ds)),ds)*ds/(2.*RING_HALF_HEIGHT);
  if(optical>18.)return 0.;
 }
 return exp(-optical);
}
float saturnShadow(int id,vec3 p,vec3 light){
 if((ringMask&(1<<id))==0)return 1.;
 vec3 q=(bodyDelta(id,6)+p*spheres[id].w)/spheres[6].w;
 return ringTransmission(q,light);
}
// A sampled finite solar disk also produces moving eclipse umbra/penumbra
// in the participating medium, not just on the opaque surface.
float solidSolarClear(int id,vec3 p,vec3 direction){
 vec3 origin=p*spheres[id].w;
 float sunDistance=length(relativeCenter(0,id,origin));
 for(int j=1;j<15;j++){
  if((eclipseMask[id]&(1<<j))==0)continue;
  vec3 q=relativeCenter(j,id,origin)/spheres[j].w;
  float b=dot(q,direction);
  if(b<=0.||b*spheres[j].w>=sunDistance)continue;
  vec3 v=q-b*direction;
  if(dot(v,v)<1.)return 0.;
 }
 return 1.;
}
float solarClear(int id,vec3 p,vec3 direction){return solidSolarClear(id,p,direction)*saturnShadow(id,p,direction);}
const float CLOUD_BASE=1.00035,CLOUD_TOP=1.0028;
float cloudDensity(int id,vec3 p){
 if(id!=3||cloudsOn==0)return 0.;
 float r=length(p);
 if(r<CLOUD_BASE||r>CLOUD_TOP)return 0.;
 vec3 n=p/r;
 float lon=fract(.5-atan(n.z,n.x)/(2.*PI)+spins[3]+cloudPhase);
 vec2 uv=vec2(lon,.5-asin(clamp(n.y,-1.,1.))/PI);
 vec2 local=clamp(uv,vec2(.5/1024.,.5/512.),vec2(1.-.5/1024.,1.-.5/512.));
 float map=textureLod(bodyAtlas,(vec2(3.)+local)/4.,0.).r;
 float erosion=.10*sin(dot(n,vec3(73.,59.,-83.))+r*3000.+cloudPhase*2.*PI)*sin(dot(n,vec3(-97.,41.,61.)));
 float vertical=smoothstep(.00035,.00090,r-1.)*(1.-smoothstep(.0017,.0028,r-1.));
 return 1050.*vertical*smoothstep(.12,.78,map+erosion);
}
// Two disjoint forward cloud segments, clipped to a finite ray interval.
// A ray missing the inner sphere keeps the whole outer chord.
vec4 cloudIntervals(int id,vec3 p,vec3 direction,float limit){
 if(id!=3||cloudsOn==0||limit<=0.)return vec4(0.);
 float b=dot(p,direction),r2=dot(p,p),h=b*b+CLOUD_TOP*CLOUD_TOP-r2;
 if(h<=0.)return vec4(0.);
 float lo=max(0.,-b-sqrt(h)),hi=min(limit,-b+sqrt(h));
 if(hi<=lo)return vec4(0.);
 float inner=b*b+CLOUD_BASE*CLOUD_BASE-r2;
 if(inner>0.){
  float a=clamp(-b-sqrt(inner),lo,hi),z=clamp(-b+sqrt(inner),a,hi);
  if(z>a)return vec4(lo,a,z,hi);
 }
 return vec4(lo,hi,0.,0.);
}
float cloudOpticalSegment(int id,vec3 p,vec3 direction,float limit){
 vec4 cuts=cloudIntervals(id,p,direction,limit);
 float tau=0.;
 for(int j=0;j<2;j++){
  float a=cuts[j*2],z=cuts[j*2+1];if(z<=a)continue;
  int count=airQuality>=2?6:3;
  float ds=(z-a)/float(count);
  for(int k=0;k<6;k++){
   if(k>=count)break;
   tau+=cloudDensity(id,p+direction*(a+(float(k)+.5)*ds))*ds;
  }
 }
 return tau;
}
float cloudOptical(int id,vec3 p,vec3 direction){
 return cloudOpticalSegment(id,p,direction,1e8);
}
// Radius-normalized optical coefficients; match the raster profile scale.
vec3 airExtinction(int id){
 if(id==3)return vec3(.45,.80,1.45);
 if(id==4)return vec3(.75,.95,1.20);
 return vec3(.85,1.,1.15);
}
vec3 airCoefficients(int id,float alt,out vec3 molecular,out vec3 aerosol){
 vec4 a=airProfile[id];
 if(alt>=a.y||a.z<=0.){molecular=aerosol=vec3(0.);return vec3(0.);}
 float H=max(a.x,1e-6),tau=a.z*sqrt(H);
 molecular=airExtinction(id)*(.85*tau/H)*exp(-max(0.,alt)/H);
 aerosol=vec3(.15*tau/(.45*H)*exp(-max(0.,alt)/(.45*H)));
 return molecular+aerosol;
}
// Integrate the curved outward light path. Shadowing by solid bodies is
// handled separately; this routine never introduces illumination at night.
vec3 lightTransmission(int id,vec3 p,vec3 direction){
 vec4 a=airProfile[id];
 if(a.z<=0.)return vec3(1.);
 float r=length(p),outer=1.+a.y;
 if(r>=outer)return vec3(1.);
 // At low quality use the analytic exponential column for near-vertical rays.
 float mu=dot(p,direction)/max(r,1e-6);
 if(airQuality==0&&mu>.65){
  float H=max(a.x,1e-6),alt=max(0.,r-1.),tau=a.z*sqrt(H);
  float column=max(0.,exp(-alt/H)-exp(-a.y/H))/mu;
  float aerosol=max(0.,exp(-alt/(.45*H))-exp(-a.y/(.45*H)))/mu;
  return exp(-tau*(airExtinction(id)*.85*column+vec3(.15*aerosol))-vec3(cloudOptical(id,p,direction)));
 }
 float b=dot(p,direction);
 float h=b*b+outer*outer-r*r;
 float len=max(0.,-b+sqrt(max(0.,h)));
 vec3 optical=vec3(0.);
 int steps=airQuality>=2?12:6;
 for(int k=0;k<12;k++){
  if(k>=steps)break;
  // Quadratically distribute samples toward the starting point.
  float u=float(k)/float(steps),v=float(k+1)/float(steps);
  float lo=len*u*u,hi=len*v*v;
  float alt=length(p+direction*(.5*(lo+hi)))-1.;
  vec3 mol,aer;
  optical+=airCoefficients(id,alt,mol,aer)*(hi-lo);
 }
 return exp(-optical-vec3(cloudOptical(id,p,direction)));
}
float sunVisibility(vec3 p,vec3 direction,float angularRadius){
 float r=max(1.,length(p));
 float horizon=-sqrt(max(0.,1.-1./(r*r)));
 float mu=dot(normalize(p),direction);
 return smoothstep(horizon-max(1e-5,angularRadius),horizon+max(1e-5,angularRadius),mu);
}
float hgPhase(float mu,float g){
 return (1.-g*g)/(4.*PI*pow(max(1e-5,1.+g*g-2.*g*clamp(mu,-1.,1.)),1.5));
}
float hgCosine(float u,float g){
 float ratio=(1.-g*g)/(1.-g+2.*g*u);
 return clamp((1.+g*g-ratio*ratio)/(2.*g),-1.,1.);
}
// Differential scattering coefficient in inverse-radius per steradian.
vec3 scatteringSource(int id,vec3 p,float mu){
 vec3 mol,aer;airCoefficients(id,length(p)-1.,mol,aer);
 float rayleigh=3./(16.*PI)*(1.+mu*mu);
 float cloud=cloudDensity(id,p);
 return mol*clamp(airTint[id],vec3(0.),vec3(1.))*rayleigh+aer*.8*hgPhase(mu,.72)
       +vec3(cloud*.94*(.65*hgPhase(mu,.80)+.35/(4.*PI)));
}
// Mixture distance proposal: half the samples target cloud intervals when
// present, the other half cover the entire segment. Evaluate the full PDF.
float mediumDistance(int id,vec3 p,vec3 dir,float span,out float pdf){
 vec4 cuts=cloudIntervals(id,p,dir,span);
 float a=max(0.,cuts.y-cuts.x),b=max(0.,cuts.w-cuts.z),total=a+b;
 float chance=total>1e-8?.5:0.;
 float distance;
 if(chance>0.&&rnd()<chance){
  float t=rnd()*total;
  distance=t<a?cuts.x+t:cuts.z+(t-a);
 }else distance=span*rnd();
 bool inCloud=(a>0.&&distance>=cuts.x&&distance<cuts.y)||(b>0.&&distance>=cuts.z&&distance<cuts.w);
 pdf=(1.-chance)/span+(inCloud?chance/max(total,1e-8):0.);
 return distance;
}
// Higher scattering orders of the same medium (including clouds). The
// angular mixture samples isotropic and forward-peaked scattering. Each
// segment uses a separate cloud integral to avoid skipping the thin layer.
vec3 multipleAir(int id,vec3 start,vec3 outDir,vec3 sunCenter,float sunRadius){
 vec3 p=start,result=vec3(0.),weight=vec3(1.);
 float outer=1.+airProfile[id].y;
 int maxOrder=airQuality>=2?7:2;
 for(int order=0;order<7;order++){
  if(order>=maxOrder)break;
  float g=.72;
  float mu=rnd()<.5?2.*rnd()-1.:hgCosine(rnd(),g);
  vec3 dir=directionAround(outDir,sqrt(max(0.,1.-mu*mu)),mu,2.*PI*rnd());
  float dirPdf=.5/(4.*PI)+.5*hgPhase(mu,g);
  float b=dot(p,dir),r2=dot(p,p);
  float span=max(0.,-b+sqrt(max(0.,b*b+outer*outer-r2)));
  float ground=b*b+1.-r2;
  if(b<0.&&ground>0.)span=min(span,max(0.,-b-sqrt(ground)));
  if(span<=1e-8)break;
  float distancePdf;
  float distance=mediumDistance(id,p,dir,span,distancePdf);
  vec3 optical=vec3(0.);
  for(int k=0;k<6;k++){
   vec3 q=p+dir*((float(k)+.5)*distance/6.);
   vec3 rm,ra;
   optical+=airCoefficients(id,length(q)-1.,rm,ra)*(distance/6.);
  }
  optical+=vec3(cloudOpticalSegment(id,p,dir,distance));
  weight*=exp(-optical)*scatteringSource(id,p,mu)/max(1e-12,dirPdf*distancePdf);
  p+=dir*distance;outDir=dir;
  vec3 toSun=sunCenter-p;
  float omega=solidAngle(sunRadius,toSun);
  if(omega>0.){
   vec3 light=coneSample(toSun,omega);
   float radius=max(1.,length(p)),horizon=-sqrt(max(0.,1.-1./(radius*radius)));
   float visible=dot(normalize(p),light)>horizon?solarClear(id,p,light):0.;
   if(visible>0.)result+=weight*SUN*omega*visible*lightTransmission(id,p,light)*scatteringSource(id,p,dot(dir,light));
  }
  // Roulette limits expected work after the second extra interaction.
  // Its survival correction retains the weight of the finite-order estimator.
  if(order>=1){
   float survive=clamp(max(weight.r,max(weight.g,weight.b)),.05,.90);
   if(rnd()>survive)break;
   weight/=survive;
  }
 }
 return result;
}
// One nearest visible atmosphere on the primary ray, clipped by the first
// opaque hit. Use closest-point coordinates for limb precision.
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
float inspectionLevel(int id){return id==3?.045:id==4?.034:id>=2&&id<=8?.032:.018;}
float cityPeak(vec3 n){
 vec2 uv=vec2(fract(.5-atan(n.z,n.x)/(2.*PI)+spins[3]),.5-asin(clamp(n.y,-1.,1.))/PI);
 vec2 local=clamp(uv,vec2(.5/1024.,.5/512.),vec2(1.-.5/1024.,1.-.5/512.));
 return textureLod(bodyAtlas,(vec2(3.)+local)/4.,0.).g;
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
vec3 cityDiffuse(vec3 n,float altitude,vec3 sunDir){
 if(cityOn==0||dot(n,sunDir)>-.015)return vec3(0.);
 vec3 east=normalize(cross(abs(n.y)>.95?vec3(1,0,0):vec3(0,1,0),n)),north=cross(n,east);
 float spread=max(.001,altitude*1.6);
 vec3 result=cityRadiance(cityPeak(n),dot(n,sunDir))*.40;
 vec3 q=normalize(n+east*spread);result+=cityRadiance(cityPeak(q),dot(q,sunDir))*.15;
 q=normalize(n-east*spread);result+=cityRadiance(cityPeak(q),dot(q,sunDir))*.15;
 q=normalize(n+north*spread);result+=cityRadiance(cityPeak(q),dot(q,sunDir))*.15;
 q=normalize(n-north*spread);result+=cityRadiance(cityPeak(q),dot(q,sunDir))*.15;
 return result;
}
void primaryAir(vec3 ray,Hit solid,inout vec3 radiance,inout float coverage){
 int id=-1;float best=1e30,begin=0.,end=0.,b=0.;vec3 perp=vec3(0.);
 for(int i=1;i<15;i++){
  vec4 a=airProfile[i];if(a.z<=0.)continue;
  float r=spheres[i].w;
  vec3 q=spheres[i].xyz/r;
  float center=dot(q,ray);
  vec3 p=q-center*ray;
  float outer=1.+max(a.y,a.w);
  float h=outer*outer-dot(p,p);
  if(h<=0.)continue;
  float root=sqrt(h),lo=max(-center,-root),hi=min(root,solid.t/r-center);
  if(hi<=lo||(center+lo)*r>=best)continue;
  best=(center+lo)*r;id=i;begin=lo;end=hi;b=center;perp=p;
 }
 if(id<0)return;
 float radius=spheres[id].w;
 vec3 sunCenter=bodyDelta(0,id)/radius;
 vec3 trans=vec3(1.),scatter=vec3(0.),emitted=vec3(0.);
 int steps=airQuality>=2?24:12;
 // Split at cloud boundaries so thin clouds cannot fall between air samples.
 float cuts[10];cuts[0]=begin;cuts[9]=end;
 float impact2=dot(perp,perp);
 insertShellCuts(cuts,1,0.,impact2,id==3&&cloudsOn!=0?CLOUD_BASE:0.,begin,end);
 insertShellCuts(cuts,3,0.,impact2,id==3&&cloudsOn!=0?CLOUD_TOP:0.,begin,end);
 insertShellCuts(cuts,5,0.,impact2,1.+airProfile[id].y,begin,end);
 insertShellCuts(cuts,7,0.,impact2,1.+airProfile[id].w*.15,begin,end);
 sortShellCuts(cuts);
 float scatterRoot=sqrt(max(0.,(1.+airProfile[id].y)*(1.+airProfile[id].y)-impact2));
 float scatterBegin=max(begin,-scatterRoot),scatterEnd=min(end,scatterRoot);
 float scatterLength=max(0.,scatterEnd-scatterBegin);
 float multiPosition=mix(scatterBegin,scatterEnd,rnd());
 for(int j=0;j<9;j++){
 float lo=cuts[j],hi=cuts[j+1];if(hi<=lo)continue;
 float midRadius=length(ray*(.5*(lo+hi))-perp);
 bool cloudBand=id==3&&cloudsOn!=0&&midRadius>=CLOUD_BASE&&midRadius<=CLOUD_TOP;
 bool upper=airProfile[id].w>0.&&midRadius>=1.+airProfile[id].w*.15;
 int count=clamp(int(ceil(float(steps)*(hi-lo)/max(end-begin,1e-8))),upper?min(12,steps):3,steps);
 if(cloudBand)count=clamp(count,airQuality>=2?8:4,airQuality>=2?16:8);
 float ds=(hi-lo)/float(count);
 int chosen=multiPosition>=lo&&multiPosition<hi?clamp(int((multiPosition-lo)/ds),0,count-1):-1;
 for(int k=0;k<24;k++){
  if(k>=count)break;
  vec3 p=ray*(lo+(float(k)+.5)*ds)-perp;
  float altitude=length(p)-1.;
  if(altitude<0.)continue;
  vec4 mag=magneticProfile[id];
  vec3 emission=upperEmission(id,p,normalize(sunCenter-p),mag.xyz,mag.w,auroraActivity[id],plasmaClock,airProfile[id].w);
  if(altitude>=airProfile[id].y&&!cloudBand){vec3 e=trans*emission*ds;scatter+=e;emitted+=e;continue;}
  vec3 toSun=sunCenter-p;
  float sunRadius=spheres[0].w/radius;
  float omega=solidAngle(sunRadius,toSun);
  vec3 light=normalize(toSun);
  float visible=sunVisibility(p,light,asin(clamp(sunRadius/length(toSun),0.,1.)));
  vec3 mol,aer;
  float cloud=cloudDensity(id,p);
  vec3 sigma=airCoefficients(id,altitude,mol,aer)+vec3(cloud);
  // Incoming light travels opposite light; outgoing travels opposite ray.
  float mu=clamp(dot(ray,light),-1.,1.);
  // Shared phase law for single and higher scattering orders.
  // Profile tint is a bounded scattering-albedo proxy, not a spectral fit.
  vec3 source=vec3(0.);
  if(visible>0.){
   visible*=solarClear(id,p,coneSample(toSun,omega));
   if(visible>0.)source=SUN*omega*visible*lightTransmission(id,p,light)*scatteringSource(id,p,mu);
  }
  if(nightInspectionOn!=0&&cloud>0.&&solid.id==id)source+=vec3(.78,.89,1.)*(SUN.r*omega/PI)*inspectionLevel(id)*.75*inspectionNight(dot(normalize(p),light))*cloud;
  if(id==3&&cityOn!=0&&altitude<.008&&dot(normalize(p),light)<-.035){
   vec3 city=cityDiffuse(normalize(p),altitude,light);
   source+=city*(mol*.06*(1.-smoothstep(.003,.008,altitude))+vec3(cloud*.22));
  }
  if(airQuality>0&&scatterLength>0.&&k==chosen)source+=multipleAir(id,p,ray,sunCenter,sunRadius)*scatterLength/ds;
  vec3 segment=exp(-sigma*ds);
  vec3 optical=sigma*ds;
  vec3 integral=mix(vec3(ds)*(1.-.5*optical),ds*(1.-segment)/max(optical,vec3(1e-8)),step(vec3(.001),optical));
  vec3 e=trans*emission*integral;
  scatter+=trans*source*integral+e;emitted+=e;
  trans*=segment;
  if(max(trans.r,max(trans.g,trans.b))<.002)break;
 }
 }
 radiance=scatter+trans*radiance;
 // The existing compositing target has scalar alpha, not RGB transmission.
 // Keep opaque hits opaque and use a mean optical coverage for empty sky.
 coverage=1.-(1.-coverage)*dot(trans,vec3(1./3.));
 coverage=max(coverage,clamp(sqrt(max(0.,max(emitted.r,max(emitted.g,emitted.b)))),0.,1.));
}
void primaryRings(vec3 ray,Hit solid,inout vec3 radiance,inout float coverage){
 float r=spheres[6].w;vec3 origin=-spheres[6].xyz/r;
 vec4 cuts=ringIntervals(origin,ray,solid.t/r);
 if(cuts.y<=cuts.x&&cuts.w<=cuts.z)return;
 vec3 sunCenter=bodyDelta(0,6)/r;
 vec3 lightSum=vec3(0.);float trans=1.;
 for(int j=0;j<2;j++){
  float lo=cuts[j*2],hi=cuts[j*2+1];if(hi<=lo)continue;
  int count=abs(dot(ray,RING_NORMAL))>.02?3:12;
  float ds=(hi-lo)/float(count);
  for(int i=0;i<12;i++){
   if(i>=count||trans<.002)break;
   float t=lo+(float(i)+.5)*ds;
   vec3 p=origin+ray*t;
   float footprint=t*1.154700538/max(1.,viewport.y*max(.025,abs(dot(ray,RING_NORMAL))));
   float tau=ringTau(length(p),footprint);
   if(tau<=0.)continue;
   float opacity=1.-exp(-tau*ds/(2.*RING_HALF_HEIGHT));
   vec3 toSun=sunCenter-p;
   float omega=solidAngle(spheres[0].w/r,toSun);
   vec3 light=coneSample(toSun,omega);
   float b=dot(p,light),visible=b<0.&&dot(p,p)-b*b<1.?0.:1.;
   if(visible>0.)visible*=solidSolarClear(6,p,light);
   float mu=max(.025,abs(dot(light,RING_NORMAL)));
   // Average direct illumination through the ring optical column.
   float illumination=mu*(1.-exp(-tau/mu))/max(tau,.001);
   float band=.5+.5*sin(length(p)*340.)*(1.-smoothstep(.003,.012,footprint));
   vec3 color=mix(vec3(.60,.54,.45),vec3(.87,.78,.62),band);
   vec3 source=color*SUN*omega*visible*illumination/PI;
   lightSum+=trans*opacity*source;trans*=1.-opacity;
  }
 }
 radiance=lightSum+radiance*trans;
 coverage=1.-(1.-coverage)*trans;
}
vec3 bodyColor(int id,vec3 n,float resolution){
 float lon=atan(n.z,n.x);
 vec2 uv=vec2(fract(.5-lon/(2.*PI)+spins[id]),.5-asin(clamp(n.y,-1.,1.))/PI);
 vec2 cell=vec2(float(id%4),float(id/4));
 // Inset half a texel to avoid filtering across atlas boundaries.
 vec2 local=clamp(uv,vec2(.5/1024.,.5/512.),vec2(1.-.5/1024.,1.-.5/512.));
 vec3 base=textureLod(bodyAtlas,(cell+local)/4.,0.).rgb;
 if(orbitalOn==1&&id==orbitalBody&&resolution>0.){
  float a=spins[id]*2.*PI,c=cos(a),s=sin(a);
  vec3 p=vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
  base=orbitalMaterial(p,base,resolution);
 }
 return mix(base/12.92,pow((base+.055)/1.055,vec3(2.4)),step(vec3(.04045),base));
}
// Rough dielectric surface response. Material parameters are heuristics,
// not measured maps; the ocean mask is derived conservatively from albedo.
float waterMask(int id,vec3 base){
 if(id!=3)return 0.;
 return smoothstep(.015,.07,base.b-max(base.r,base.g))*(1.-smoothstep(.10,.30,base.r));
}
float rockRoughness(int id){
 if(id==1||id==9)return .92;
 if(id==4)return .84;
 if(id==11||id==14)return .42;
 if(id==12||id==13)return .67;
 if(id>=5&&id<=8||id==2)return .80;
 return .78;
}
float ggxD(float nh,float rough){
 float a=rough*rough,a2=a*a,k=nh*nh*(a2-1.)+1.;
 return a2/max(1e-8,PI*k*k);
}
float ggxG1(float nv,float rough){
 float a=rough*rough;return 2.*nv/max(1e-6,nv+sqrt(a*a+(1.-a*a)*nv*nv));
}
float fresnel(float vh,float f0){return f0+(1.-f0)*pow(1.-clamp(vh,0.,1.),5.);}
vec3 orbitalBRDF(vec3 n,vec3 v,vec3 l,vec3 base,float rough,float f0){
 float nv=max(0.,dot(n,v)),nl=max(0.,dot(n,l));
 if(nv<=0.||nl<=0.)return vec3(0.);
 vec3 h=normalize(v+l);
 float F=fresnel(dot(v,h),f0);
 float spec=F*ggxD(max(0.,dot(n,h)),rough)*ggxG1(nv,rough)*ggxG1(nl,rough)/max(1e-6,4.*nv*nl);
 return base*(1.-F)/PI+vec3(spec);
}
vec3 sampleGGX(vec3 n,vec3 v,float rough){
 float r=min(.999999,rnd()),a=rough*rough;
 float c=sqrt((1.-r)/(1.+(a*a-1.)*r));
 vec3 h=directionAround(n,sqrt(max(0.,1.-c*c)),c,2.*PI*rnd());
 return reflect(-v,h);
}
float specularPDF(vec3 n,vec3 v,vec3 l,float rough){
 vec3 h=normalize(v+l);
 float nh=max(0.,dot(n,h));
 return ggxD(nh,rough)*nh/max(1e-6,4.*abs(dot(v,h)));
}
vec4 guideSample(vec3 d){
 Hit h=intersectScene(-1,vec3(0.),d);
 if(h.id<=0)return vec4(0.);
 float resolution=viewport.y/1.1547005*spheres[h.id].w/max(h.t,1e-12)*max(0.,dot(h.n,-d));
 vec3 base=bodyColor(h.id,h.n,resolution);
 float water=waterMask(h.id,base);
 base=mix(base,vec3(.003,.018,.028),water*.75);
 vec3 n=h.id==reliefBody?displacedNormal(h.n,resolution):h.n;
 if(dot(n,-d)<=0.)n=h.n;
 return guideMode==1?vec4(n,clamp(log2(max(h.t,1e-20))+80.,.001,255.)+256.*float(h.id+1)):vec4(base,float(h.id+1));
}
vec3 transport(vec3 ray,out float coverage){
 vec3 radiance=vec3(0.),throughput=vec3(1.);int anchor=-1;
 vec3 offset=vec3(0.);coverage=0.;
 vec3 primaryRay=ray;Hit primary=Hit(-1,1e30,vec3(0.),1.);
 for(int bounce=0;bounce<6;bounce++){
  if(bounce>=maxBounces)break;
  Hit h=intersectScene(anchor,offset,ray);
  if(bounce==0)primary=h;
  if(h.id<0)break;
  if(bounce==0)coverage=1.;
  if(h.id==0){if(bounce==0)radiance+=throughput*SUN;break;}
  int id=h.id;vec3 n=h.n;
  float footprint=bounce==0?viewport.y/1.1547005*spheres[id].w/max(h.t,1e-12)*max(0.,dot(n,-ray)):0.;
  vec3 base=bodyColor(id,n,footprint);
  vec3 radial=n;
  if(id==reliefBody)n=displacedNormal(radial,bounce==0?footprint:float(textureSize(reliefMap,0).x)/(2.*PI));
  vec3 v=-ray;
  if(dot(n,v)<=0.)n=radial;
  float water=waterMask(id,base);
  float rough=mix(rockRoughness(id),.15,water),f0=mix(.04,.0204,water);
  base=mix(base,vec3(.003,.018,.028),water*.75);
  anchor=id;offset=(radial*h.radial+n*.00002)*spheres[id].w;
  // Next-event estimation: uniformly sample the visible solid angle of the Sun.
  vec3 toSun=relativeCenter(0,anchor,offset);
  float omega=solidAngle(spheres[0].w,toSun);
  float geometric=dot(radial,normalize(toSun));
  if(id==3&&cityOn!=0)radiance+=throughput*cityRadiance(cityPeak(radial),geometric);
  if(bounce==0&&nightInspectionOn!=0)radiance+=inspectionMaterial(base)*(SUN.r*omega/PI)*inspectionLevel(id)*inspectionNight(geometric);
  if(omega>0.){
   vec3 light=coneSample(toSun,omega);float nl=max(0.,dot(n,light));
   // The existing volume pass handles camera rays, not diffuse sky incident
   // on the ground. Add a bounded irradiance proxy for this missing term.
   vec4 air=airProfile[id];
   if(air.z>0.){
    float twilight=twilightSky(geometric,air.x,air.y);
    vec3 tint=mix(airTint[id],vec3(1.,.64,.35),.24*(1.-smoothstep(-.02,.12,geometric)));
    radiance+=throughput*base*tint*(SUN.r*omega/PI)*min(.12,air.z*sqrt(air.x)*.8)*twilight*solarClear(id,radial*h.radial,light);
   }
   if(nl>0.&&(id==reliefBody||dot(radial,light)>0.)&&terrainClear(id,offset,light)&&intersectScene(anchor,offset,light).id==0)
    radiance+=throughput*orbitalBRDF(n,v,light,base,rough,f0)*(nl*omega)*SUN*lightTransmission(id,radial*h.radial,light)*saturnShadow(id,radial*h.radial,light);
  }
  // Other catalogued stars are directional, irradiance weighted by known luminosity.
  for(int j=0;j<8;j++){
   if(starDirections[j].w<.5)continue;
   vec3 l=starDirections[j].xyz;float nl=max(0.,dot(n,l));
   if(nl>0.&&terrainClear(id,offset,l)&&intersectScene(anchor,offset,l).id<0)
    radiance+=throughput*orbitalBRDF(n,v,l,base,rough,f0)*nl*starFlux[j]*lightTransmission(id,radial*h.radial,l);
  }
  if(reflectedOn==0||bounce+1>=maxBounces)break;
  // Three-proposal mixture: diffuse, GGX and the solid angles of other
  // bodies. Evaluate the full mixture PDF irrespective of the selected lobe.
  float total=0.;float weights[15];
  for(int j=0;j<15;j++){
   weights[j]=j==0||j==anchor?0.:solidAngle(spheres[j].w,relativeCenter(j,anchor,offset));
   total+=weights[j];
  }
  float specP=clamp(fresnel(max(0.,dot(n,v)),f0),.08,.75);
  float planetP=total>1e-20?.65*(1.-specP):0.;
  float diffuseP=1.-specP-planetP;
  float choose=rnd();
  if(choose<specP)ray=sampleGGX(n,v,rough);
  else if(choose<specP+planetP){
   float pick=rnd()*total;int chosen=-1;
   for(int j=1;j<15;j++){if(weights[j]>0.){chosen=j;pick-=weights[j];if(pick<=0.)break;}}
   if(chosen<0)break;
   ray=coneSample(relativeCenter(chosen,anchor,offset),weights[chosen]);
  }else ray=cosineSample(n);
  float cosine=max(0.,dot(n,ray));
  if(cosine<=0.||!terrainClear(id,offset,ray))break;
  float pdf=diffuseP*cosine/PI+specP*specularPDF(n,v,ray,rough);
  if(planetP>0.)for(int j=1;j<15;j++){
   if(weights[j]<=0.)continue;
   vec3 q=relativeCenter(j,anchor,offset);float dist=length(q);
   vec3 axis=q/dist;float sr=spheres[j].w/dist;
   vec3 crossRay=cross(axis,ray);
   if(dot(axis,ray)>0.&&dot(crossRay,crossRay)<=sr*sr)pdf+=planetP/total;
  }
  if(pdf<=1e-20)break;
  throughput*=orbitalBRDF(n,v,ray,base,rough,f0)*(cosine/pdf);
  // Russian roulette after two secondary vertices.
  if(bounce>=2){float survive=clamp(max(throughput.r,max(throughput.g,throughput.b)),.05,.95);
   if(rnd()>survive)break;throughput/=survive;}
 }
 if(airQuality>=0)primaryAir(primaryRay,primary,radiance,coverage);
 primaryRings(primaryRay,primary,radiance,coverage);
 return max(radiance,vec3(0.));
}
void main(){
 ivec2 pixel=ivec2(gl_FragCoord.xy);
 state=uint(pixel.x)+uint(pixel.y)*uint(viewport.x)+uint(sampleCount)*1664525u+1013904223u;
 vec2 jitter=guideMode==0?vec2(rnd()-.5,rnd()-.5):vec2(0.);
 vec2 uv=(gl_FragCoord.xy+jitter-.5*viewport)/viewport.y;
 vec3 d=normalize(forwardDir+1.154700538*(rightDir*uv.x+upDir*uv.y));
 if(guideMode!=0){finalColor=guideSample(d);return;}
 float coverage;vec3 c=transport(d,coverage);
 vec4 value=vec4(c,coverage);
 if(sampleCount>0){vec4 old=texelFetch(texture0,pixel,0);value=old+(value-old)/float(sampleCount+1);}
 finalColor=value;
}
)GLSL";
constexpr const char* displayFS=R"GLSL(#version 330 core
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float gain;
uniform int displaySamples,externalDenoise,guidesOn;
uniform sampler2D guideNormal,guideAlbedo;
out vec4 finalColor;
float luma(vec3 x){return dot(x,vec3(.2126,.7152,.0722));}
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
void main(){
 vec4 v=texture(texture0,fragTexCoord);if(v.a<.00001)discard;
 vec3 c=max(v.rgb/max(v.a,1e-6),vec3(0.));
 // Display-only spatial filter. Preserve alpha, mask discontinuities and
 // progressively reduce blur as the unbiased accumulator converges.
 if(externalDenoise==0&&displaySamples<128&&v.a>.995){
  vec2 texel=1./vec2(textureSize(texture0,0));
  float strength=1.-smoothstep(8.,128.,float(displaySamples));
  vec3 sum=c;float weights=1.;
  float reference=log(1.+luma(c)*gain);
  vec4 centerN=vec4(0.),centerA=vec4(0.);
  if(guidesOn!=0){centerN=texture(guideNormal,fragTexCoord);centerA=texture(guideAlbedo,fragTexCoord);}
  for(int y=-2;y<=2;y++)for(int x=-2;x<=2;x++){
   if(x==0&&y==0)continue;
   vec4 q=texture(texture0,fragTexCoord+vec2(x,y)*texel);
   if(q.a<.995)continue;
   vec3 color=max(q.rgb/max(q.a,1e-6),vec3(0.));
   float delta=abs(log(1.+luma(color)*gain)-reference);
   float w=exp(-float(x*x+y*y)*.55-delta*delta/(.025+.20*strength));
   if(guidesOn!=0){
    vec2 uv=fragTexCoord+vec2(x,y)*texel;
    vec4 gn=texture(guideNormal,uv),ga=texture(guideAlbedo,uv);
    if(centerN.w<=0.||gn.w<=0.||floor(centerN.w/256.)!=floor(gn.w/256.)||abs(centerA.w-ga.w)>.1)continue;
    w*=pow(max(0.,dot(centerN.xyz,gn.xyz)),32.)*exp(-abs(mod(centerN.w,256.)-mod(gn.w,256.))*45.-length(centerA.rgb-ga.rgb)*10.);
   }
   sum+=color*w;weights+=w;
  }
  c=mix(c,sum/weights,.85*strength);
 }
 c*=gain;
 c=planetTone(c);
 c=mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
 finalColor=vec4(c,clamp(v.a,0.,1.));
}
)GLSL";
void uniform(Shader s,const char* name,const void* p,int type,int count=1){int loc=GetShaderLocation(s,name);if(loc>=0)SetShaderValueV(s,loc,p,type,count);}
void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};uniform(s,name,a,SHADER_UNIFORM_VEC3);}
bool sameCamera(const Camera& a,const Camera& b){return a.position.x==b.position.x&&a.position.y==b.position.y&&a.position.z==b.position.z&&a.yaw==b.yaw&&a.pitch==b.pitch;}
}
void PathGpu::prepareRelief(int id){
 if(reliefBody_==id)return;
 if(relief_.id)UnloadTexture(relief_);relief_={};reliefBody_=id;
 relief_=loadOrbitalRelief(id,solarBodyRadius(id)*1000.,reliefMin_,reliefMax_);
}
PathGpu::~PathGpu(){releaseTargets();if(relief_.id)UnloadTexture(relief_);if(atlas_.id)UnloadTexture(atlas_);if(trace_.id)UnloadShader(trace_);if(display_.id)UnloadShader(display_);}
void PathGpu::releaseTargets(){for(auto& t:targets_){if(t.texture.id)rlUnloadTexture(t.texture.id);if(t.id)rlUnloadFramebuffer(t.id);t={};}width_=height_=0;guides_.reset();invalidate();}
bool PathGpu::init(){
 if(failed_)return false;if(trace_.id&&display_.id&&atlas_.id)return true;
 auto load=[](const char* fs){Shader s=LoadShaderFromMemory(nullptr,fs);if(s.id==rlGetShaderIdDefault())return Shader{};return s;};
 trace_=load(traceFS);display_=load(displayFS);
 if(!trace_.id||!display_.id){failed_=true;TraceLog(LOG_WARNING,"Path tracing shader failed; raster fallback");return false;}
 Image image=GenImageColor(4096,2048,BLACK);if(!image.data){failed_=true;return false;}
 for(int id=0;id<N;++id){
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/(std::string(maps[id])+".jpg");
  std::error_code ec;Image tile{};
  if(std::filesystem::exists(path,ec))tile=LoadImage(path.string().c_str());
  if(!tile.data){Color color=GRAY;if(id>=1&&id<=8){unsigned rgb=planets[std::size_t(id-1)].rgb;color={static_cast<unsigned char>(rgb>>16),static_cast<unsigned char>(rgb>>8),static_cast<unsigned char>(rgb),255};}tile=GenImageColor(1024,512,color);}
  if(tile.data){ImageResize(&tile,1024,512);ImageDraw(&image,tile,{0,0,1024,512},{float(id%4*1024),float(id/4*512),1024,512},WHITE);UnloadImage(tile);}
 }
 // Cell 15 packs independent cloud density (R) and city brightness (G).
 // Keep the existing four auxiliary texture slots available for VT and DEM.
 ImageFormat(&image,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
 auto loadLayer=[&](const char* name,int channel){
  auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"textures"/name;
  auto ultra=path.parent_path()/"ultra"/path.filename();std::error_code ec;
  Image layer{};
  if(std::filesystem::is_regular_file(ultra,ec))layer=LoadImage(ultra.string().c_str());
  if(!layer.data&&std::filesystem::is_regular_file(path,ec))layer=LoadImage(path.string().c_str());
  if(!layer.data)return false;
  ImageResize(&layer,1024,512);ImageFormat(&layer,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  if(!layer.data||!image.data||layer.width!=1024||layer.height!=512||layer.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8||image.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8){if(layer.data)UnloadImage(layer);return false;}
  auto* dst=static_cast<Color*>(image.data);auto* src=static_cast<const Color*>(layer.data);
  for(int y=0;y<512;++y)for(int x=0;x<1024;++x){
   const auto& c=src[y*1024+x];auto& out=dst[(1536+y)*4096+3072+x];
   if(channel==0)out.r=c.r;else out.g=std::max({c.r,c.g,c.b});
  }
  UnloadImage(layer);return true;
 };
 cloudAtlas_=loadLayer("earth_clouds.jpg",0);
 nightAtlas_=loadLayer("earth_nightmap.jpg",1);
 atlas_=LoadTextureFromImage(image);UnloadImage(image);
 if(!atlas_.id){failed_=true;return false;}SetTextureFilter(atlas_,TEXTURE_FILTER_BILINEAR);SetTextureWrap(atlas_,TEXTURE_WRAP_CLAMP);
 TraceLog(LOG_INFO,"Path tracing initialized: %d bodies, 4096x2048 albedo atlas",N);return true;
}
bool PathGpu::resize(int w,int h){
 if(width_==w&&height_==h&&targets_[0].id&&targets_[1].id)return true;
 releaseTargets();
 for(auto& t:targets_){
  t.id=rlLoadFramebuffer();if(t.id){
   t.texture={rlLoadTexture(nullptr,w,h,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
   rlFramebufferAttach(t.id,t.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
  }
  if(!t.id||!t.texture.id||!rlFramebufferComplete(t.id)){releaseTargets();failed_=true;TraceLog(LOG_WARNING,"Path tracing accumulation unavailable; raster fallback");return false;}
  SetTextureFilter(t.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(t.texture,TEXTURE_WRAP_CLAMP);
 }
 width_=w;height_=h;front_=0;TraceLog(LOG_INFO,"Path tracing RGBA32F: %dx%d",w,h);return true;
}
bool PathGpu::draw(const Camera& cam,double jd,int bounces,double scale,bool reflected,bool adapt,double exposure,int selected,const std::vector<StellarEmitter>& stars,bool virtualTextures,int cacheMiB,bool atmosphere,int quality,bool clouds,bool nightInspection,bool aurora,double plasmaTime,double plasmaActivity){
 if(!init())return false;
 scale=std::min(scale,quality==0?.50:quality==1?.75:1.);
 int w=std::max(1,int(GetScreenWidth()*std::clamp(scale,.25,1.))),h=std::max(1,int(GetScreenHeight()*std::clamp(scale,.25,1.)));
 if(!resize(w,h))return false;
 bool guidesOn=guides_.resize(w,h);
 bounces=std::clamp(bounces,1,6);quality=std::clamp(quality,0,2);
 bool historySafe=hasState_&&jd==jd_&&bounces==bounces_&&reflected==reflected_&&atmosphere==atmosphere_&&clouds==clouds_&&nightInspection==nightInspection_&&aurora==aurora_&&plasmaActivity==plasmaActivity_&&quality==atmosphericQuality_;
 if(!hasState_||!sameCamera(cam,previous_)||jd!=jd_||bounces!=bounces_||reflected!=reflected_||atmosphere!=atmosphere_||quality!=atmosphericQuality_||clouds!=clouds_||nightInspection!=nightInspection_||aurora!=aurora_||plasmaActivity!=plasmaActivity_){samples_=0;previous_=cam;jd_=jd;bounces_=bounces;reflected_=reflected;atmosphere_=atmosphere;clouds_=clouds;nightInspection_=nightInspection;aurora_=aurora;plasmaActivity_=plasmaActivity;atmosphericQuality_=quality;hasState_=true;}
 Vec observer=worldToEcliptic(cam.position);
 float spheres[N*4]{},spins[N]{},centersHigh[N*3]{},centersLow[N*3]{};int nearest=0;double distance=1e30;
 std::array<Vec,N> bodyPositions{};
 for(int i=0;i<N;++i){
  bodyPositions[i]=solarBodyPosition(i,jd);
  Vec p=bodyPositions[i]-observer;double radius=solarBodyRadius(i)/auKm;
  auto parts=splitPathPosition(bodyPositions[i]);
  for(int j=0;j<3;++j){centersHigh[i*3+j]=parts.high[j];centersLow[i*3+j]=parts.low[j];}
  spheres[4*i]=float(p.x);spheres[4*i+1]=float(p.y);spheres[4*i+2]=float(p.z);spheres[4*i+3]=float(radius);spins[i]=float(bodySpin(i,jd));
  if(p.length()-radius<distance){distance=p.length()-radius;nearest=i;}
 }
 // Stream only the nearest or selected visible rocky body; the low-res
 // atlas remains available for every other body and secondary bounce.
 int candidate=selected>0&&selected<N?selected:nearest;
 auto rocky=[](int id){return id==1||id==3||id==4||id>=moonId;};
 Texture2D table{},pages{};
 int activeBody=-1;
 if(virtualTextures&&rocky(candidate)){
  Vec delta=solarBodyPosition(candidate,jd)-observer;
  double radius=solarBodyRadius(candidate)/auKm,focal=h/1.154700538;
  auto forward=worldToEcliptic(cam.forward()).unit(),right=worldToEcliptic(cam.right()).unit(),up=worldToEcliptic(cam.up()).unit();
  if(radius>0.&&delta.length()>radius&&focal*radius/(delta.length()-radius)>60.&&
     bodyBounds({delta.dot(right),delta.dot(up),delta.dot(forward)},radius,w,h)){
   auto source=scienceData(std::filesystem::path(GetApplicationDirectory())/"data",maps[candidate])/"surface-pages"/maps[candidate];
   Vec bodyObserver=spinVector(delta*(-1./radius),bodySpin(candidate,jd));
   auto wanted=orbitalColorTiles(bodyObserver,focal,96,7);
   virtualColor_.prepareObserver(source,cacheMiB,bodyObserver,wanted);
   if(virtualColor_.depth()>1&&virtualColor_.cached()){
    table=virtualColor_.pageTable();pages=virtualColor_.texture();
    if(table.id&&pages.id)activeBody=candidate;
   }
  }
 }
 if(!virtualTextures&&virtualColor_.texture().id)virtualColor_.reset();
 // A single visible nearby DEM; don't trace the entire solar system's
 // topography on every secondary ray. Geometry is independent of color VT.
 int activeRelief=-1;
 if(candidate==4||candidate==moonId){
  Vec delta=solarBodyPosition(candidate,jd)-observer;
  double r=solarBodyRadius(candidate)/auKm;
  auto forward=worldToEcliptic(cam.forward()).unit(),right=worldToEcliptic(cam.right()).unit(),up=worldToEcliptic(cam.up()).unit();
  if(delta.length()>r&&h/1.154700538*r/(delta.length()-r)>60.&&bodyBounds({delta.dot(right),delta.dot(up),delta.dot(forward)},r*1.02,w,h)){
   prepareRelief(candidate);if(relief_.id)activeRelief=candidate;
  }
 }
 if(activeRelief!=activeRelief_){samples_=0;historySafe=false;}
 activeRelief_=activeRelief;
 // Do not average samples made with different albedo residency.
 if(activeBody!=colorBody_||(activeBody>=0&&colorRevision_!=virtualColor_.revision())){samples_=0;historySafe=false;}
 colorBody_=activeBody;colorRevision_=virtualColor_.revision();
 if(samples_==0){denoiser_.reset();if(!historySafe)plasmaClock_=plasmaTime;}
 if(samples_<256){
  float dirs[32]{},flux[24]{};
  for(std::size_t i=0;i<std::min<std::size_t>(8,stars.size());++i){auto delta=stars[i].positionAu-observer;auto d=delta.unit(),f=stars[i].tint*stellarFlux(stars[i].luminosity,delta.length());
   dirs[4*i]=float(d.x);dirs[4*i+1]=float(d.y);dirs[4*i+2]=float(d.z);dirs[4*i+3]=1;flux[3*i]=float(f.x);flux[3*i+1]=float(f.y);flux[3*i+2]=float(f.z);}
  float viewport[]={float(w),float(h)};int reflect=reflected?1:0;
  float air[N*4]{},tints[N*3]{},magnetic[N*4]{},activity[N]{};
  int masks[N]{},ringMask=0;
  // Broad phase in double precision; masks are conservative across the
  // atmosphere and ring extent. Most bodies have no possible eclipse.
  for(int id=1;id<N;++id){
   Vec here=bodyPositions[id],sun=(here*-1).unit();double distance=here.length(),bodyR=solarBodyRadius(id)/auKm;
   double angular=std::asin(std::min(1.,solarBodyRadius(0)/auKm/std::max(distance,1e-9)));
   for(int j=1;j<N;++j)if(j!=id){
    Vec delta=bodyPositions[j]-here;double along=delta.dot(sun),r=solarBodyRadius(j)/auKm;
    if(along<=-bodyR*3||along>=distance+bodyR*3)continue;
    double reach=bodyR*3+r+std::max(0.,along)*std::tan(angular);
    if((delta-sun*along).length()<=reach)masks[id]|=1<<j;
   }
   Vec saturn=bodyPositions[6]-here;double along=saturn.dot(sun),ringR=solarBodyRadius(6)/auKm*2.42;
   if(id==6||(along>-bodyR*3&&along<distance+bodyR*3&&(saturn-sun*along).length()<=bodyR*3+ringR+std::max(0.,along)*std::tan(angular)))ringMask|=1<<id;
  }
  uniform(trace_,"eclipseMask[0]",masks,SHADER_UNIFORM_INT,N);uniform(trace_,"ringMask",&ringMask,SHADER_UNIFORM_INT);
  for(int id=0;id<N;++id){
   const auto& a=airProfiles[id];air[id*4]=float(a.scaleHeight);air[id*4+1]=float(a.thickness);air[id*4+2]=atmosphere?float(a.density):0.f;
   auto mag=planetMagnetosphere(id);
   double strength=atmosphere&&aurora?mag.strength*solarWindActivity(bodyPositions[id].length(),plasmaClock_,plasmaActivity):0.;
   air[id*4+3]=float(planetEmissionTop(id,atmosphere,strength));
   magnetic[id*4]=float(mag.axis.x);magnetic[id*4+1]=float(mag.axis.y);magnetic[id*4+2]=float(mag.axis.z);magnetic[id*4+3]=float(mag.oval);activity[id]=float(strength);
   tints[id*3]=float(a.tint.x);tints[id*3+1]=float(a.tint.y);tints[id*3+2]=float(a.tint.z);
  }
  int airQuality=atmosphere?quality:-1;
  uniform(trace_,"airProfile[0]",air,SHADER_UNIFORM_VEC4,N);uniform(trace_,"airTint[0]",tints,SHADER_UNIFORM_VEC3,N);
  uniform(trace_,"airQuality",&airQuality,SHADER_UNIFORM_INT);
  float clock=float(std::fmod(plasmaClock_,6283.185307179586));
  uniform(trace_,"magneticProfile[0]",magnetic,SHADER_UNIFORM_VEC4,N);uniform(trace_,"auroraActivity[0]",activity,SHADER_UNIFORM_FLOAT,N);uniform(trace_,"plasmaClock",&clock,SHADER_UNIFORM_FLOAT);
  int cloudOn=clouds&&atmosphere&&cloudAtlas_?1:0;float phase=float(std::fmod((jd-2451545.)*.037,1.));
  int cityOn=nightAtlas_?1:0,inspectionOn=nightInspection?1:0;
  uniform(trace_,"cityOn",&cityOn,SHADER_UNIFORM_INT);uniform(trace_,"nightInspectionOn",&inspectionOn,SHADER_UNIFORM_INT);
  uniform(trace_,"cloudsOn",&cloudOn,SHADER_UNIFORM_INT);uniform(trace_,"cloudPhase",&phase,SHADER_UNIFORM_FLOAT);
  uniform(trace_,"centerHigh[0]",centersHigh,SHADER_UNIFORM_VEC3,N);uniform(trace_,"centerLow[0]",centersLow,SHADER_UNIFORM_VEC3,N);
  uniform(trace_,"spheres[0]",spheres,SHADER_UNIFORM_VEC4,N);uniform(trace_,"spins[0]",spins,SHADER_UNIFORM_FLOAT,N);
  uniform(trace_,"starDirections[0]",dirs,SHADER_UNIFORM_VEC4,8);uniform(trace_,"starFlux[0]",flux,SHADER_UNIFORM_VEC3,8);
  uniform(trace_,"viewport",viewport,SHADER_UNIFORM_VEC2);uniform(trace_,"sampleCount",&samples_,SHADER_UNIFORM_INT);uniform(trace_,"maxBounces",&bounces,SHADER_UNIFORM_INT);uniform(trace_,"reflectedOn",&reflect,SHADER_UNIFORM_INT);
  int orbitalOn=activeBody>=0?1:0,depth=virtualColor_.depth(),columns=virtualColor_.columns();
  float baseDepth=1.f;
  uniform(trace_,"orbitalOn",&orbitalOn,SHADER_UNIFORM_INT);uniform(trace_,"orbitalBody",&activeBody,SHADER_UNIFORM_INT);
  uniform(trace_,"orbitalDepth",&depth,SHADER_UNIFORM_INT);uniform(trace_,"orbitalColumns",&columns,SHADER_UNIFORM_INT);
  uniform(trace_,"orbitalBaseDepth",&baseDepth,SHADER_UNIFORM_FLOAT);
  float low=float(reliefMin_),high=float(reliefMax_);
  uniform(trace_,"reliefBody",&activeRelief_,SHADER_UNIFORM_INT);uniform(trace_,"reliefMin",&low,SHADER_UNIFORM_FLOAT);uniform(trace_,"reliefMax",&high,SHADER_UNIFORM_FLOAT);
  vec(trace_,"forwardDir",worldToEcliptic(cam.forward()).unit());vec(trace_,"rightDir",worldToEcliptic(cam.right()).unit());vec(trace_,"upDir",worldToEcliptic(cam.up()).unit());
  auto renderPass=[&](RenderTexture2D target,int mode){
   BeginTextureMode(target);BeginShaderMode(trace_);rlDrawRenderBatchActive();rlDisableColorBlend();
   uniform(trace_,"guideMode",&mode,SHADER_UNIFORM_INT);
  SetShaderValueTexture(trace_,GetShaderLocation(trace_,"bodyAtlas"),atlas_);
  if(activeRelief_>=0)SetShaderValueTexture(trace_,GetShaderLocation(trace_,"reliefMap"),relief_);
  if(activeBody>=0){
   SetShaderValueTexture(trace_,GetShaderLocation(trace_,"orbitalAtlas"),pages);
   SetShaderValueTexture(trace_,GetShaderLocation(trace_,"orbitalTable"),table);
  }
   DrawTexturePro(targets_[front_].texture,{0,0,float(w),-float(h)},{0,0,float(w),float(h)},{0,0},0,WHITE);
   rlDrawRenderBatchActive();rlEnableColorBlend();EndShaderMode();EndTextureMode();
  };
  if(samples_==0&&guidesOn){guides_.nextGuides();renderPass(guides_.normalTarget(),1);renderPass(guides_.albedoTarget(),2);}
  int next=1-front_;renderPass(targets_[next],0);front_=next;++samples_;
  if(samples_==4||samples_==256)TraceLog(LOG_INFO,"Path tracing accumulated %d samples",samples_);
 }
 int reference=selected>0&&selected<N?selected:nearest;
 double adaptGain=adapt&&reference>0?std::pow(solarBodyPosition(reference,jd).length(),2):1.;
 float gain=float(std::clamp(adaptGain,1e-4,1e4)*std::exp2(exposure));uniform(display_,"gain",&gain,SHADER_UNIFORM_FLOAT);
 bool external=false;Texture2D preview=denoiser_.display(targets_[front_].texture,samples_,external,guides_.normal(),guides_.albedo());
 if(guidesOn){auto temporal=guides_.temporal(targets_[front_].texture,worldToEcliptic(cam.forward()).unit(),worldToEcliptic(cam.right()).unit(),worldToEcliptic(cam.up()).unit(),observer,historySafe,samples_);if(!external)preview=temporal;}
 int denoiseOn=external?1:0;
 uniform(display_,"displaySamples",&samples_,SHADER_UNIFORM_INT);uniform(display_,"externalDenoise",&denoiseOn,SHADER_UNIFORM_INT);
 int guided=guidesOn?1:0;uniform(display_,"guidesOn",&guided,SHADER_UNIFORM_INT);
 BeginShaderMode(display_);
 if(guidesOn){SetShaderValueTexture(display_,GetShaderLocation(display_,"guideNormal"),guides_.normal());SetShaderValueTexture(display_,GetShaderLocation(display_,"guideAlbedo"),guides_.albedo());}
 DrawTexturePro(preview,{0,0,float(w),-float(h)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,WHITE);
 EndShaderMode();return true;
}
}
