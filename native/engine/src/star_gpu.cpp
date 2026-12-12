#include "atlas/star_gpu.hpp"
#include "atlas/graphics_assets.hpp"
#include "atlas/precision.hpp"
#include "atlas/stellar.hpp"
#include "atlas/stellar_surface.hpp"
#include "atlas/body_visual.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <cstddef>
#include <algorithm>
#include <stdexcept>
#include <thread>
namespace ua {
namespace {
Vec markerTint(const Object& o){
 switch(o.kind){
 case Kind::star:return stellarTint(o);
 case Kind::galaxy:return galaxyRedshiftColor(o);
 case Kind::nebula:return {1.,.32,.58};
 case Kind::cluster:return {.98,.83,.38};
 case Kind::galaxyCluster:return {.94,.55,.95};
 case Kind::quasar:return {.42,.63,1.};
 case Kind::pulsar:return {.58,.93,1.};
 case Kind::blackHole:return {1.,.38,.12};
 default:return {.22,.88,.72};
 }
}
constexpr int capacity=131072;
// CPU compatibility work is independent per pixel. All GPU uploads stay on
// the render thread; FastNoiseLite uses thread-local generators.
template<class F> void stellarParallelRows(int rows,F work){
 unsigned threads=rows>=384?std::clamp(std::thread::hardware_concurrency(),1u,8u):1u;
 if(threads==1){work(0,rows);return;}
 std::vector<std::jthread> workers;workers.reserve(threads-1);
 for(unsigned k=1;k<threads;++k){int a=int(k*rows/threads),b=int((k+1)*rows/threads);workers.emplace_back([&,a,b]{work(a,b);});}
 work(0,int(rows/threads));
}
unsigned char displayByte(double light,double gain,bool linear){
 double c=std::max(0.,light*gain);
 if(!linear){
  c=std::clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
  c=c<=.0031308?12.92*c:1.055*std::pow(c,1./2.4)-.055;
 }
 return static_cast<unsigned char>(std::clamp(c,0.,1.)*255.+.5);
}

struct Instance{float hi[3],lo[3],color[3],properties[4],seed,profile[3];};
constexpr const char* vs=R"GLSL(#version 330 core
layout(location=0) in vec2 corner;
layout(location=1) in vec3 positionHigh;
layout(location=2) in vec3 positionLow;
layout(location=3) in vec3 pointColor;
// magnitude, estimated radius in pc, photospheric brightness, type
layout(location=4) in vec4 properties;
layout(location=5) in float instanceSeed;
layout(location=6) in vec3 visualProfile;
uniform vec3 cameraHigh,cameraLow,forwardDir,rightDir,upDir;
uniform vec2 viewport;
uniform float focal,haloOn,exposure;
uniform vec2 glareIds,glareWeights;
uniform int renderPass;
out vec2 pixelOffset;
flat out vec3 rgb,centerRadius;
flat out vec4 optics;
flat out vec3 profile;
flat out float type,discRadius,surfaceBrightness,centerDepth,stellarSeed,insidePlasma,physicalRadius;
void main(){
 vec3 relative=(positionHigh-cameraHigh)+(positionLow-cameraLow);
 float z=dot(relative,forwardDir);centerDepth=z;stellarSeed=instanceSeed;profile=visualProfile;
 rgb=pointColor;type=properties.w;centerRadius=vec3(0.);discRadius=0.;surfaceBrightness=properties.z;
 optics=vec4(0.);pixelOffset=vec2(0.);
 float distance=length(relative);
 physicalRadius=properties.y;insidePlasma=0.;
 if(type<.5&&properties.y>0.&&distance>properties.y&&distance<2.4*properties.y&&renderPass==1&&haloOn>.5){
  centerRadius=vec3(dot(relative,rightDir),dot(relative,upDir),z)/properties.y;
  discRadius=focal/max(distance/properties.y,1.);
  insidePlasma=1.;gl_Position=vec4(corner,0.,1.);return;
 }
 if(z<=1e-12||distance<=properties.y){gl_Position=vec4(3.,3.,0.,1.);return;}
 vec3 cameraRelative=vec3(dot(relative,rightDir),dot(relative,upDir),z);
 vec2 center=cameraRelative.xy*focal/z;
 float scale=clamp(viewport.y/1080.,.65,2.);
 // The large optical sprite is a separate pass for at most two CPU-selected
 // sources. Normal point sprites retain their small, inexpensive footprint.
 if(renderPass==2){
  if(type>=.5||haloOn<.5||(float(gl_InstanceID)!=glareIds.x&&float(gl_InstanceID)!=glareIds.y)){
   gl_Position=vec4(3.,3.,0.,1.);return;
  }
  float projected=properties.y*focal/z;
  // CPU computes the exposure and visibility once. Do not cap the intrinsic
  // stellar flux before applying exposure, which made nearby Sun glare vanish.
  float strength=float(gl_InstanceID)==glareIds.x?glareWeights.x:glareWeights.y;
  if(strength<=.0001){gl_Position=vec4(3.,3.,0.,1.);return;}
  float extent=viewport.y*clamp(.15+.65*strength,.15,.98);
  optics=vec4(strength,projected,extent,scale);
  pixelOffset=corner*extent;
  gl_Position=vec4((center+pixelOffset)*2./viewport,0.,1.);return;
 }
 float radius=3.*scale;
 if(type<.5||type>2.5){
  float m=properties.x<90.?properties.x+5.*log(max(distance,1e-12)/10.)/log(10.):12.;
  if(type>2.5)m=properties.x+5.*log(max(distance,.1))/log(10.);
  // Photographic reference exposure, separate from physical incident irradiance.
  // Work in exposed log flux to avoid clipping the physical brightness
  // before the display compression. The compact PSF has a separate budget
  // from the large photographic glare pass.
  float logFlux=log2(1.6)-.4*(m-10.)*log2(10.)+exposure+2.*log2(scale);
  float exposed=exp2(clamp(logFlux,-80.,80.));
  float energy=exposed<=24.?exposed:min(96.,24.+8.*(logFlux-log2(24.)));
  float sigma=.64*scale,halo=(2.0+.45*clamp(log2(1.+energy),0.,9.))*scale;
  float wing=haloOn*smoothstep(.3,3.,exposed);
  optics=vec4(energy/max(exp2(exposure),1e-4),sigma,halo,wing);
  radius=max(3.2*sigma,wing>0.?3.7*halo:0.);
  if(type<.5&&properties.y>0.){
   float projected=properties.y*focal/z;
   if(projected>=24.){
    centerRadius=cameraRelative/properties.y;discRadius=projected;
    // Conservative projection of the bounding cube, also near the limb.
    float denom=max(z-properties.y,z*.01);
    vec2 spread=properties.y*(vec2(1.)+abs(cameraRelative.xy)/z)*focal/denom;
    radius=max(spread.x,spread.y)+max(12.*scale,.65*projected);
    // Outer wind is a larger shell than the opaque photosphere. If the
    // observer enters that shell, use a viewport quad rather than clip it.
    if(renderPass==1&&haloOn>.5&&projected>75.){
     float extent=2.4*properties.y;
     if(z<=extent){pixelOffset=vec2(0.);gl_Position=vec4(corner,0.,1.);return;}
     vec2 windSpread=extent*(vec2(1.)+abs(cameraRelative.xy)/z)*focal/(z-extent);
     radius=max(radius,max(windSpread.x,windSpread.y));
    }
    radius=min(radius,4.*max(viewport.x,viewport.y));
   }
  }
 }else{
  radius=(type<1.5?2.8:3.3)*scale;
  optics=vec4(.55,scale,scale,0.);
 }
 if(renderPass==0&&discRadius<=0.){gl_Position=vec4(3.,3.,0.,1.);return;}
 if(renderPass==1&&discRadius>0.&&haloOn<.5){gl_Position=vec4(3.,3.,0.,1.);return;}
 pixelOffset=corner*radius;
 gl_Position=vec4((center+pixelOffset)*2./viewport,0.,1.);
}
)GLSL";
constexpr const char* fs=R"GLSL(#version 330 core
in vec2 pixelOffset;
flat in vec3 rgb,centerRadius;
flat in vec4 optics;
flat in vec3 profile;
flat in float type,discRadius,surfaceBrightness,centerDepth,stellarSeed,insidePlasma,physicalRadius;
uniform vec3 forwardDir,rightDir,upDir;
uniform vec4 surfaceOptions; // time, enhanced detail, corona, activity
uniform int plasmaQuality;
uniform sampler2D observedDetail,plasmaVolume,particleAtlas,microDetail;
uniform int observedOn,volumeOn,particlesOn,microOn;
uniform vec2 viewport;
uniform float focal,haloOn,linearOutput,exposure;
uniform int renderPass;
out vec4 outColor;
const float PI=3.141592653589793;
float gauss(float r2,float sigma){return exp(-.5*r2/(sigma*sigma))/(2.*PI*sigma*sigma);}
// Integer hashing avoids sin(dot(...)) precision loss at large seeds.
float hash(vec3 p){
 uvec3 k=uvec3(ivec3(floor(p)));
 uint h=k.x*73856093u ^ k.y*19349663u ^ k.z*83492791u;
 h=(h^(h>>16u))*0x7feb352du;h=(h^(h>>15u))*0x846ca68bu;
 return float(h^(h>>16u))*(1./4294967295.);
}
// Vendored WebGL Noise 3D simplex implementation (MIT). See licenses.
//
// Description : Array and textureless GLSL 2D/3D/4D simplex 
//               noise functions.
//      Author : Ian McEwan, Ashima Arts.
//  Maintainer : stegu
//     Lastmod : 20201014 (stegu)
//     License : Copyright (C) 2011 Ashima Arts. All rights reserved.
//               Distributed under the MIT License. See LICENSE file.
//               https://github.com/ashima/webgl-noise
//               https://github.com/stegu/webgl-noise
// 

vec3 mod289(vec3 x) {
  return x - floor(x * (1.0 / 289.0)) * 289.0;
}

vec4 mod289(vec4 x) {
  return x - floor(x * (1.0 / 289.0)) * 289.0;
}

vec4 permute(vec4 x) {
     return mod289(((x*34.0)+10.0)*x);
}

vec4 taylorInvSqrt(vec4 r)
{
  return 1.79284291400159 - 0.85373472095314 * r;
}

float snoise(vec3 v)
  { 
  const vec2  C = vec2(1.0/6.0, 1.0/3.0) ;
  const vec4  D = vec4(0.0, 0.5, 1.0, 2.0);

// First corner
  vec3 i  = floor(v + dot(v, C.yyy) );
  vec3 x0 =   v - i + dot(i, C.xxx) ;

// Other corners
  vec3 g = step(x0.yzx, x0.xyz);
  vec3 l = 1.0 - g;
  vec3 i1 = min( g.xyz, l.zxy );
  vec3 i2 = max( g.xyz, l.zxy );

  //   x0 = x0 - 0.0 + 0.0 * C.xxx;
  //   x1 = x0 - i1  + 1.0 * C.xxx;
  //   x2 = x0 - i2  + 2.0 * C.xxx;
  //   x3 = x0 - 1.0 + 3.0 * C.xxx;
  vec3 x1 = x0 - i1 + C.xxx;
  vec3 x2 = x0 - i2 + C.yyy; // 2.0*C.x = 1/3 = C.y
  vec3 x3 = x0 - D.yyy;      // -1.0+3.0*C.x = -0.5 = -D.y

// Permutations
  i = mod289(i); 
  vec4 p = permute( permute( permute( 
             i.z + vec4(0.0, i1.z, i2.z, 1.0 ))
           + i.y + vec4(0.0, i1.y, i2.y, 1.0 )) 
           + i.x + vec4(0.0, i1.x, i2.x, 1.0 ));

// Gradients: 7x7 points over a square, mapped onto an octahedron.
// The ring size 17*17 = 289 is close to a multiple of 49 (49*6 = 294)
  float n_ = 0.142857142857; // 1.0/7.0
  vec3  ns = n_ * D.wyz - D.xzx;

  vec4 j = p - 49.0 * floor(p * ns.z * ns.z);  //  mod(p,7*7)

  vec4 x_ = floor(j * ns.z);
  vec4 y_ = floor(j - 7.0 * x_ );    // mod(j,N)

  vec4 x = x_ *ns.x + ns.yyyy;
  vec4 y = y_ *ns.x + ns.yyyy;
  vec4 h = 1.0 - abs(x) - abs(y);

  vec4 b0 = vec4( x.xy, y.xy );
  vec4 b1 = vec4( x.zw, y.zw );

  //vec4 s0 = vec4(lessThan(b0,0.0))*2.0 - 1.0;
  //vec4 s1 = vec4(lessThan(b1,0.0))*2.0 - 1.0;
  vec4 s0 = floor(b0)*2.0 + 1.0;
  vec4 s1 = floor(b1)*2.0 + 1.0;
  vec4 sh = -step(h, vec4(0.0));

  vec4 a0 = b0.xzyw + s0.xzyw*sh.xxyy ;
  vec4 a1 = b1.xzyw + s1.xzyw*sh.zzww ;

  vec3 p0 = vec3(a0.xy,h.x);
  vec3 p1 = vec3(a0.zw,h.y);
  vec3 p2 = vec3(a1.xy,h.z);
  vec3 p3 = vec3(a1.zw,h.w);

//Normalise gradients
  vec4 norm = taylorInvSqrt(vec4(dot(p0,p0), dot(p1,p1), dot(p2, p2), dot(p3,p3)));
  p0 *= norm.x;
  p1 *= norm.y;
  p2 *= norm.z;
  p3 *= norm.w;

// Mix final noise value
  vec4 m = max(0.5 - vec4(dot(x0,x0), dot(x1,x1), dot(x2,x2), dot(x3,x3)), 0.0);
  m = m * m;
  return 105.0 * dot( m*m, vec4( dot(p0,x0), dot(p1,x1), 
                                dot(p2,x2), dot(p3,x3) ) );
  }

float uaStellarValueNoise(vec3 p){return clamp(.5+.5*snoise(p),0.,1.);}
vec3 stellarOffset(){
 return vec3(hash(vec3(stellarSeed,3,7)),hash(vec3(stellarSeed,9,13)),hash(vec3(stellarSeed,17,5)))*12.;
}
vec3 stellarWorld(vec3 n){return rightDir*n.x+upDir*n.y+forwardDir*n.z;}
vec3 rotateStellar(vec3 n,float t){
 // Illustrative latitude-dependent shear: equator rotates faster than poles.
 float angle=t*.035*profile.x*(1.-.24*n.y*n.y)+stellarSeed*.013,c=cos(angle),s=sin(angle);
 return vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
}
vec3 convectionMap(vec3 n,float time,float scale,float phase){
 float k=max(.75,scale);
 float a=sin(time*.61+phase),b=sin(time*.43+phase*1.7),c=sin(time*.79-phase);
 vec3 v=vec3(sin(n.y*17.*k+phase)*a+.45*sin(n.z*31.*k+phase)*b,
             sin(n.z*19.*k+phase)*b+.45*sin(n.x*29.*k-phase)*c,
             sin(n.x*23.*k-phase)*c+.45*sin(n.y*37.*k+phase)*a);
 return normalize(n+(v-n*dot(n,v))*(.012/k));
}
float regionCycle(float phase){return .55+.45*smoothstep(0.,1.,.5+.5*sin(phase));}
vec2 cellularGranules(vec3 p,float time){
 vec3 cell=floor(p),f=fract(p);float a=10.,b=10.;
 for(int z=-1;z<=1;z++)for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
  vec3 g=vec3(x,y,z),k=cell+g;
  vec3 rnd=vec3(hash(k+vec3(19,3,7)),hash(k+vec3(5,31,11)),hash(k+vec3(13,17,29)));
  vec3 phase=6.2831853*rnd;
  // Bounded center motion plus breathing cells (weighted nearest sites).
  vec3 point=g+.5+.23*sin(phase+time*(.8+.4*rnd));
  float breathe=.055*sin(time*.91+phase.x)+.025*sin(time*1.47+phase.z);
  vec3 q=point-f;float d=max(0.,dot(q,q)-breathe);
  if(d<a){b=a;a=d;}else if(d<b)b=d;
 }
 return vec2(sqrt(a),max(0.,sqrt(b)-sqrt(a)));
}
// Explicit gradients are valid even in divergent sphere-hit/LOD branches.
vec3 triplanarSample(sampler2D tex,vec3 p,vec3 dx,vec3 dy,float scale){
 vec3 w=pow(abs(normalize(p)),vec3(4.));w/=max(.001,w.x+w.y+w.z);
 vec3 q=p*scale;dx*=scale;dy*=scale;
 return w.x*textureGrad(tex,q.yz,dx.yz,dy.yz).rgb+
        w.y*textureGrad(tex,q.xz,dx.xz,dy.xz).rgb+
        w.z*textureGrad(tex,q.xy,dx.xy,dy.xy).rgb;
}
float observedGranules(vec3 p,vec3 dx,vec3 dy){
 vec3 obs=triplanarSample(observedDetail,p,dx,dy,4.);
 // Grayscale FITS assets have identical channels; demo assets hold two
 // Hinode frames plus an HMI crop. This is a visual crossfade, not physical time.
 float phase=.5+.5*sin(surfaceOptions.x*.13);
 return mix(mix(obs.r,obs.g,phase),obs.b,.22);
}
// 64^3 density texture flattened to 8x8 tiles; sample between slices.
float assetDensity(vec3 p){
 vec3 q=clamp(p,vec3(0.),vec3(1.))*63.;
 float z=floor(q.z),z1=min(63.,z+1.);
 vec2 a=(vec2(mod(z,8.),floor(z/8.))*64.+q.xy+.5)/512.;
 vec2 b=(vec2(mod(z1,8.),floor(z1/8.))*64.+q.xy+.5)/512.;
 return mix(texture(plasmaVolume,a).r,texture(plasmaVolume,b).r,fract(q.z));
}
float fineWeight(float localRadius,float frequency){
 return smoothstep(1.6,4.,localRadius/frequency);
}
vec3 normalDifferential(vec3 ray,vec3 n,vec3 dray,float hitDistance){
 return hitDistance*(dray-ray*dot(n,dray)/min(-1e-5,dot(n,ray)));
}
float surfacePattern(vec3 n,float mu,vec3 dx,vec3 dy){
 float t=surfaceOptions.x;
 vec3 rotated=rotateStellar(n,t);
 // Account for rotation shear in texture gradients. No implicit derivatives
 // after nonuniform control flow or across the silhouette.
 vec3 rx=rotateStellar(normalize(n+dx),t)-rotated;
 vec3 ry=rotateStellar(normalize(n+dy),t)-rotated;
 float localRadius=1./max(1e-7,max(length(dx),length(dy)));
 float textureRadius=1./max(1e-7,max(length(rx),length(ry)));
 vec3 p=rotated+stellarOffset();
 // Continuous LOD uses local surface footprint rather than disk radius.
 float resolvedPixels=localRadius/max(profile.y,.3);
 float blend=smoothstep(65.,180.,resolvedPixels);
 float micro=smoothstep(210.,520.,resolvedPixels);
 float phase=stellarSeed*.013;
 vec3 flowed=convectionMap(rotated,t,profile.y,phase);
 vec3 fx=convectionMap(normalize(rotated+rx),t,profile.y,phase)-flowed;
 vec3 fy=convectionMap(normalize(rotated+ry),t,profile.y,phase)-flowed;
 vec3 q=flowed+stellarOffset();
 vec2 coarse=cellularGranules(q*(18.*profile.y),t*.63);
 vec2 fine=coarse;
 if(blend>0.)fine=cellularGranules((convectionMap(flowed,t*1.43,profile.y*2.7,phase+1.9)+stellarOffset())*(52.*profile.y),t*.91);
 float lane=mix(smoothstep(.015,.22,coarse.y),smoothstep(.018,.19,fine.y),blend*.65);
 float core=mix(1.-smoothstep(.22,.80,coarse.x),1.-smoothstep(.18,.75,fine.x),blend);
 float activeRegion=uaStellarValueNoise(p*5.);
 float life=regionCycle(t*.21+activeRegion*12.+phase);
 float penumbra=smoothstep(.69,.80,activeRegion);
 float umbra=smoothstep(.80,.91,activeRegion);
 float spots=(.38*penumbra+.62*umbra)*life*(.58+.42*uaStellarValueNoise(q*21.));
 float faculae=smoothstep(.57,.74,activeRegion)*(1.-smoothstep(.76,.88,activeRegion))*(.5+.5*uaStellarValueNoise(q*32.))*life;
 float pulse=.085*sin(t*1.4+6.2831853*uaStellarValueNoise(q*16.)+phase)*(.35+.65*lane);
 // Fine turbulent structure is inexpensive compared with a third cellular search.
 float sub=0.;
 if(micro>0.){
  float a=uaStellarValueNoise(q*(108.*profile.y)+vec3(.3*sin(t*.71+phase),0.,.3*cos(t*.83-phase)));
  float b=uaStellarValueNoise(q*(161.*profile.y)+vec3(7.,.3*sin(t*1.11+phase),3.));
  sub=(.7*a+.3*b-.5)*.28*micro;
 }
 float facularLimb=.55+1.15*(1.-mu);
 // Add independent, band-limited microstructure, not a rescaled coarse texture.
 // Preserve small turbulent cells even on a large supergiant.
 float fineScale=max(.75,profile.y);
 float f0=84.*fineScale;
 float actualRadius=min(min(localRadius,textureRadius),1./max(1e-7,max(length(fx),length(fy))));
 float w0=fineWeight(actualRadius,f0);
 float sharp=0.;
 if(w0>0.){
  vec3 fineP=q*f0+vec3(.3*sin(t*.8+phase),5.,.3*cos(t*.9-phase));
  // Cellular edge structure, gently distorted with simplex noise.
  vec2 tiny=cellularGranules(fineP,.30*t);
  float aa=clamp(f0/max(actualRadius,1.),.015,.25);
  float edge=smoothstep(.02,.15+aa,tiny.y);
  sharp+=w0*(.24*(edge-.68)+.14*snoise(fineP*1.6));
 }
 // Independent seeded octaves to 8192, over 12x the previous 672.
 // The stable surface coordinate is independent of zoom; only weights change.
 const float frequencies[7]=float[7](168.,336.,672.,1344.,2688.,5376.,8192.);
 const float amplitudes[7]=float[7](.18,.15,.13,.115,.10,.085,.07);
 int octaveCount=plasmaQuality==0?2:plasmaQuality==1?5:7;
 vec3 smallCoord=flowed;
 for(int k=0;k<7;++k){
  if(k>=octaveCount)break;
  float freq=frequencies[k]*fineScale;
  float weight=fineWeight(actualRadius,freq);
  if(weight<=0.)break;
  vec3 offset=stellarOffset()+vec3(float(k)*17.31,7.3*float(k),11.7*float(k));
  sharp+=amplitudes[k]*weight*snoise(smallCoord*freq+offset+vec3(.27*sin(t*(.8+.17*float(k))+phase),0.,.27*cos(t*(.6+.11*float(k))-phase)));
 }
 // Optional genuine 4096-square synthetic microtexture, layered at separate
 // scales. Its sampling density is 10x the old 2048 tile at scale 4.
 // A second offset breaks recognizable repetition. Mips suppress subpixel noise.
 if(microOn==1&&plasmaQuality>0&&surfaceOptions.y>.5){
  float blendMicro=smoothstep(220.,800.,actualRadius);
  if(blendMicro>0.){
   vec3 driftCoord=flowed;
   float a=triplanarSample(microDetail,driftCoord,fx,fy,2.).r;
   float b=triplanarSample(microDetail,driftCoord+vec3(.173,.291,.419),fx,fy,20.).r;
   sharp+=blendMicro*(.23*(a-.5)+.28*(b-.5));
  }
 }
 float heat=clamp(.73+.34*lane+.18*core+(-.36*spots+.12*faculae*facularLimb)*surfaceOptions.w*profile.z+pulse+sub+sharp,.17,1.55);
 // A small disc should not sparkle with unresolved high-frequency granulation.
 if(observedOn==1&&surfaceOptions.y>.5){
  float observed=observedGranules(flowed,fx,fy);
  heat=mix(heat,heat*(.80+.40*observed),smoothstep(85.,230.,resolvedPixels)*.8);
 }
 return mix(.94,mix(.92+.08*lane,heat,surfaceOptions.y),smoothstep(24.,65.,resolvedPixels));
}
float flareEnvelope(float phase){
 phase=fract(phase);
 return smoothstep(0.,.045,phase)*(1.-smoothstep(.045,.265,phase));
}
// Integrate optically thin emission over the finite ray/shell intersection.
// A fixed eight-sample budget keeps large stellar disks tractable on GL 3.3.
float volumeCorona(vec3 ray,vec3 p,float b,float time,float stopAt){
 float chord=sqrt(max(0.,1.65*1.65-dot(p,p)));
 float lo=max(-b,-chord),hi=min(chord,stopAt);
 if(hi<=lo)return 0.;
 int samples=4+4*plasmaQuality;
 float stepSize=(hi-lo)/float(samples),sum=0.;
 for(int i=0;i<12;i++){
  if(i>=samples)break;
  vec3 v=p+ray*(lo+(float(i)+.5)*stepSize);
  float r=length(v),alt=r-1.;
  if(r<1.||r>=1.65)continue;
  vec3 n=rotateStellar(stellarWorld(v/max(r,.001)),time);
  vec3 bend=vec3(n.z,-.2*n.x,-n.x)*alt*.32;
  float stream=pow(uaStellarValueNoise((n+bend)*4.+stellarSeed*.17),3.);
  float threads=pow(uaStellarValueNoise((n+bend)*15.+stellarSeed*.17),3.);
  float density=exp(-max(0.,alt)*8.)*(1.-smoothstep(.38,.65,alt));
  // Dipole field-line invariant L = r / sin^2(colatitude).
  // Faint emissive bands trace the field without drawing through the star.
  float fieldL=r/max(.12,1.-n.y*n.y);
  float band=abs(fract(fieldL*3.)-.5);
  float field=(1.-smoothstep(.015,.085,band))*smoothstep(.02,.12,alt)*(1.-smoothstep(.32,.65,alt));
  if(volumeOn==1){
   float baked=max(0.,assetDensity(rotateStellar(stellarWorld(v),time)/4.8+.5));
   density=mix(density,baked,.7);
  }
  sum+=density*(.018+.25*stream+.12*threads+.035*field*profile.z*min(surfaceOptions.w,2.))*stepSize;
 }
 return sum;
}
// Spiral-like outflow: integrate a finite shell, not a painted billboard.
// Retarded time ties the rotating streamers to their earlier launch direction.
float windDensity(float r){
 return smoothstep(1.28,1.50,r)*(1.-smoothstep(1.95,2.4,r))/(r*r);
}
float windDelay(float r){
 float x=max(0.,r-1.28);
 return x/.4+1.5*(1.-exp(-3.*x));
}
float volumeWind(vec3 ray,vec3 p,float b,float time,float stopAt){
 float chord=sqrt(max(0.,2.4*2.4-dot(p,p)));
 float lo=max(-b,-chord),hi=min(chord,stopAt);
 if(hi<=lo)return 0.;
 int samples=4+3*plasmaQuality;
 float ds=(hi-lo)/float(samples),sum=0.;
 for(int i=0;i<10;i++){
  if(i>=samples)break;
  vec3 v=p+ray*(lo+(float(i)+.5)*ds);
  float r=length(v);
  if(r<=1.28||r>=2.4)continue;
  vec3 n=stellarWorld(v/r);
  float launch=time-windDelay(r);
  vec3 q=rotateStellar(n,launch);
  float twist=.42*profile.x*(r-1.28);
  float c=cos(twist),s=sin(twist);
  q=vec3(c*q.x+s*q.z,q.y,-s*q.x+c*q.z);
  vec3 seed=vec3(stellarSeed*.17);
  float base=uaStellarValueNoise(q*5.+seed);
  float stream=smoothstep(.43,.85,base);
  float clump=uaStellarValueNoise(q*12.+seed+vec3(launch*.23,0.,0.));
  float polar=.65+.35*abs(n.y);
  sum+=windDensity(r)*polar*(.007+.09*stream*stream)*(.45+.55*clump)*ds;
 }
 return sum;
}
// GPU-evaluated discrete particle kernels for transient CME packets.
 // The seed and launch epoch determine every particle, so pause is deterministic.
 float cmeParticles(vec3 ray,vec3 p,float b,float time,float stopAt){
  float sum=0.;
  int count=8+8*plasmaQuality;
  for(int j=0;j<24;j++){
   if(j>=count)break;
   float id=float(j)+stellarSeed;
   float eventId=floor(float(j)/8.)+stellarSeed;
   float phase=fract(time*.055+hash(vec3(eventId,21,5))-.025*hash(vec3(id,3,7)));
   if(phase<.04||phase>.38)continue;
   float age=clamp((phase-.04)/.34,0.,1.);
   float radius=1.12+1.24*age;
   float lat=(hash(vec3(eventId,8,23))-.5)*1.5+(hash(vec3(id,11,7))-.5)*(.08+.45*age);
   float lon=6.2831853*hash(vec3(eventId,12,4))+(time-age*.34/.055)*.035*profile.x+
      stellarSeed*.013+(hash(vec3(id,17,2))-.5)*(.12+.55*age);
   vec3 radial=vec3(cos(lat)*cos(lon),sin(lat),cos(lat)*sin(lon));
   vec3 worldPos=radius*radial;
   if(particlesOn==1){
    // Vulkan-baked 256-frame particle cache in local CME coordinates.
    float frame=age*255.,lo=floor(frame),hi=min(255.,lo+1.);
    vec4 a=texelFetch(particleAtlas,ivec2(j,int(lo)),0),baked=texelFetch(particleAtlas,ivec2(j,int(hi)),0);
    vec3 local=mix(a.xyz,baked.xyz,fract(frame));
    vec3 tangent=normalize(cross(vec3(0,1,0),radial)),side=cross(radial,tangent);
    worldPos=radial*local.y+tangent*local.x+side*local.z;
   }
   vec3 pos=vec3(dot(worldPos,rightDir),dot(worldPos,upDir),dot(worldPos,forwardDir));
   float along=dot(pos-p,ray);
   if(along+b<=0.||along>stopAt)continue;
   vec3 delta=p+ray*along-pos;
   float sigma=.014+.030*age;
   float envelope=smoothstep(.04,.09,phase)*(1.-smoothstep(.21,.38,phase));
   sum+=exp(-dot(delta,delta)/(2.*sigma*sigma))*envelope*.045;
  }
  return sum*8./float(count);
 }
 // A few optically thin magnetic-loop illustrations in fixed star coordinates.
// Evaluate the plane crossing of each arc; only off-limb emission is drawn.
// Three-dimensional strand centerlines, anchored at the two photospheric feet.
vec3 loopPoint(vec3 radial,vec3 tangent,vec3 side,float span,float height,float sway,float twist,float phase,float u,float strand){
 float a=PI*u,s=sin(a),x=span*cos(a);
 return radial*(sqrt(max(0.,1.-x*x))+height*s)+tangent*(x+span*sway*s*s)
       +side*(span*s*(twist*sin(2.*a)+strand*.15*cos(2.*a+phase)));
}
float loopFlow(float u,float time,float phase){
 float a=.5+.5*cos(2.*PI*(2.5*u-time*.72)+phase);
 float b=.5+.5*cos(2.*PI*(2.*u+time*.49)-phase*.73);
 return .32+.50*pow(a,5.)+.18*pow(b,3.);
}
// Distance to an actual 3D strand segment, not a ray/plane silhouette.
// Max across adjacent pieces avoids bright knots at tessellation joins.
float strandEmission(vec3 dir,vec3 closest,float b,vec3 radial,vec3 tangent,vec3 side,
 float span,float height,float sway,float twist,float phase,float time,float strand,int segments){
 float peak=0.;
 vec3 prev=loopPoint(radial,tangent,side,span,height,sway,twist,phase,0.,strand);
 for(int k=1;k<=20;k++){
  if(k>segments)break;
  vec3 next=loopPoint(radial,tangent,side,span,height,sway,twist,phase,float(k)/float(segments),strand);
  vec3 v=next-prev,w=prev-closest;
  vec3 vp=v-dir*dot(v,dir),wp=w-dir*dot(w,dir);
  float q=clamp(-dot(wp,vp)/max(dot(vp,vp),1e-9),0.,1.);
  vec3 pos=prev+v*q;
  float along=dot(pos-closest,dir);
  float u=(float(k-1)+q)/float(segments);
  if(along+b>0.&&length(pos)>1.0001){
   float dist=length(pos-(closest+dir*along));
   float width=max(.0025,span*(.038+.026*sin(PI*u)));
   // Wider, faint sheath around a luminous core. Footpoints fade into the disk.
   float z=dist/width,wide=z*.35;
   float envelope=smoothstep(0.,.08,u)*(1.-smoothstep(.92,1.,u));
   float emission=(.76*exp(-z*z)+.24*exp(-wide*wide))*loopFlow(u,time,phase)*envelope;
   peak=max(peak,emission);
  }
  prev=next;
 }
 return peak;
}
float prominence(vec3 ray,vec3 p,float b,float time){
 vec3 dir=stellarWorld(ray),closest=stellarWorld(p);
 float sum=0.;
 int segments=plasmaQuality==0?8:plasmaQuality==1?12:20;
 int strands=plasmaQuality==0?1:plasmaQuality==1?2:3;
 for(int j=0;j<6;j++){
  float id=float(j)+stellarSeed;
  float latitude=(hash(vec3(id,8,23))-.5)*1.5;
  float longitude=6.2831853*hash(vec3(id,12,4))+time*.035*profile.x*(1.-.24*sin(latitude)*sin(latitude))+stellarSeed*.013;
  vec3 radial=vec3(cos(latitude)*cos(longitude),sin(latitude),cos(latitude)*sin(longitude));
  vec3 tangent=normalize(cross(vec3(0,1,0),radial)),side=cross(radial,tangent);
  float span=.09+.10*hash(vec3(id,19,7));
  float shapePhase=2.*PI*hash(vec3(id,9,13));
  float height=span*(.72+.35*smoothstep(0.,1.,.5+.5*sin(time*.55+shapePhase)));
  float sway=.16*sin(time*.41+shapePhase),twist=.24*sin(time*.29+shapePhase*1.3);
  float phase=fract(time*.055+hash(vec3(id,21,5)));
  float flare=flareEnvelope(phase);
  float ejectPhase=smoothstep(.04,.31,phase);
  float ejectOpacity=smoothstep(.035,.09,phase)*(1.-smoothstep(.13,.34,phase));
  // Conservative bounding sphere skips almost all off-limb pixels before
  // the strand search, including when a loop is viewed edge-on.
  vec3 anchor=radial*(1.+height*.45),v=anchor-closest;
  float bound=span+height+.10+(ejectOpacity>0.?.42:0.);
  if(length(v-dir*dot(v,dir))>bound)continue;
  float emission=0.;
  for(int k=0;k<3;k++){
   if(k>=strands)break;
   float strand=float(k)-.5*float(strands-1);
   emission+=strandEmission(dir,closest,b,radial,tangent,side,span,height,sway,twist,shapePhase+strand*.5,time,strand,segments);
  }
  sum+=emission/float(strands)*(.65+.35*regionCycle(time*.63+shapePhase)+2.2*flare);
  if(ejectOpacity>0.){
   float e=strandEmission(dir,closest,b,radial,tangent,side,span*(1.+.38*ejectPhase),height+.36*ejectPhase,sway,twist,shapePhase,time,0.,segments);
   sum+=.65*ejectOpacity*e;
  }
 }
 return sum;
}
vec3 display(vec3 c){
 c=max(c*exp2(exposure),vec3(0.));
 c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
 return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
}
// Camera-space point spread approximation, not stellar plasma. All angles
// are deterministic, with several overlapping diffraction families rather
// than a perfectly even star-shaped sprite. Distances are in screen pixels.
vec3 photographicGlare(vec2 px){
 float strength=optics.x,scale=optics.w;
 // Scale the entire PSF, including ray lengths, with exposed flux.
 vec2 p=px/max(1.,optics.z/.92);
 float r=length(p),edge=1.-smoothstep(.76,1.,length(px)/optics.z);
 if(edge<=0.)return vec3(0.);
 vec3 tint=mix(rgb,vec3(1.),.52);
 float inner=.48*exp(-r*r/(.043*.043));
 float middle=.15*exp(-r*r/(.137*.137));
 float wide=.032*exp(-r*r/(.34*.34));
 float shoulder=.012/(1.+pow(r/.17,2.));
 // Soft central optical core, without changing the catalog's actual disc.
 float core=3.0*exp(-dot(px,px)/pow(clamp(optics.y*.55,1.4*scale,5.*scale),2.));
 float angle=atan(p.y,p.x+1e-10);
 float phase=fract(stellarSeed*.61803398875)*6.28318530718;
 // Different incommensurate-looking angular patterns give irregular lengths
 // and brightness. Fade high frequency spokes near the unresolved center.
 float s1=pow(.5+.5*cos(angle*23.+phase),10.);
 float s2=pow(.5+.5*cos(angle*37.-phase*.73),16.);
 float s3=pow(.5+.5*cos(angle*61.+phase*.37),20.);
 float anisotropy=.34+.66*pow(.5+.5*cos(angle*5.+phase*.51),2.);
 float rayFade=smoothstep(.008,.045,r);
 float rays=rayFade*( .12*s1*exp(-r*3.8)+.085*s2*exp(-r*5.0)+.054*s3*exp(-r*3.3))*anisotropy;
 // Broad weak diffraction haze plus a narrow, longer horizontal streak.
 float x=abs(p.x),y=abs(p.y);
 float horizontal=(.095*exp(-pow(y/.0055,2.))+.040*exp(-pow(y/.0018,2.)))*exp(-x*2.2)*(1.-smoothstep(.66,.91,x));
 vec3 light=tint*(inner+middle+wide+shoulder+core+rays+horizontal);
 // Restrained internal lens reflections along the camera optical axis.
 // On-axis sources do not produce displaced ghosts. No arbitrary screen
 // positions or moving random seeds.
 vec2 source=(gl_FragCoord.xy-.5*viewport-px)/max(1.,viewport.y);
 float off=length(source),ghostWeight=smoothstep(.06,.22,off)*(1.-smoothstep(.70,1.05,off));
 vec2 screenP=px/max(1.,viewport.y);
 vec2 g1=screenP+1.40*source,g2=screenP+1.95*source;
 float a=length(g1)/.022,b=length(g2)/.037;
 float ringA=(a-.78)*5.,ringB=(b-.75)*5.;
 float ghost1=exp(-a*a*2.5)*.8+exp(-ringA*ringA)*.2;
 float ghost2=exp(-b*b*3.)*.8+exp(-ringB*ringB)*.2;
 light+=ghostWeight*(vec3(.20,.80,.52)*ghost1*.018+vec3(.35,.52,1.)*ghost2*.013);
 // Shape is authored in exposed radiance; convert back for the HDR buffer.
 // The existing core photometry remains independent.
 return light*(strength*edge/max(exp2(exposure),1e-4));
}
void main(){
 float r2=dot(pixelOffset,pixelOffset);
 vec3 light;float depth=centerDepth;
 if(renderPass==2){light=photographicGlare(pixelOffset);}
 else if(discRadius>0.){
  vec3 ray=normalize(vec3((gl_FragCoord.xy-.5*viewport)/focal,1.));
  float b=dot(ray,centerRadius);vec3 p=ray*b-centerRadius;
  float h=1.-dot(p,p);
  if(insidePlasma>.5){
   if(renderPass!=1||surfaceOptions.z<.5)discard;
   // From within the shell, integrate only the visible forward segment;
   // rays pointing into the star stop at its near photosphere.
   float stopAt=(h>=0.&&b>0.)?-sqrt(h):1e6;
   float corona=volumeCorona(ray,p,b,surfaceOptions.x,stopAt);
   float wind=volumeWind(ray,p,b,surfaceOptions.x,stopAt);
   float particles=cmeParticles(ray,p,b,surfaceOptions.x,stopAt)*profile.z;
   float amount=corona+(wind+particles)*min(surfaceOptions.w,2.);
   // Smoothly hand off to the ordinary off-limb path at the shell boundary.
   float transition=1.-smoothstep(2.28,2.4,length(centerRadius));
   if(h>=0.&&b>0.)amount*=transition;
   light=rgb*min(surfaceBrightness,1.4)*amount;
   depth=max(1e-12,physicalRadius*.0005*ray.z);
  }else if(h>=0.&&b>0.){
   if(renderPass!=0)discard;
   depth=centerDepth*(b-sqrt(h))*ray.z/centerRadius.z;
   vec3 n=normalize(p-ray*sqrt(h));
   float mu=max(0.,-dot(ray,n));
   // Analytic screen-to-sphere ray differentials. At a close flyby the
   // near surface can be thousands of times more resolved than the disk estimate.
   float hitDistance=max(0.,b-sqrt(h));
   float inv=ray.z/focal;
   vec3 dx=normalDifferential(ray,n,(vec3(1,0,0)-ray*ray.x)*inv,hitDistance);
   vec3 dy=normalDifferential(ray,n,(vec3(0,1,0)-ray*ray.y)*inv,hitDistance);
   float detail=surfacePattern(stellarWorld(n),mu,stellarWorld(dx),stellarWorld(dy));
   float warm=smoothstep(-.05,.27,rgb.r-rgb.b);
   float x=1.-mu;
   float limb=1.-mix(.24,.48,warm)*x-mix(.08,.14,warm)*x*x;
   // A hot photosphere is much smoother in visible light than a solar surface.
   detail=mix(1.,detail,mix(.45,1.,warm));
   // Enhanced display mode reveals granules without changing incident irradiance.
   float level=mix(surfaceBrightness*2.7,clamp(1.7*pow(surfaceBrightness,.278),1.25,2.7),surfaceOptions.y);
   // Cooler lanes are redder; avoid painting every photosphere saturated orange.
   // Preserve the catalog-derived temperature tint, including hot blue stars.
   vec3 dye=mix(vec3(1.,.88,.72),vec3(1.,1.025,1.05),smoothstep(.60,1.30,detail));
   vec3 tint=rgb*mix(vec3(1.),dye,surfaceOptions.y*warm);
   light=tint*level*detail*limb;
  }else{
   if(renderPass==0||haloOn<.5||b<=0.)discard;
   float x=max(0.,length(p)-1.);
   if(x>=1.4)discard;
   // Smooth, faint coronal wings, not an opaque enlarged sphere.
   float halo=(.115*exp(-x*20.)+.035*exp(-x*6.)+.012*exp(-x*2.8))*(1.-smoothstep(.75,1.4,x));
   light=rgb*surfaceBrightness*halo;
   if(surfaceOptions.z>.5&&discRadius>40.){
    float coronaLOD=smoothstep(40.,85.,discRadius);
    vec3 n=rotateStellar(stellarWorld(normalize(p)),surfaceOptions.x);
    vec3 seed=vec3(stellarSeed*.17);
    // Broad radial streamers with fine, curved filaments and a soft outer edge.
    vec3 bend=vec3(n.z,-.2*n.x,-n.x)*x*.18;
    float region=uaStellarValueNoise((n+bend)*4.+seed);
    float filament=pow(uaStellarValueNoise((n+bend)*16.+seed),3.);
    float streamer=pow(region,3.)*exp(-x*4.5)*(1.-smoothstep(.32,.65,x));
    float thread=filament*exp(-x*10.)*(.45+.55*region);
    float chromosphere=.045*exp(-x*55.);
    float loops=x<.65?prominence(ray,p,b,surfaceOptions.x)*.42*surfaceOptions.w*profile.z:0.;
    float volumeLOD=smoothstep(90.,220.,discRadius);
    float volume=0.;
    if(volumeLOD>0.&&x<.65)volume=volumeCorona(ray,p,b,surfaceOptions.x,1e6);
    float corona=mix(streamer*.12+thread*.09,volume,volumeLOD)*(1.-smoothstep(.48,.65,x));
    float windLOD=smoothstep(75.,180.,discRadius);
    float wind=0.;
    if(windLOD>0.&&surfaceOptions.w>0.)
     wind=(volumeWind(ray,p,b,surfaceOptions.x,1e6)+cmeParticles(ray,p,b,surfaceOptions.x,1e6)*profile.z)*windLOD*min(surfaceOptions.w,2.)*(.45+.55*profile.z);
    light+=rgb*min(surfaceBrightness,2.)*coronaLOD*(1.9*corona+1.5*chromosphere+loops+1.4*wind);
   }
  }
 }else if(type>.5&&type<2.5){
  light=rgb*optics.x*exp(-r2/(2.*optics.y*optics.y));
 }else{
  float wing=optics.w;
  float core=(1.-.16*wing)*gauss(r2,optics.y);
  float halo=wing*(.13*gauss(r2,optics.z)+.03*gauss(r2,optics.z*1.6));
  float support=max(3.2*optics.y,wing>0.?3.7*optics.z:0.);
  float fraction=sqrt(r2)/support;
  if(fraction>=1.)discard;
  float window=1.-smoothstep(.74,1.,fraction);
  light=rgb*optics.x*(core+halo)*window;
 }
 if(max(light.r,max(light.g,light.b))<.000015)discard;
 // A logarithmic camera-relative depth lets opaque photospheres occlude background points.
 gl_FragDepth=clamp((log2(max(depth,1e-12))+40.)/80.,0.,.999999);
 // Float framebuffer receives linear radiance; fallback maps each source to SDR.
 outColor=vec4(linearOutput>.5?light:display(light),1.);
}
)GLSL";
}
void StarGpu::init(){
 if(ready_||fallback_)return;
 
 try{
 shader_=rlLoadShaderCode(vs,fs);
 if(!shader_||shader_==rlGetShaderIdDefault()){shader_=0;throw std::runtime_error("Native star GLSL compilation failed");}
 const char* names[]={"cameraHigh","cameraLow","forwardDir","rightDir","upDir","viewport","focal","haloOn","linearOutput","exposure","renderPass","surfaceOptions","plasmaQuality","glareIds","glareWeights"};
 for(int i=0;i<15;++i){uniforms_[i]=rlGetLocationUniform(shader_,names[i]);if(uniforms_[i]<0)throw std::runtime_error("Missing native star shader uniform");}
 vao_=rlLoadVertexArray();if(!vao_||!rlEnableVertexArray(vao_))throw std::runtime_error("OpenGL vertex arrays unavailable");
 constexpr float corners[]={-1,-1,1,-1,1,1,-1,-1,1,1,-1,1};
 quad_=rlLoadVertexBuffer(corners,sizeof(corners),false);
 rlEnableVertexBuffer(quad_);rlSetVertexAttribute(0,2,RL_FLOAT,false,2*sizeof(float),0);rlEnableVertexAttribute(0);
 instances_=rlLoadVertexBuffer(nullptr,capacity*sizeof(Instance),true);
 if(!quad_||!instances_)throw std::runtime_error("Cannot allocate native star buffers");
 rlEnableVertexBuffer(instances_);
 auto attr=[](int index,int count,int offset){rlSetVertexAttribute(index,count,RL_FLOAT,false,sizeof(Instance),offset);rlEnableVertexAttribute(index);rlSetVertexAttributeDivisor(index,1);};
 attr(1,3,offsetof(Instance,hi));attr(2,3,offsetof(Instance,lo));attr(3,3,offsetof(Instance,color));attr(4,4,offsetof(Instance,properties));attr(5,1,offsetof(Instance,seed));attr(6,3,offsetof(Instance,profile));
 rlDisableVertexArray();rlDisableVertexBuffer();ready_=true;
 observedDetail_=loadFloatAsset("photosphere.uaf");
 if(observedDetail_.id){
  SetTextureWrap(observedDetail_,TEXTURE_WRAP_REPEAT);
  GenTextureMipmaps(&observedDetail_);
  SetTextureFilter(observedDetail_,observedDetail_.mipmaps>1?TEXTURE_FILTER_TRILINEAR:TEXTURE_FILTER_BILINEAR);
  TraceLog(LOG_INFO,"Stellar observation texture: %dx%d, %d mip levels",observedDetail_.width,observedDetail_.height,observedDetail_.mipmaps);
 }
 plasmaVolume_=loadFloatAsset("plasma.uaf",512,512);
 particleAtlas_=loadFloatAsset("particles.uaf",24,256);
 microDetail_=loadMicroAsset("microstructure.uag");
 TraceLog(LOG_INFO,"Stellar photographic GLSL ready");
 }catch(const std::exception& e){
  rlDisableVertexArray();rlDisableVertexBuffer();release();fallback_=true;
  TraceLog(LOG_WARNING,"Stellar compatibility renderer active: %s",e.what());
 }
}
StarGpu::~StarGpu(){release();}
void StarGpu::release() noexcept{
 if(vao_)rlUnloadVertexArray(vao_);
 if(quad_)rlUnloadVertexBuffer(quad_);
 if(instances_)rlUnloadVertexBuffer(instances_);
 if(shader_&&shader_!=rlGetShaderIdDefault())rlUnloadShaderProgram(shader_);
 for(auto* texture:{&observedDetail_,&plasmaVolume_,&particleAtlas_,&microDetail_}){if(texture->id)UnloadTexture(*texture);*texture={};}
 for(auto& cache:fallbackSurfaces_){if(cache.texture.id)UnloadTexture(cache.texture);cache={};}
 vao_=quad_=instances_=shader_=0;ready_=false;resident_.clear();glareFluxAtOnePc_.clear();
}
void StarGpu::draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure,bool glareOnly,double glareVisibility){
 glareActive_=false;
 if(ids.empty()||w<=0||h<=0)return;
 if(forceCompatibility_){drawFallback(objects,ids,cam,w,h,model,linear,halos,exposure,glareOnly,glareVisibility);return;}
 init();if(fallback_||ids.size()>capacity){drawFallback(objects,ids,cam,w,h,model,linear,halos,exposure,glareOnly,glareVisibility);return;}
 if(ids!=resident_||model!=residentModel_){
  std::vector<Instance> data;data.reserve(ids.size());
  glareFluxAtOnePc_.clear();glareFluxAtOnePc_.reserve(ids.size());
  for(auto id:ids){const auto& o=objects.at(id);auto p=splitPosition(o.position);
   const bool star=o.kind==Kind::star,galaxy=o.kind==Kind::galaxy;
   Vec col=markerTint(o);
   double mag=star?absoluteDisplayMagnitude(o):99.,radius=star&&o.modelPopulation<=0?estimatedRadiusPc(o):0.,temp=stellarTemperature(o);
   double type=star?0.:galaxy?1.:2.;
   if(model){
    // Deterministic illustrative stellar population, never added to the observed catalog.
    unsigned seed=unsigned(id)*747796405u+2891336453u;seed=(seed^(seed>>16))*2246822519u;
    double u=double(seed&65535u)/65535.;col=stellarColor(3000+11000*u*u);
    mag=8.+7.*std::sqrt(1.-u);radius=0.;type=3.;
   }
   glareFluxAtOnePc_.push_back(star&&!model&&o.modelPopulation<=0?stellarGlareFluxAtOnePc(mag):0.);
   Instance a{};for(int k=0;k<3;++k){a.hi[k]=p.hi[k];a.lo[k]=p.lo[k];}
   a.color[0]=float(col.x);a.color[1]=float(col.y);a.color[2]=float(col.z);
   a.properties[0]=float(mag);a.properties[1]=float(radius);
   a.properties[2]=float(std::clamp(1.0*std::pow(std::max(2500.,temp)/solarTemperature,1.15),.55,2.4));
   a.properties[3]=float(type);a.seed=float(stellarSeed(o)%4093u);
   auto profile=stellarVisualProfile(o);a.profile[0]=float(profile.rotation);a.profile[1]=float(profile.cellScale);a.profile[2]=float(profile.magnetic);data.push_back(a);
  }
  if(!data.empty())rlUpdateVertexBuffer(instances_,data.data(),int(data.size()*sizeof(Instance)),0);
  resident_=ids;residentModel_=model;++uploads_;
 }
 if(ids.empty()||w<=0||h<=0)return;
 const auto c=splitPosition(cam.position);
 auto f=cam.forward(),r=cam.right(),u=cam.up();
 const float forward[]={float(f.x),float(f.y),float(f.z)},right[]={float(r.x),float(r.y),float(r.z)},up[]={float(u.x),float(u.y),float(u.z)};
 const float viewport[]={float(w),float(h)},focal=float(h/(2*std::tan(pi/6)));
 bool hasDisc=false;
 if(!model){const double focalPx=h/(2*std::tan(pi/6));for(auto id:ids){const auto& o=objects[id];if(o.kind!=Kind::star||o.modelPopulation>0)continue;Vec d=o.position-cam.position;double z=d.dot(cam.forward()),radius=estimatedRadiusPc(o);if(z>0&&d.length()>radius&&radius*focalPx/z>=resolvedStarPixels){hasDisc=true;break;}}}
 // Select only the two brightest visible, unresolved stellar sources.
 // Flux at one parsec was cached on the instance upload. Avoid logarithms
 // and exponentiation per catalog object in this per-frame selection.
 float glareIds[]={-1.f,-1.f},glareWeights[]={0.f,0.f};double scores[]={0.,0.};
 if(halos&&!model&&glareFluxAtOnePc_.size()==ids.size()){
  double scale=std::clamp(h/1080.,.65,2.);
  for(std::size_t k=0;k<ids.size();++k){
   if(glareFluxAtOnePc_[k]<=0.)continue;
   const auto& o=objects[ids[k]];Vec delta=o.position-cam.position;
   double d2=delta.dot(delta);
   if(!(d2>1e-24))continue;
   double flux=stellarExposedFlux(glareFluxAtOnePc_[k],d2,exposure);
   if(flux<=1200.)continue;
   double z=delta.dot(f);if(z<=1e-12)continue;
   double radius=estimatedRadiusPc(o);
   if(radius>0.&&d2<=radius*radius)continue;
   double projected=radius*focal/z;
   double strength=stellarGlareStrength(flux,projected,scale)*std::clamp(glareVisibility,0.,1.);
   // Local Sun is a guaranteed optical candidate when actually visible.
   double score=strength*(o.id=="Sun"?2.:1.);
   if(score<=0.||score<scores[1])continue;
   double x=delta.dot(r)*focal/z,y=delta.dot(u)*focal/z;
   // Do not generate optical ghosts from unobserved, offscreen sources.
   if(std::abs(x)>=w*.5||std::abs(y)>=h*.5)continue;
   float weight=float(strength*(o.id=="Sun"?1.35:1.));
   if(score>scores[0]){scores[1]=scores[0];glareIds[1]=glareIds[0];glareWeights[1]=glareWeights[0];scores[0]=score;glareIds[0]=float(k);glareWeights[0]=weight;}
   else if(score>scores[1]){scores[1]=score;glareIds[1]=float(k);glareWeights[1]=weight;}
  }
 }
 // rlSetBlendMode may flush raylib's batch and change GL program/VAO.
 // Always set the raw program and uniforms AFTER blend-state transitions.
 rlDrawRenderBatchActive();
 auto pass=[&](int mode){
  rlSetBlendMode(mode==0?BLEND_ALPHA:BLEND_ADDITIVE);
  if(mode==0)rlDisableColorBlend();else rlEnableColorBlend();
  if(hasDisc&&mode!=2){rlEnableDepthTest();if(mode==0)rlEnableDepthMask();else rlDisableDepthMask();}else rlDisableDepthTest();
  rlEnableShader(shader_);
  rlSetUniform(uniforms_[0],c.hi.data(),RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[1],c.lo.data(),RL_SHADER_UNIFORM_VEC3,1);
  rlSetUniform(uniforms_[2],forward,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[3],right,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[4],up,RL_SHADER_UNIFORM_VEC3,1);
  rlSetUniform(uniforms_[5],viewport,RL_SHADER_UNIFORM_VEC2,1);rlSetUniform(uniforms_[6],&focal,RL_SHADER_UNIFORM_FLOAT,1);
  float halo=halos?1.f:0.f,lin=linear?1.f:0.f,ev=float(exposure);
  rlSetUniform(uniforms_[7],&halo,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[8],&lin,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[9],&ev,RL_SHADER_UNIFORM_FLOAT,1);
  rlSetUniform(uniforms_[10],&mode,RL_SHADER_UNIFORM_INT,1);rlSetUniform(uniforms_[11],surface_.data(),RL_SHADER_UNIFORM_VEC4,1);
  rlSetUniform(uniforms_[12],&plasmaQuality_,RL_SHADER_UNIFORM_INT,1);
  rlSetUniform(uniforms_[13],glareIds,RL_SHADER_UNIFORM_VEC2,1);
  rlSetUniform(uniforms_[14],glareWeights,RL_SHADER_UNIFORM_VEC2,1);
  const Texture2D assets[]={observedDetail_,plasmaVolume_,particleAtlas_,microDetail_};
  const char* samplers[]={"observedDetail","plasmaVolume","particleAtlas","microDetail"};
  const char* flags[]={"observedOn","volumeOn","particlesOn","microOn"};
  for(int i=0;i<4;++i){
   int slot=i+1,on=assets[i].id?1:0;
   rlSetUniform(rlGetLocationUniform(shader_,flags[i]),&on,RL_SHADER_UNIFORM_INT,1);
   rlSetUniform(rlGetLocationUniform(shader_,samplers[i]),&slot,RL_SHADER_UNIFORM_INT,1);
   rlActiveTextureSlot(slot);rlEnableTexture(assets[i].id);
  }
  rlActiveTextureSlot(0);
  rlEnableVertexArray(vao_);rlDrawVertexArrayInstanced(0,6,int(ids.size()));rlDisableVertexArray();rlDisableShader();
  for(int i=1;i<=4;++i){rlActiveTextureSlot(i);rlDisableTexture();}rlActiveTextureSlot(0);
 };
 if(!glareOnly){if(hasDisc)pass(0);pass(1);}if(glareIds[0]>=0.f){pass(2);glareActive_=true;}
 rlEnableColorBlend();rlSetBlendMode(BLEND_ALPHA);rlEnableDepthMask();rlDisableDepthTest();
}
bool StarGpu::drawFallbackSurface(const Object& star,const Camera& cam,int w,int h,bool linear,double exposure){
 const double physical=estimatedRadiusPc(star);
 const auto seed=stellarSeed(star);
 const auto tint=stellarTint(star),right=cam.right(),up=cam.up(),forward=cam.forward();
 Vec delta=(star.position-cam.position)/physical;
 Vec center{delta.dot(right),delta.dot(up),delta.dot(forward)};
 if(center.length()<=1.||center.z<=0.)return false;
 auto bounds=bodyBounds(center,1.,w,h);if(!bounds)return false;
 double x0=std::floor(bounds->x0),y0=std::floor(bounds->y0),width=std::ceil(bounds->x1)-x0,height=std::ceil(bounds->y1)-y0;
 int size=stellarSurfaceResolution(std::max(width,height),plasmaQuality_);
 auto profile=stellarVisualProfile(star);
 double gain=linear?1.:std::exp2(exposure);
 double focal=h/(2*std::tan(pi/6));
 double disc=focal/center.z;
 double fine=stellarDetailWeight(disc,1.,65.,180.);
 double brightness=std::clamp(std::pow(std::max(2500.,stellarTemperature(star))/solarTemperature,1.15),.55,2.4);
 auto it=std::find_if(fallbackSurfaces_.begin(),fallbackSurfaces_.end(),[&](const auto& c){return c.texture.id&&c.seed==seed;});
 if(it==fallbackSurfaces_.end())it=std::min_element(fallbackSurfaces_.begin(),fallbackSurfaces_.end(),[](const auto& a,const auto& b){return a.used<b.used;});
 auto& cache=*it;cache.used=++fallbackFrame_;
 const std::array<double,18> view{right.x,right.y,right.z,up.x,up.y,up.z,forward.x,forward.y,forward.z,center.x,center.y,center.z,x0,y0,width,height,double(w),double(h)};
 // During manual movement use a bounded preview and refine once the camera
 // settles. A frozen camera never rebuilds geometry just for animation.
 double now=GetTime();
 if(cache.texture.id&&cache.seed==seed){
  if(cache.view!=view)cache.lastViewMotion=now;
  if(now-cache.lastViewMotion<.18)size=std::min(size,384);
 }else cache.lastViewMotion=-1e9;
 // Bound the large CPU cache to one per renderer. Other stars can rebuild
 // their smaller caches when revisited; avoid retaining 100+ MiB each.
 if(size>1024)for(auto& old:fallbackSurfaces_){
  if(&old!=&cache&&old.texture.width>1024){UnloadTexture(old.texture);old={};}
 }
 double hz=size>1024?1.:size>768?2.:size>384?4.:size>256?8.:15.;
 double time=std::floor(double(surface_[0])*profile.rotation*hz)/hz;
 const std::array<double,25> parameters{right.x,right.y,right.z,up.x,up.y,up.z,
  forward.x,forward.y,forward.z,tint.x,tint.y,tint.z,time,surface_[1],surface_[3],fine,
  center.x,center.y,center.z,x0,y0,width,height,focal,brightness};
 if(!cache.texture.id||cache.seed!=seed||cache.parameters!=parameters||cache.view!=view||cache.gain!=gain||cache.linear!=linear||cache.texture.width!=size){
  const bool detail=surface_[1]>.5f;
  double warm=smoothUnit((tint.x-tint.z+.05)/.32);
  std::size_t count=std::size_t(size)*size;
  if(cache.view!=view||cache.geometry.size()!=count||cache.parameters[23]!=focal){
   cache.geometry.assign(count,{});++fallbackGeometryBuilds_;
   double pixelWidth=std::max(width,height)/size/focal*center.length();
   stellarParallelRows(size,[&](int first,int last){
   for(int row=first;row<last;++row)for(int col=0;col<size;++col){
    double x=x0+(col+.5)*width/size,y=y0+(row+.5)*height/size;
    Vec ray=Vec{(x-w*.5)/focal,(h*.5-y)/focal,1}.unit();
    auto hit=compatibilitySphereHit(center,ray,pixelWidth);if(!hit)continue;
    double near=ray.dot(center);Vec impact=ray*near-center;
    double distance=std::max(0.,near-std::sqrt(std::max(0.,1.-impact.dot(impact))));
    double localRadius=stellarLocalRadius(ray,hit->normal,distance,focal,width/size,height/size);
    auto n=hit->normal;n=right*n.x+up*n.y+forward*n.z;
    cache.geometry[std::size_t(row)*size+col]={float(n.x),float(n.y),float(n.z),float(hit->mu),float(hit->coverage),float(localRadius)};
   }
   });
   cache.view=view;
  }
  cache.pixels.assign(count,{0,0,0,0});
  // Local resolution is computed per cached texel, not by the full disk.
  const double temp=stellarTemperature(star),contrast=stellarGranulationContrast(temp)/.30;
  const double level=linear?(detail?.88:1.):(detail?stellarDisplayRadiance(temp):brightness*2.7);
  stellarParallelRows(size,[&](int first,int last){
  for(std::size_t i=std::size_t(first)*size;i<std::size_t(last)*size;++i){
   const auto& g=cache.geometry[i];if(g.coverage<=0)continue;
   Vec n{g.x,g.y,g.z};double alpha=g.coverage,mu=g.mu;
   double limb=std::lerp(1.,stellarLimbDarkening(mu,warm),std::lerp(.57,.85,warm));
   double actualRadius=g.localRadius,pixelRadius=actualRadius/profile.cellScale;
   double localFine=stellarDetailWeight(pixelRadius,1.,65.,180.);
   double micro=stellarDetailWeight(pixelRadius,1.,85.,125.);
   auto sample=compatibilityPhotosphere(n,seed,time,localFine,surface_[3]*profile.magnetic,mu,micro,profile.cellScale,actualRadius);
   double lane=sample.lane,heat=sample.heat;
   double pattern=std::lerp(.94,detail?heat:.92+.08*lane,stellarDetailWeight(pixelRadius,1.,24.,65.));
   pattern=std::lerp(1.,pattern,contrast);
   double energy=limb*pattern*level;
   double hot=detail?warm*smoothUnit((pattern-.55)/.75):0.,dye=detail?warm:0.;
   cache.pixels[i]={displayByte(tint.x*energy,gain,linear),
    displayByte(tint.y*energy*(1.-dye*.12+hot*.145),gain,linear),
    displayByte(tint.z*energy*(1.-dye*.28+hot*.33),gain,linear),
    static_cast<unsigned char>(alpha*255.+.5)};
  }
  });
  rlDrawRenderBatchActive();
  if(cache.texture.id&&cache.texture.width!=size){UnloadTexture(cache.texture);cache.texture={};}
  if(cache.texture.id)UpdateTexture(cache.texture,cache.pixels.data());
  else{Image image{cache.pixels.data(),size,size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};cache.texture=LoadTextureFromImage(image);if(!cache.texture.id)return false;SetTextureFilter(cache.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(cache.texture,TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Stellar CPU photosphere cache: %dx%d",size,size);}
  cache.parameters=parameters;cache.seed=seed;cache.gain=gain;cache.linear=linear;
 }
 lastFallbackResolution_=size;
 DrawTexturePro(cache.texture,{0,0,float(size),float(size)},{float(x0),float(y0),float(width),float(height)},{0,0},0,WHITE);
 return true;
}
void StarGpu::drawFallbackCorona(const Object& star,const Camera& cam,int w,int h,bool linear,double exposure){
 double radius=estimatedRadiusPc(star);
 if(!(radius>0)||surface_[3]<=0)return;
 Vec observer=(cam.position-star.position)/radius;
 const Vec forward=cam.forward(),right=cam.right(),up=cam.up();
 double focal=h/(2*std::tan(pi/6)),depth=-observer.dot(forward);
 double pixels=focal/std::max(depth,1e-6);
 if(pixels<40||observer.length()<=1.)return;
 double scale=std::clamp(pixels/150.,.65,3.);
 double gain=linear?1.:std::exp2(exposure);
 auto tint=stellarTint(star);auto seed=stellarSeed(star);
 auto profile=stellarVisualProfile(star);
 double time=surface_[0]*profile.rotation;
 // Draw in additive mode, using only segments whose rays miss the disk.
 auto project=[&](Vec p)->std::optional<Vector2>{
  if(!prominenceOffLimb(observer,p))return {};
  Vec d=p-observer;double z=d.dot(forward);if(z<=.001)return {};
  double x=w*.5+d.dot(right)*focal/z,y=h*.5-d.dot(up)*focal/z;
  if(x < -64||x>w+64||y < -64||y>h+64)return {};
  return Vector2{float(x),float(y)};
 };
 for(int i=0;i<8;++i){
  auto loop=stellarProminence(seed,i,time);
  double phase=time*.055+double((seed+unsigned(i)*37u)%101u)/101.;
  double flare=stellarFlareEnvelope(phase);
  double energy=.18*loop.pulse*surface_[3]*profile.magnetic*(1.+2.2*flare)*smoothUnit((pixels-40.)/45.);
  Color core{displayByte(tint.x*energy,gain,linear),displayByte(tint.y*energy*.68,gain,linear),displayByte(tint.z*energy*.46,gain,linear),255};
  Color glow{core.r,core.g,core.b,50};
  auto arc=[&](const Prominence& shape,Color soft,Color bright,double strand,double weight){
   int segments=plasmaQuality_==0?32:plasmaQuality_==1?48:64;
   auto prev=project(prominencePoint(shape,0.,strand));
   for(int j=1;j<=segments;++j){
    double u=double(j)/segments,mid=(j-.5)/segments;
    auto p=project(prominencePoint(shape,u,strand));
    if(prev&&p&&prominenceOffLimb(observer,prominencePoint(shape,mid,strand))){
     double flow=prominenceFlow(mid,time,shape.phase+strand*.5)*weight;
     Color sheath=soft,filament=bright;
     sheath.a=static_cast<unsigned char>(soft.a*flow);
     filament.a=static_cast<unsigned char>(bright.a*flow);
     DrawLineEx(*prev,*p,float(5.5*scale),Color{sheath.r,sheath.g,sheath.b,static_cast<unsigned char>(sheath.a/2)});
     DrawLineEx(*prev,*p,float(3.0*scale),sheath);
     DrawLineEx(*prev,*p,float(std::max(1.,1.4*scale)),filament);
    }
    prev=p;
   }
  };
  int strands=plasmaQuality_+1;
  for(int k=0;k<strands;++k)arc(loop,glow,core,k-.5*(strands-1),1./strands);
  double opacity=stellarEjectionOpacity(phase);
  if(opacity>0.){
   auto ejected=stellarEjection(loop,phase);
   Color soft=glow,bright=core;
   soft.a=static_cast<unsigned char>(50.*opacity);
   bright.a=static_cast<unsigned char>(100.*opacity);
   arc(ejected,soft,bright,0.,1.);
  }
 }
 // Sparse, low-cost tracers are an illustrative CPU alternative to ray integration.
 double windLOD=smoothUnit((pixels-75.)/105.);
 if(windLOD>0.)for(int i=0;i<16+16*plasmaQuality_;++i){
  auto loop=stellarProminence(seed,i,0.);
  double latitude=std::asin(std::clamp(loop.radial.y,-1.,1.));
  double longitude=std::atan2(loop.radial.z,loop.radial.x);
  double phase=time*.08+double((seed+unsigned(i)*37u)%101u)/101.;
  phase-=std::floor(phase);
  double r=windInnerRadius+(windOuterRadius-windInnerRadius)*phase;
  double launch=stellarWindPhase(r,time);
  double angle=longitude+.035*launch;
  double length=.12*stellarWindSpeed(r)/.4;
  double tail=std::max(windInnerRadius,r-length);
  auto a=project(stellarWindPoint(latitude,angle,tail,profile.rotation));
  auto b=project(stellarWindPoint(latitude,angle,r,profile.rotation));
  if(!a||!b||!prominenceOffLimb(observer,stellarWindPoint(latitude,angle,(r+tail)*.5,profile.rotation)))continue;
  double e=.15*stellarWindDensity(r)*windLOD*std::min(double(surface_[3]),2.)*(.45+.55*profile.magnetic);
  Color c{displayByte(tint.x*e,gain,linear),displayByte(tint.y*e,gain,linear),displayByte(tint.z*e,gain,linear),110};
  DrawLineEx(*a,*b,float(std::max(.75,scale*.65)),c);
 }
}
void StarGpu::drawFallback(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure,bool glareOnly,double glareVisibility){
 // No custom GLSL, VAO, or float-buffer requirement. Keep bright cores and
 // approximate optical wings with raylib's already initialized default shader.
 const double focal=h/(2*std::tan(pi/6)),scale=std::clamp(h/1080.,.65,2.);
 const double gain=linear?1.:std::exp2(exposure);
 auto color=[](Vec c,double energy){
  auto byte=[&](double v){return static_cast<unsigned char>(std::clamp(v*energy,0.,1.)*255+.5);};
  return Color{byte(c.x),byte(c.y),byte(c.z),255};
 };
 // Compatibility path uses painter ordering only when a resolved disc is present.
 bool resolved=false;
 for(auto id:ids){const auto& o=objects.at(id);if(o.kind!=Kind::star||model||o.modelPopulation>0)continue;double z=(o.position-cam.position).dot(cam.forward());if(z>0&&estimatedRadiusPc(o)*focal/z>=resolvedStarPixels){resolved=true;break;}}
 std::vector<std::size_t> sorted;
 if(resolved){sorted=ids;std::sort(sorted.begin(),sorted.end(),[&](auto a,auto b){return (objects[a].position-cam.position).dot(cam.forward())>(objects[b].position-cam.position).dot(cam.forward());});}
 BeginBlendMode(BLEND_ADDITIVE);
 for(auto id:resolved?sorted:ids){
  const auto& o=objects.at(id);auto p=cam.project(o.position,w,h);if(!p)continue;
  double dist=(o.position-cam.position).length();
  bool star=o.kind==Kind::star;Vec tint=markerTint(o);
  double mag=star?apparentMagnitudeAt(absoluteDisplayMagnitude(o),dist):10.;
  if(model)mag=12.+5*std::log10(std::max(.1,dist));
  double flux=stellarPointEnergy(1.6*visualFluxRatio(mag-10)*gain);
  double physical=star&&!model&&o.modelPopulation<=0?estimatedRadiusPc(o):0.;
  if(physical>0&&dist<=physical)continue;
  double disc=physical*focal/p->depth;
  bool opaque=disc>=resolvedStarPixels;
  float radius=float(std::clamp(opaque?disc/std::sqrt(std::max(.01,1.-std::pow(physical/dist,2))):.75*scale,.75,2.*std::max(w,h)));
  float halo=float(std::clamp(2.+std::log2(1.+flux),2.,12.)*scale);
  if(!opaque&&(p->x < -radius-halo||p->x > w+radius+halo||p->y < -radius-halo||p->y > h+radius+halo))continue;
  if(opaque){Vec d=o.position-cam.position;Vec c{d.dot(cam.right()),d.dot(cam.up()),d.dot(cam.forward())};if(!bodyBounds(c,physical,w,h))continue;}
  Vector2 center{float(p->x),float(p->y)};
  if(halos&&star&&o.id=="Sun"&&!model&&p->x>=0&&p->x<w&&p->y>=0&&p->y<h){
   double strength=stellarGlareStrength(stellarExposedFlux(stellarGlareFluxAtOnePc(absoluteDisplayMagnitude(o)),dist*dist,exposure),disc,scale)*std::clamp(glareVisibility,0.,1.);
   if(strength>0.){
    const Color edge{0,0,0,0};Vec glow=tint*.48+Vec{1,1,1}*.52;
    double extent=stellarGlareExtent(strength*1.35,h);
    for(auto band:{std::pair{.65,.055},std::pair{.31,.17},std::pair{.13,.36}})DrawCircleGradient(int(p->x),int(p->y),float(extent*band.first),color(glow,band.second*strength),edge);
    // Lightweight optical approximation when GLSL is disabled.
    DrawLineEx({center.x-float(extent*.62),center.y},{center.x+float(extent*.62),center.y},float(std::max(1.,scale)),color(glow,.10*strength));
    glareActive_=true;
   }
  }
  if(glareOnly)continue;
  if(halos&&opaque&&surface_[2]>.5f){
   const Color edge{0,0,0,0};
   double pulse=.88+.12*std::sin(double(surface_[0])*.65+double(stellarSeed(o)%17u));
   DrawCircleGradient(int(p->x),int(p->y),radius*1.20f,color(tint,.55*pulse),edge);
   DrawCircleGradient(int(p->x),int(p->y),radius*1.55f,color(tint,.25*pulse),edge);
   DrawCircleGradient(int(p->x),int(p->y),radius*2.0f,color(tint,.085*pulse),edge);
  }
  if(halos&&flux>.5){Color edge=color(tint,0);edge.a=0;Color core=color(tint,std::min(.55,flux*.06));DrawCircleGradient(int(p->x),int(p->y),radius+halo,core,edge);}
  if(opaque){
   // Opaque disc must replace far sources, even in safe mode.
   EndBlendMode();
   if(!drawFallbackSurface(o,cam,w,h,linear,exposure)){
    double brightness=std::clamp(gain,.2,1.);
    DrawCircleGradient(int(p->x),int(p->y),radius,color(tint,.88*brightness),color(tint,.23*brightness));
   }
   BeginBlendMode(BLEND_ADDITIVE);
   if(halos&&surface_[2]>.5f)drawFallbackCorona(o,cam,w,h,linear,exposure);
  }else DrawCircleV(center,radius,color(tint,std::clamp(flux*.35,.035,1.)));
 }
 EndBlendMode();
}
}
