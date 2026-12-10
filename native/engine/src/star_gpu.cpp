#include "atlas/star_gpu.hpp"
#include "atlas/precision.hpp"
#include "atlas/stellar.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <cstddef>
#include <algorithm>
#include <stdexcept>
namespace ua {
namespace {
constexpr int capacity=131072;
struct Instance{float hi[3],lo[3],color[3],properties[4];};
constexpr const char* vs=R"GLSL(#version 330 core
layout(location=0) in vec2 corner;
layout(location=1) in vec3 positionHigh;
layout(location=2) in vec3 positionLow;
layout(location=3) in vec3 pointColor;
// magnitude, estimated radius in pc, photospheric brightness, type
layout(location=4) in vec4 properties;
uniform vec3 cameraHigh,cameraLow,forwardDir,rightDir,upDir;
uniform vec2 viewport;
uniform float focal,haloOn;
uniform int renderPass;
out vec2 pixelOffset;
flat out vec3 rgb,centerRadius;
flat out vec4 optics;
flat out float type,discRadius,surfaceBrightness,centerDepth;
void main(){
 vec3 relative=(positionHigh-cameraHigh)+(positionLow-cameraLow);
 float z=dot(relative,forwardDir);centerDepth=z;
 rgb=pointColor;type=properties.w;centerRadius=vec3(0.);discRadius=0.;surfaceBrightness=properties.z;
 optics=vec4(0.);pixelOffset=vec2(0.);
 float distance=length(relative);
 if(z<=1e-12||distance<=properties.y){gl_Position=vec4(3.,3.,0.,1.);return;}
 vec3 cameraRelative=vec3(dot(relative,rightDir),dot(relative,upDir),z);
 vec2 center=cameraRelative.xy*focal/z;
 float scale=clamp(viewport.y/1080.,.65,2.);
 float radius=3.*scale;
 if(type<.5||type>2.5){
  float m=properties.x<90.?properties.x+5.*log(max(distance,1e-12)/10.)/log(10.):12.;
  if(type>2.5)m=properties.x+5.*log(max(distance,.1))/log(10.);
  // Photographic reference exposure, separate from physical incident irradiance.
  float flux=clamp(1.6*pow(10.,-.4*(m-10.)),0.,100000.)*scale*scale;
  float sigma=.64*scale,halo=(2.0+.45*clamp(log2(1.+flux),0.,9.))*scale;
  float wing=haloOn* smoothstep(.3,3.,flux);
  optics=vec4(flux,sigma,halo,wing);
  radius=max(3.2*sigma,wing>0.?3.7*halo:0.);
  if(type<.5&&properties.y>0.){
   float projected=properties.y*focal/z;
   if(projected>=24.){
    centerRadius=cameraRelative/properties.y;discRadius=projected;
    // Conservative projection of the bounding cube, also near the limb.
    float denom=max(z-properties.y,z*.01);
    vec2 spread=properties.y*(vec2(1.)+abs(cameraRelative.xy)/z)*focal/denom;
    radius=max(spread.x,spread.y)+max(12.*scale,.65*projected);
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
flat in float type,discRadius,surfaceBrightness,centerDepth;
uniform vec2 viewport;
uniform float focal,haloOn,linearOutput,exposure;
uniform int renderPass;
out vec4 outColor;
const float PI=3.141592653589793;
float gauss(float r2,float sigma){return exp(-.5*r2/(sigma*sigma))/(2.*PI*sigma*sigma);}
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float uaStellarValueNoise(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
}
vec3 display(vec3 c){
 c=max(c*exp2(exposure),vec3(0.));
 c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
 return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));
}
void main(){
 float r2=dot(pixelOffset,pixelOffset);
 vec3 light;float depth=centerDepth;
 if(discRadius>0.){
  vec3 ray=normalize(vec3((gl_FragCoord.xy-.5*viewport)/focal,1.));
  float b=dot(ray,centerRadius);vec3 p=ray*b-centerRadius;
  float h=1.-dot(p,p);
  if(h>=0.&&b>0.){
   if(renderPass!=0)discard;
   depth=centerDepth*(b-sqrt(h))*ray.z/centerRadius.z;
   vec3 n=normalize(p-ray*sqrt(h));
   float mu=max(0.,-dot(ray,n));
   // Procedural granulation, filtered when the surface is unresolved.
   float fine=1.-smoothstep(.15,.55,length(dFdx(n*90.))+length(dFdy(n*90.)));
   float coarse=uaStellarValueNoise(n*24.),grain=uaStellarValueNoise(n*90.);
   float detail=.68+.48*coarse+.23*(grain-.5)*fine;
   float limb=.13+.87*pow(mu,.60);
   light=rgb*surfaceBrightness*detail*limb;
  }else{
   if(renderPass==0||haloOn<.5||b<=0.)discard;
   float x=max(0.,length(p)-1.);
   // Smooth, faint coronal wings, not an opaque enlarged sphere.
   float halo=(.045*exp(-x*16.)+.012*exp(-x*5.))*(1.-smoothstep(.35,.65,x));
   light=rgb*surfaceBrightness*halo;
  }
 }else if(type>.5&&type<2.5){
  light=rgb*optics.x*exp(-r2/(2.*optics.y*optics.y));
 }else{
  float wing=optics.w;
  float core=(1.-.16*wing)*gauss(r2,optics.y);
  float halo=wing*(.13*gauss(r2,optics.z)+.03*gauss(r2,optics.z*1.6));
  light=rgb*optics.x*(core+halo);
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
 if(forceCompatibility_){fallback_=true;TraceLog(LOG_INFO,"Stellar compatibility renderer active (requested)");return;}
 try{
 shader_=rlLoadShaderCode(vs,fs);
 if(!shader_||shader_==rlGetShaderIdDefault()){shader_=0;throw std::runtime_error("Native star GLSL compilation failed");}
 const char* names[]={"cameraHigh","cameraLow","forwardDir","rightDir","upDir","viewport","focal","haloOn","linearOutput","exposure","renderPass"};
 for(int i=0;i<11;++i){uniforms_[i]=rlGetLocationUniform(shader_,names[i]);if(uniforms_[i]<0)throw std::runtime_error("Missing native star shader uniform");}
 vao_=rlLoadVertexArray();if(!vao_||!rlEnableVertexArray(vao_))throw std::runtime_error("OpenGL vertex arrays unavailable");
 constexpr float corners[]={-1,-1,1,-1,1,1,-1,-1,1,1,-1,1};
 quad_=rlLoadVertexBuffer(corners,sizeof(corners),false);
 rlEnableVertexBuffer(quad_);rlSetVertexAttribute(0,2,RL_FLOAT,false,2*sizeof(float),0);rlEnableVertexAttribute(0);
 instances_=rlLoadVertexBuffer(nullptr,capacity*sizeof(Instance),true);
 if(!quad_||!instances_)throw std::runtime_error("Cannot allocate native star buffers");
 rlEnableVertexBuffer(instances_);
 auto attr=[](int index,int count,int offset){rlSetVertexAttribute(index,count,RL_FLOAT,false,sizeof(Instance),offset);rlEnableVertexAttribute(index);rlSetVertexAttributeDivisor(index,1);};
 attr(1,3,offsetof(Instance,hi));attr(2,3,offsetof(Instance,lo));attr(3,3,offsetof(Instance,color));attr(4,4,offsetof(Instance,properties));
 rlDisableVertexArray();rlDisableVertexBuffer();ready_=true;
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
 vao_=quad_=instances_=shader_=0;ready_=false;resident_.clear();
}
void StarGpu::draw(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure){
 if(ids.empty()||w<=0||h<=0)return;
 init();if(fallback_||ids.size()>capacity){drawFallback(objects,ids,cam,w,h,model,linear,halos,exposure);return;}
 if(ids!=resident_||model!=residentModel_){
  std::vector<Instance> data;data.reserve(ids.size());
  for(auto id:ids){const auto& o=objects.at(id);auto p=splitPosition(o.position);
   const bool star=o.kind==Kind::star,galaxy=o.kind==Kind::galaxy;
   Vec col=star?stellarTint(o):galaxy?Vec{.96,.59,.88}:Vec{.22,.88,.72};
   double mag=star?absoluteDisplayMagnitude(o):99.,radius=star?estimatedRadiusPc(o):0.,temp=stellarTemperature(o);
   double type=star?0.:galaxy?1.:2.;
   if(model){
    // Deterministic illustrative stellar population, never added to the observed catalog.
    unsigned seed=unsigned(id)*747796405u+2891336453u;seed=(seed^(seed>>16))*2246822519u;
    double u=double(seed&65535u)/65535.;col=stellarColor(3000+11000*u*u);
    mag=8.+7.*std::sqrt(1.-u);radius=0.;type=3.;
   }
   Instance a{};for(int k=0;k<3;++k){a.hi[k]=p.hi[k];a.lo[k]=p.lo[k];}
   a.color[0]=float(col.x);a.color[1]=float(col.y);a.color[2]=float(col.z);
   a.properties[0]=float(mag);a.properties[1]=float(radius);
   a.properties[2]=float(std::clamp(1.0*std::pow(std::max(2500.,temp)/solarTemperature,1.15),.55,2.4));
   a.properties[3]=float(type);data.push_back(a);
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
 if(!model){const double focalPx=h/(2*std::tan(pi/6));for(auto id:ids){const auto& o=objects[id];if(o.kind!=Kind::star)continue;Vec d=o.position-cam.position;double z=d.dot(cam.forward()),radius=estimatedRadiusPc(o);if(z>0&&d.length()>radius&&radius*focalPx/z>=resolvedStarPixels){hasDisc=true;break;}}}
 rlDrawRenderBatchActive();if(hasDisc){rlEnableDepthTest();rlEnableDepthMask();}else rlDisableDepthTest();rlDisableColorBlend();rlEnableShader(shader_);
 rlSetUniform(uniforms_[0],c.hi.data(),RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[1],c.lo.data(),RL_SHADER_UNIFORM_VEC3,1);
 rlSetUniform(uniforms_[2],forward,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[3],right,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[4],up,RL_SHADER_UNIFORM_VEC3,1);
 rlSetUniform(uniforms_[5],viewport,RL_SHADER_UNIFORM_VEC2,1);rlSetUniform(uniforms_[6],&focal,RL_SHADER_UNIFORM_FLOAT,1);
 float halo=halos?1.f:0.f,lin=linear?1.f:0.f,ev=float(exposure);
 rlSetUniform(uniforms_[7],&halo,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[8],&lin,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[9],&ev,RL_SHADER_UNIFORM_FLOAT,1);
 rlEnableVertexArray(vao_);
 // First establish the opaque stellar surfaces and depth; then add only visible optical wings/points.
 int pass=0;if(hasDisc){rlSetUniform(uniforms_[10],&pass,RL_SHADER_UNIFORM_INT,1);rlDrawVertexArrayInstanced(0,6,int(ids.size()));}
 rlDisableDepthMask();rlEnableColorBlend();rlSetBlendMode(BLEND_ADDITIVE);
 pass=1;rlSetUniform(uniforms_[10],&pass,RL_SHADER_UNIFORM_INT,1);rlDrawVertexArrayInstanced(0,6,int(ids.size()));
 rlDisableVertexArray();rlDisableShader();rlSetBlendMode(BLEND_ALPHA);rlEnableDepthMask();rlDisableDepthTest();
}
void StarGpu::drawFallback(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int w,int h,bool model,bool linear,bool halos,double exposure){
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
 for(auto id:ids){const auto& o=objects.at(id);if(o.kind!=Kind::star||model)continue;double z=(o.position-cam.position).dot(cam.forward());if(z>0&&estimatedRadiusPc(o)*focal/z>=resolvedStarPixels){resolved=true;break;}}
 std::vector<std::size_t> sorted;
 if(resolved){sorted=ids;std::sort(sorted.begin(),sorted.end(),[&](auto a,auto b){return (objects[a].position-cam.position).dot(cam.forward())>(objects[b].position-cam.position).dot(cam.forward());});}
 BeginBlendMode(BLEND_ADDITIVE);
 for(auto id:resolved?sorted:ids){
  const auto& o=objects.at(id);auto p=cam.project(o.position,w,h);if(!p)continue;
  double dist=(o.position-cam.position).length();
  bool star=o.kind==Kind::star;Vec tint=star?stellarTint(o):o.kind==Kind::galaxy?Vec{.96,.59,.88}:Vec{.22,.88,.72};
  double mag=star?apparentMagnitudeAt(absoluteDisplayMagnitude(o),dist):10.;
  if(model)mag=12.+5*std::log10(std::max(.1,dist));
  double flux=std::clamp(1.6*visualFluxRatio(mag-10)*gain,0.,100000.);
  double physical=star&&!model?estimatedRadiusPc(o):0.;
  if(physical>0&&dist<=physical)continue;
  double disc=physical*focal/p->depth;
  bool opaque=disc>=resolvedStarPixels;
  float radius=float(std::clamp(opaque?disc:.75*scale,.75,2.*std::max(w,h)));
  float halo=float(std::clamp(2.+std::log2(1.+flux),2.,12.)*scale);
  if(p->x < -radius-halo||p->x > w+radius+halo||p->y < -radius-halo||p->y > h+radius+halo)continue;
  Vector2 center{float(p->x),float(p->y)};
  if(halos&&flux>.5){Color edge=color(tint,0);edge.a=0;Color core=color(tint,std::min(.55,flux*.06));DrawCircleGradient(int(p->x),int(p->y),radius+halo,core,edge);}
  if(opaque){
   // Opaque disc must replace far sources, even in safe mode.
   EndBlendMode();
   double brightness=std::clamp(gain,.2,1.);DrawCircleGradient(int(p->x),int(p->y),radius,color(tint,.88*brightness),color(tint,.23*brightness));
   BeginBlendMode(BLEND_ADDITIVE);
  }else DrawCircleV(center,radius,color(tint,std::clamp(flux*.35,.035,1.)));
 }
 EndBlendMode();
}
}
