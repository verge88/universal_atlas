#include "atlas/terrain_path_gpu.hpp"
#include "atlas/materials.hpp"
#include "atlas/body_visual.hpp"
#include "rlgl.h"
#include <algorithm>
#include <limits>
namespace ua {
namespace {
constexpr int dataWidth=1024;
constexpr const char* traceFS=R"GLSL(#version 330 core
uniform sampler2D texture0,triangleData,nodeData,surfaceMap,orbitalAtlas,orbitalTable;
uniform int orbitalOn,orbitalDepth,orbitalColumns;
uniform vec3 cameraPos,forwardDir,rightDir,upDir,anchorRadius,sun,skyTint;
uniform vec3 extraDir[4],extraRgb[4];
uniform vec2 viewport;
uniform float invRadius,solarFlux,sunAngle,skyStrength,mapOn,planetProfile,waveClock,inspectionFill;
uniform vec3 waveWind;
uniform vec3 materialOrigin;
uniform int sampleCount,maxBounces,reflectedOn,guideMode;
out vec4 finalColor;
const float PI=3.141592653589793;
uint state;
float rnd(){state=state*747796405u+2891336453u;uint w=((state>>((state>>28u)+4u))^state)*277803737u;w=(w>>22u)^w;return float(w>>8u)/16777216.;}
vec4 data(sampler2D t,int i){return texelFetch(t,ivec2(i%1024,i/1024),0);}
float boxHit(vec3 o,vec3 inv,vec3 lo,vec3 hi,float limit){
 vec3 a=(lo-o)*inv,b=(hi-o)*inv,mn=min(a,b),mx=max(a,b);
 float near=max(0.,max(mn.x,max(mn.y,mn.z))),far=min(limit,min(mx.x,min(mx.y,mx.z)));
 return far>=near?near:1e30;
}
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
vec3 waveVertex(vec3 p,float spacing){
 return p+normalize(anchorRadius+p*invRadius)*waveHeight(materialOrigin+p,waveClock,spacing);
}
void trianglePositions(int i,out vec3 a,out vec3 b,out vec3 c){
 a=data(triangleData,i).xyz;b=data(triangleData,i+1).xyz;c=data(triangleData,i+2).xyz;
 if(data(triangleData,i+3).w>.5){
  float spacing=max(length(b-a),max(length(c-a),length(c-b)));
  a=waveVertex(a,spacing);b=waveVertex(b,spacing);c=waveVertex(c,spacing);
 }
}
struct Hit{int id;float t;vec2 uv;};
Hit trace(vec3 o,vec3 d,float limit){
 Hit hit=Hit(-1,limit,vec2(0));
 vec3 inv=1./(max(abs(d),vec3(1e-15))*mix(vec3(-1.),vec3(1.),step(vec3(0.),d)));
 int stack[48];int top=1;stack[0]=0;
 for(int visit=0;visit<4096;visit++){
  if(top<=0)break;
  int index=stack[--top];vec4 lo=data(nodeData,index*2),hi=data(nodeData,index*2+1);
  if(boxHit(o,inv,lo.xyz,hi.xyz,hit.t)>=1e29)continue;
  int first=int(lo.w+.5),count=int(hi.w+.5);
  if(count==0){
   if(top+2>=48)break;
   vec4 a0=data(nodeData,first*2),a1=data(nodeData,first*2+1),b0=data(nodeData,(first+1)*2),b1=data(nodeData,(first+1)*2+1);
   float ta=boxHit(o,inv,a0.xyz,a1.xyz,hit.t),tb=boxHit(o,inv,b0.xyz,b1.xyz,hit.t);
   if(ta<tb){if(tb<1e29)stack[top++]=first+1;if(ta<1e29)stack[top++]=first;}
   else{if(ta<1e29)stack[top++]=first;if(tb<1e29)stack[top++]=first+1;}
   continue;
  }
  for(int j=0;j<4;j++){
   if(j>=count)break;int id=first+j,i=id*6;
   vec3 a,b,c;trianglePositions(i,a,b,c);vec3 e1=b-a,e2=c-a;
   vec3 p=cross(d,e2);float det=dot(e1,p);
   if(abs(det)<1e-12)continue;vec3 s=o-a;float u=dot(s,p)/det;
   if(u<0.||u>1.)continue;vec3 q=cross(s,e1);float v=dot(d,q)/det,t=dot(e2,q)/det;
   if(v<0.||u+v>1.||t<=.00001||t>=hit.t)continue;
   hit=Hit(id,t,vec2(u,v));
  }
 }
 return hit;
}
vec3 around(vec3 n,float s,float c,float phi){
 vec3 u=normalize(cross(abs(n.y)<.9?vec3(0,1,0):vec3(1,0,0),n));
 return normalize(n*c+s*(u*cos(phi)+cross(n,u)*sin(phi)));
}
vec3 sampleCosine(vec3 n){float r=rnd();return around(n,sqrt(r),sqrt(1.-r),2.*PI*rnd());}
vec3 sunSample(){float m=rnd()*sunAngle*sunAngle*.5;return around(sun,sqrt(max(0.,m*(2.-m))),1.-m,2.*PI*rnd());}
vec3 cubeUV(vec3 p){
 vec3 a=abs(p);vec2 uv;float face;
 if(a.x>=a.y&&a.x>=a.z){face=p.x>=0.?0.:1.;uv=vec2(p.x>=0.?-p.z:p.z,p.y)/max(a.x,1e-8);}
 else if(a.y>=a.z){face=p.y>=0.?2.:3.;uv=vec2(p.x,p.y>=0.?-p.z:p.z)/max(a.y,1e-8);}
 else{face=p.z>=0.?4.:5.;uv=vec2(p.z>=0.?p.x:-p.x,p.y)/max(a.z,1e-8);}
 return vec3(clamp(uv*.5+.5,vec2(0.),vec2(.99999994)),face);
}
uint pageHash(uint x){x^=x>>16u;x*=0x7feb352du;x^=x>>15u;x*=0x846ca68bu;return (x^(x>>16u))&4095u;}
uvec4 pageEntry(uint key){
 uint start=pageHash(key);
 for(uint j=0u;j<32u;j++){
  uint index=((start+j)&4095u)*2u;
  ivec2 uv=ivec2(int(index&255u),int(index>>8u));
  uvec4 b=uvec4(floor(texelFetch(orbitalTable,uv,0)*255.+.5));
  uint stored=b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
  if(stored==0u)break;
  if(stored==key)return uvec4(floor(texelFetch(orbitalTable,uv+ivec2(1,0),0)*255.+.5));
 }return uvec4(0u);
}
vec4 virtualLevel(vec3 cube,int level,vec4 base,bool material){
 ivec2 ij=ivec2(floor(cube.xy*float(1<<level)));uint key=uint(cube.z)+1u;
 for(int k=level-1;k>=0;k--){uint q=uint(((ij.x>>k)&1)+2*((ij.y>>k)&1));key=(key<<3u)|(q+1u);}
 for(int k=level;k>=0;k--){uvec4 entry=pageEntry(key);
  if(entry.a!=0u){vec2 local=fract(cube.xy*float(1<<int(entry.b)));
   vec2 uv=(vec2(entry.xy)*130.+1.+local*128.)/(float(orbitalColumns)*130.);
   uv.y=uv.y*.5+(material?.5:0.);
   return textureLod(orbitalAtlas,uv,0.);
  }key>>=3u;
 }return base;
}
vec4 virtualSample(vec3 p,vec4 base,float resolution,bool material){
 if(orbitalOn==0)return base;
 vec3 cube=cubeUV(p);float lod=clamp(log2(max(1.,2.*resolution/128.)),0.,float(orbitalDepth));
 int lo=int(floor(lod)),hi=min(orbitalDepth,lo+1);
 return mix(virtualLevel(cube,lo,base,material),virtualLevel(cube,hi,base,material),fract(lod));
}

vec3 radial(vec3 p){return normalize(anchorRadius+p*invRadius);}
vec3 sky(vec3 d,vec3 p){
 float day=max(0.,dot(radial(p),sun)),h=max(0.,dot(d,radial(p)));
 return skyTint*skyStrength*solarFlux*smoothstep(-.025,.12,dot(radial(p),sun))*(.5+.5*sqrt(h));
}
float ggxD(float nh,float rough){
 float a=rough*rough,a2=a*a,k=nh*nh*(a2-1.)+1.;
 return a2/max(1e-8,PI*k*k);
}
float ggxG1(float nv,float rough){
 float a=rough*rough;return 2.*nv/max(1e-6,nv+sqrt(a*a+(1.-a*a)*nv*nv));
}
float fresnel(float vh,float f0){return f0+(1.-f0)*pow(1.-clamp(vh,0.,1.),5.);}
vec3 groundBRDF(vec3 n,vec3 v,vec3 l,vec3 base,float rough,float f0){
 float nv=max(0.,dot(n,v)),nl=max(0.,dot(n,l));if(nv<=0.||nl<=0.)return vec3(0.);
 vec3 h=normalize(v+l);float nh=max(0.,dot(n,h)),vh=max(0.,dot(v,h));
 float F=fresnel(vh,f0);
 float spec=F*ggxD(nh,rough)*ggxG1(nv,rough)*ggxG1(nl,rough)/max(1e-6,4.*nv*nl);
 return base*(1.-F)/PI+vec3(spec);
}
vec3 sampleGGX(vec3 n,vec3 v,float rough){
 float r=min(.999999,rnd()),a=rough*rough;
 float c=sqrt((1.-r)/(1.+(a*a-1.)*r));
 vec3 h=around(n,sqrt(max(0.,1.-c*c)),c,2.*PI*rnd());
 return reflect(-v,h);
}
float mixturePDF(vec3 n,vec3 v,vec3 l,float rough,float specChance){
 float nl=max(0.,dot(n,l));if(nl<=0.)return 0.;
 vec3 h=normalize(v+l);
 float specPDF=ggxD(max(0.,dot(n,h)),rough)*max(0.,dot(n,h))/max(1e-6,4.*abs(dot(v,h)));
 return mix(nl/PI,specPDF,specChance);
}
// Stable procedural roughness and normal microstructure in metre units.
// The CPU origin is reduced modulo 64m before conversion to float.
void groundResponse(vec3 p,vec3 radialNormal,vec3 viewDir,float footprint,bool water,inout vec3 n,inout vec3 base,out float rough,out float f0){
 rough=water?.13:planetProfile==4.?.91:planetProfile==11.||planetProfile==14.?.32:.84;
 f0=water?.0204:planetProfile==11.||planetProfile==14.?.018:.04;
 if(water)base=vec3(.003,.018,.028);
 vec3 q=materialOrigin+p;
 vec3 a=vec3(.25,.5,.75)*(2.*PI),b=vec3(-.5,.75,.25)*(2.*PI);
 float weight=1.-smoothstep(.15,.60,footprint);
 float v=sin(dot(q,a)),w=sin(dot(q,b));
 rough=clamp(rough+.08*v*w*weight,.12,.99);
 if(!water)base*=1.+.13*v*w*weight;
 vec3 gradient=(a*cos(dot(q,a))*w+b*cos(dot(q,b))*v)*.022*weight;
 if(water)gradient*=.55;
 gradient-=n*dot(n,gradient);
 vec3 perturbed=normalize(n-gradient);
 if(dot(perturbed,viewDir)>0.&&dot(perturbed,radialNormal)>0.)n=perturbed;
}
vec4 guideSample(vec3 d){
 Hit h=trace(cameraPos,d,1e30);if(h.id<0)return vec4(0.);
 int i=h.id*6;vec4 a=data(triangleData,i),b=data(triangleData,i+1),c=data(triangleData,i+2);
 vec4 na=data(triangleData,i+3);vec3 nb=data(triangleData,i+4).xyz,nc=data(triangleData,i+5).xyz;
 vec3 p=cameraPos+h.t*d;
 vec3 ta,tb,tc;trianglePositions(i,ta,tb,tc);
 vec3 g=normalize(cross(tb-ta,tc-ta));if(dot(g,d)>0.)g=-g;
 vec3 n=normalize(na.xyz*(1.-h.uv.x-h.uv.y)+nb*h.uv.x+nc*h.uv.y);
 if(dot(n,g)<0.)n=-n;if(dot(n,-d)<=0.||na.w>.5)n=g;
 vec3 base=vec3(a.w,b.w,c.w);
 if(mapOn>.5){vec3 r=radial(p);vec2 uv=vec2(fract(.5-atan(r.z,r.x)/(2.*PI)),.5-asin(clamp(r.y,-1.,1.))/PI);base=textureLod(surfaceMap,uv,0.).rgb;}
 base=pow(clamp(base,0.,.98),vec3(2.2));
 float rough,f0,footprint=h.t*1.154700538/max(1.,viewport.y*max(.1,dot(n,-d)));
 if(orbitalOn!=0)base=pow(virtualSample(radial(p),vec4(pow(base,vec3(1./2.2)),1.),1./max(1e-9,footprint*invRadius),false).rgb,vec3(2.2));
 groundResponse(p,g,-d,footprint,na.w>.5,n,base,rough,f0);
 if(orbitalOn!=0&&na.w<=.5){vec4 mat=virtualSample(radial(p),vec4(.5,.5,.5,.8),1./max(1e-9,footprint*invRadius),true);vec3 grad=mat.rgb*2.-1.;n=normalize(n-(grad-n*dot(grad,n)));}
 return guideMode==1?vec4(n,clamp(log2(max(h.t,1e-20))+80.,.001,255.)+256.*(na.w>.5?2.:1.)):vec4(base,na.w>.5?2.:1.);
}
vec3 transport(vec3 d,out float coverage){
 vec3 o=cameraPos,L=vec3(0.),beta=vec3(1.);coverage=0.;
 for(int bounce=0;bounce<6;bounce++){
  if(bounce>=maxBounces)break;
  Hit h=trace(o,d,1e30);
  if(h.id<0){
   if(bounce>0){
    // Solar direct lighting is sampled explicitly at every surface hit.
    L+=beta*sky(d,o);
   }
   break;
  }
  if(bounce==0)coverage=1.;
  int i=h.id*6;vec4 a=data(triangleData,i),b=data(triangleData,i+1),c=data(triangleData,i+2);
  vec4 na=data(triangleData,i+3);vec3 nb=data(triangleData,i+4).xyz,nc=data(triangleData,i+5).xyz;
  vec3 p=o+h.t*d;
  vec3 ta,tb,tc;trianglePositions(i,ta,tb,tc);
  vec3 g=normalize(cross(tb-ta,tc-ta));if(dot(g,d)>0.)g=-g;
  vec3 n=normalize(na.xyz*(1.-h.uv.x-h.uv.y)+nb*h.uv.x+nc*h.uv.y);if(dot(n,g)<0.)n=-n;
  if(dot(n,-d)<=0.||na.w>.5)n=g;
  vec3 base=vec3(a.w,b.w,c.w);
  if(mapOn>.5){vec3 r=radial(p);vec2 uv=vec2(fract(.5-atan(r.z,r.x)/(2.*PI)),.5-asin(clamp(r.y,-1.,1.))/PI);base=texture(surfaceMap,uv).rgb;}
  base=pow(clamp(base,0.,.98),vec3(2.2));
  vec3 v=-d;float rough,f0;
  float footprint=bounce==0?h.t*1.154700538/max(1.,viewport.y*max(.1,dot(n,v))):1.;
  if(orbitalOn!=0)base=pow(virtualSample(radial(p),vec4(pow(base,vec3(1./2.2)),1.),1./max(1e-9,footprint*invRadius),false).rgb,vec3(2.2));
  groundResponse(p,g,v,footprint,na.w>.5,n,base,rough,f0);
  if(orbitalOn!=0&&na.w<=.5){vec4 mat=virtualSample(radial(p),vec4(.5,.5,.5,.8),1./max(1e-9,footprint*invRadius),true);rough=mix(rough,mat.a,.75);vec3 grad=mat.rgb*2.-1.;vec3 perturbed=normalize(n-(grad-n*dot(grad,n)));if(dot(perturbed,g)>0.&&dot(perturbed,v)>0.)n=perturbed;}
  if(bounce==0)L+=mix(base,sqrt(max(base,vec3(0.))),.24)*vec3(.78,.89,1.)*inspectionFill*(1.-smoothstep(-.16,0.,dot(radial(p),sun)));
  o=p+g*max(.0001,length(p)*2e-7);
  vec3 light=sunSample();float nl=max(0.,dot(n,light));
  if(nl>0.&&dot(g,light)>0.&&trace(o,light,1e30).id<0)
   L+=beta*groundBRDF(n,v,light,base,rough,f0)*(solarFlux*nl);
  for(int k=0;k<4;k++){
   float nd=max(0.,dot(n,extraDir[k]));if(nd>0.&&dot(g,extraDir[k])>0.&&dot(extraRgb[k],extraRgb[k])>0.&&trace(o,extraDir[k],1e30).id<0)
    L+=beta*groundBRDF(n,v,extraDir[k],base,rough,f0)*extraRgb[k]*nd;
  }
  if(reflectedOn==0||bounce+1>=maxBounces)break;
  float specChance=clamp(fresnel(max(0.,dot(n,v)),f0),.08,.85);
  d=rnd()<specChance?sampleGGX(n,v,rough):sampleCosine(n);
  float outCos=max(0.,dot(n,d));
  if(dot(g,d)<=0.||outCos<=0.)break;
  float pdf=mixturePDF(n,v,d,rough,specChance);
  if(pdf<=1e-8)break;
  beta*=groundBRDF(n,v,d,base,rough,f0)*outCos/pdf;
  if(bounce>=2){float survive=clamp(max(beta.r,max(beta.g,beta.b)),.05,.95);if(rnd()>survive)break;beta/=survive;}
 }
 return max(L,vec3(0.));
}
void main(){
 ivec2 pixel=ivec2(gl_FragCoord.xy);state=uint(pixel.x)+uint(pixel.y)*uint(viewport.x)+uint(sampleCount)*1664525u+1013904223u;
 vec2 jitter=guideMode==0?vec2(rnd()-.5,rnd()-.5):vec2(0.);
 vec2 uv=(gl_FragCoord.xy+jitter-.5*viewport)/viewport.y;
 vec3 d=normalize(forwardDir+1.154700538*(rightDir*uv.x+upDir*uv.y));
 if(guideMode!=0){finalColor=guideSample(d);return;}
 float coverage;vec3 c=transport(d,coverage);vec4 value=vec4(c,coverage);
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
 c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
 c=mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
 finalColor=vec4(c,clamp(v.a,0.,1.));
}
)GLSL";
void uniform(Shader s,const char* name,const void* p,int type,int count=1){int loc=GetShaderLocation(s,name);if(loc>=0)SetShaderValueV(s,loc,p,type,count);}
void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};uniform(s,name,a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* name,double x){float v=float(x);uniform(s,name,&v,SHADER_UNIFORM_FLOAT);}
bool same(Vec a,Vec b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
bool sameLight(const Lighting& a,const Lighting& b){if(a.solar!=b.solar||a.visible!=b.visible)return false;for(int i=0;i<4;++i)if(!same(a.extra[i].direction,b.extra[i].direction)||!same(a.extra[i].rgb,b.extra[i].rgb))return false;return true;}
Texture2D dataTexture(std::vector<float>& data){
 int h=int((data.size()/4+dataWidth-1)/dataWidth);data.resize(std::size_t(h)*dataWidth*4);
 Texture2D t{rlLoadTexture(data.data(),dataWidth,h,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,1),dataWidth,h,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};
 if(t.id){SetTextureFilter(t,TEXTURE_FILTER_POINT);SetTextureWrap(t,TEXTURE_WRAP_CLAMP);}return t;
}
}
TerrainPathGpu::~TerrainPathGpu(){releaseTargets();if(triangles_.id)UnloadTexture(triangles_);if(nodes_.id)UnloadTexture(nodes_);if(trace_.id)UnloadShader(trace_);if(display_.id)UnloadShader(display_);}
void TerrainPathGpu::releaseTargets(){for(auto& t:targets_){if(t.texture.id)rlUnloadTexture(t.texture.id);if(t.id)rlUnloadFramebuffer(t.id);t={};}width_=height_=0;guides_.reset();invalidate();}
bool TerrainPathGpu::init(){
 if(failed_)return false;if(trace_.id&&display_.id)return true;
 auto load=[](const char* fs){Shader s=LoadShaderFromMemory(nullptr,fs);return s.id==rlGetShaderIdDefault()?Shader{}:s;};
 trace_=load(traceFS);display_=load(displayFS);if(!trace_.id||!display_.id){failed_=true;TraceLog(LOG_WARNING,"Terrain path shader failed; raster fallback");return false;}return true;
}
bool TerrainPathGpu::needsGeometry(const SurfaceCamera& camera,std::uint64_t revision)const{
 return !failed_&&(!valid_||revision!=revision_||(camera.position-anchor_).length()>std::max(10.,camera.altitude()*.2));
}
bool TerrainPathGpu::geometry(std::vector<TraceTriangle> triangles,Vec anchor,std::uint64_t revision){
 if(!init())return false;
 TerrainBvh bvh(std::move(triangles));std::vector<float> td,nd;td.reserve(bvh.triangles.size()*24);nd.reserve(bvh.nodes.size()*8);
 auto pack=[](std::vector<float>& dest,Vec v,double w){dest.insert(dest.end(),{float(v.x),float(v.y),float(v.z),float(w)});};
 for(const auto& t:bvh.triangles){pack(td,t.a,t.color.x);pack(td,t.b,t.color.y);pack(td,t.c,t.color.z);pack(td,t.na,t.water?1:0);pack(td,t.nb,0);pack(td,t.nc,0);}
 const float inf=std::numeric_limits<float>::infinity();
 auto pad=[&](Vec p,float toward){return Vec{std::nextafter(float(p.x),toward),std::nextafter(float(p.y),toward),std::nextafter(float(p.z),toward)};};
 // Displaced water vertices remain inside conservative BVH bounds.
 for(const auto& n:bvh.nodes){pack(nd,pad(n.lo-Vec{.7,.7,.7},-inf),n.first);pack(nd,pad(n.hi+Vec{.7,.7,.7},inf),n.count);}
 if(triangles_.id)UnloadTexture(triangles_);if(nodes_.id)UnloadTexture(nodes_);
 triangles_=dataTexture(td);nodes_=dataTexture(nd);
 if(!triangles_.id||!nodes_.id){failed_=true;valid_=false;TraceLog(LOG_WARNING,"Terrain BVH data texture unavailable");return false;}
 anchor_=anchor;revision_=revision;valid_=true;invalidate();
 TraceLog(LOG_INFO,"Terrain path BVH: %zu triangles, %zu nodes",bvh.triangles.size(),bvh.nodes.size());return true;
}
bool TerrainPathGpu::resize(int w,int h){
 if(width_==w&&height_==h&&targets_[0].id&&targets_[1].id)return true;
 releaseTargets();
 for(auto& t:targets_){t.id=rlLoadFramebuffer();if(t.id){t.texture={rlLoadTexture(nullptr,w,h,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R32G32B32A32};rlFramebufferAttach(t.id,t.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);}
  if(!t.id||!t.texture.id||!rlFramebufferComplete(t.id)){releaseTargets();failed_=true;TraceLog(LOG_WARNING,"Terrain path accumulation unavailable");return false;}
  SetTextureFilter(t.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(t.texture,TEXTURE_WRAP_CLAMP);}
 width_=w;height_=h;front_=0;return true;
}
bool TerrainPathGpu::draw(const SurfaceCamera& cam,const PlanetEffects& e,Texture2D map,ColorGpu* colors){
 if(!valid_||!init())return false;
 int w=std::max(1,int(GetScreenWidth()*std::clamp(e.pathScale,.25,1.))),h=std::max(1,int(GetScreenHeight()*std::clamp(e.pathScale,.25,1.)));
 if(!resize(w,h))return false;
 bool guidesOn=guides_.resize(w,h);
 Vec sun=e.actualSun.length()>0?e.actualSun.unit():sunDirection(e.sunAngle);
 int bounces=std::clamp(e.pathBounces,2,6),reflected=e.pathReflected?1:0;
 Texture2D table{},atlas{};if(colors&&colors->modelPages()&&colors->rootsReady()){table=colors->pageTable();atlas=colors->texture();}
 int virtualOn=table.id&&atlas.id?1:0;std::uint64_t colorRevision=virtualOn?colors->revision():0;
 if(virtualOn)map={}; // four extra raylib samplers: BVH, triangles, atlas, table
 bool historySafe=state_&&colorRevision==previousColorRevision_&&same(sun,previousSun_)&&sameLight(e.lighting,previousLighting_)&&bounces==previousBounces_&&e.atmosphere==previousAir_&&e.pathReflected==previousReflected_&&e.nightInspection==previousInspection_&&map.id==previousMap_;
 if(!state_||!same(cam.position,previousPosition_)||cam.yaw!=previousYaw_||cam.pitch!=previousPitch_||cam.roll!=previousRoll_||colorRevision!=previousColorRevision_||!same(sun,previousSun_)||!sameLight(e.lighting,previousLighting_)||bounces!=previousBounces_||e.atmosphere!=previousAir_||e.pathReflected!=previousReflected_||e.nightInspection!=previousInspection_||map.id!=previousMap_){
  samples_=0;state_=true;previousPosition_=cam.position;previousYaw_=cam.yaw;previousPitch_=cam.pitch;previousSun_=sun;previousLighting_=e.lighting;previousBounces_=bounces;previousAir_=e.atmosphere;previousReflected_=e.pathReflected;previousInspection_=e.nightInspection;previousMap_=map.id;previousColorRevision_=colorRevision;previousRoll_=cam.roll;
 }
 if(samples_==0){denoiser_.reset();if(!historySafe){waveClock_=e.waveTime>=0?e.waveTime:e.clock;waveWind_=e.localWeather.wind;}}
 if(samples_<256){
  float viewport[]={float(w),float(h)},dirs[12]{},rgb[12]{};
  for(int i=0;i<4;++i){auto d=e.lighting.extra[i].direction,c=e.lighting.extra[i].rgb;dirs[3*i]=float(d.x);dirs[3*i+1]=float(d.y);dirs[3*i+2]=float(d.z);rgb[3*i]=float(c.x);rgb[3*i+1]=float(c.y);rgb[3*i+2]=float(c.z);}
  auto f=cam.forward(),up=cam.viewUp();vec(trace_,"cameraPos",cam.position-anchor_);vec(trace_,"anchorRadius",anchor_/cam.radiusM);scalar(trace_,"invRadius",1/cam.radiusM);
  vec(trace_,"materialOrigin",{materialPhase(anchor_.x),materialPhase(anchor_.y),materialPhase(anchor_.z)});scalar(trace_,"planetProfile",e.profile);scalar(trace_,"waveClock",waveClock_);vec(trace_,"waveWind",waveWind_);
  vec(trace_,"forwardDir",f);vec(trace_,"rightDir",f.cross(up).unit());vec(trace_,"upDir",up);vec(trace_,"sun",sun);
  scalar(trace_,"solarFlux",e.lighting.solar*e.lighting.visible);scalar(trace_,"sunAngle",std::clamp(.00465047*std::sqrt(e.lighting.solar),.00001,.03));
  auto air=atmospherePreset(e.profile);vec(trace_,"skyTint",e.profile==4?Vec{1,.44,.22}:e.profile==2?Vec{1,.79,.43}:Vec{.25,.48,1});scalar(trace_,"skyStrength",e.atmosphere&&air.height>0?.06:0.);
  int depth=virtualOn?colors->depth():0,columns=virtualOn?colors->columns():1;uniform(trace_,"orbitalOn",&virtualOn,SHADER_UNIFORM_INT);uniform(trace_,"orbitalDepth",&depth,SHADER_UNIFORM_INT);uniform(trace_,"orbitalColumns",&columns,SHADER_UNIFORM_INT);
  scalar(trace_,"inspectionFill",e.nightInspection&&e.profile>0&&e.profile<=14?e.lighting.solar*planetInspectionLevel(e.profile):0.);
  scalar(trace_,"mapOn",map.id?1:0);uniform(trace_,"extraDir[0]",dirs,SHADER_UNIFORM_VEC3,4);uniform(trace_,"extraRgb[0]",rgb,SHADER_UNIFORM_VEC3,4);
  uniform(trace_,"viewport",viewport,SHADER_UNIFORM_VEC2);uniform(trace_,"sampleCount",&samples_,SHADER_UNIFORM_INT);uniform(trace_,"maxBounces",&bounces,SHADER_UNIFORM_INT);uniform(trace_,"reflectedOn",&reflected,SHADER_UNIFORM_INT);
  auto renderPass=[&](RenderTexture2D target,int mode){
   BeginTextureMode(target);BeginShaderMode(trace_);rlDrawRenderBatchActive();rlDisableColorBlend();
   uniform(trace_,"guideMode",&mode,SHADER_UNIFORM_INT);
  SetShaderValueTexture(trace_,GetShaderLocation(trace_,"triangleData"),triangles_);SetShaderValueTexture(trace_,GetShaderLocation(trace_,"nodeData"),nodes_);
  if(virtualOn){SetShaderValueTexture(trace_,GetShaderLocation(trace_,"orbitalAtlas"),atlas);SetShaderValueTexture(trace_,GetShaderLocation(trace_,"orbitalTable"),table);}
  else if(map.id)SetShaderValueTexture(trace_,GetShaderLocation(trace_,"surfaceMap"),map);
   DrawTexturePro(targets_[front_].texture,{0,0,float(w),-float(h)},{0,0,float(w),float(h)},{0,0},0,WHITE);
   rlDrawRenderBatchActive();rlEnableColorBlend();EndShaderMode();EndTextureMode();
  };
  if(samples_==0&&guidesOn){guides_.nextGuides();renderPass(guides_.normalTarget(),1);renderPass(guides_.albedoTarget(),2);}
  int next=1-front_;renderPass(targets_[next],0);front_=next;++samples_;
  if(samples_==4)TraceLog(LOG_INFO,"Terrain path accumulated 4 samples");
 }
 scalar(display_,"gain",e.lighting.gain*std::exp2(e.exposure));bool external=false;Texture2D preview=denoiser_.display(targets_[front_].texture,samples_,external,guides_.normal(),guides_.albedo());
 if(guidesOn){auto temporal=guides_.temporal(targets_[front_].texture,cam.forward(),cam.forward().cross(cam.viewUp()).unit(),cam.viewUp(),cam.position-anchor_,historySafe,samples_);if(!external)preview=temporal;}
 int denoiseOn=external?1:0;
 uniform(display_,"displaySamples",&samples_,SHADER_UNIFORM_INT);uniform(display_,"externalDenoise",&denoiseOn,SHADER_UNIFORM_INT);
 int guided=guidesOn?1:0;uniform(display_,"guidesOn",&guided,SHADER_UNIFORM_INT);
 BeginShaderMode(display_);
 if(guidesOn){SetShaderValueTexture(display_,GetShaderLocation(display_,"guideNormal"),guides_.normal());SetShaderValueTexture(display_,GetShaderLocation(display_,"guideAlbedo"),guides_.albedo());}
 DrawTexturePro(preview,{0,0,float(w),-float(h)},{0,0,float(GetScreenWidth()),float(GetScreenHeight())},{0,0},0,WHITE);EndShaderMode();return true;
}
}
