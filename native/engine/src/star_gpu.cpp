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
constexpr int fallbackSurfaceSize=128;
std::uint32_t stellarSeed(const Object& star){
 std::uint32_t seed=2166136261u;
 for(unsigned char ch:star.id){seed^=ch;seed*=16777619u;}
 return seed;
}
double smoothUnit(double x){
 x=std::clamp(x,0.,1.);
 return x*x*(3.-2.*x);
}
double surfaceNoise(Vec p,std::uint32_t seed){
 const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor(p.z));
 const double u=smoothUnit(p.x-x),v=smoothUnit(p.y-y),w=smoothUnit(p.z-z);
 auto sample=[&](int i,int j,int k){
  std::uint32_t h=seed^(std::uint32_t(x+i)*73856093u)^(std::uint32_t(y+j)*19349663u)^(std::uint32_t(z+k)*83492791u);
  h=(h^(h>>16))*0x7feb352du;
  h=(h^(h>>15))*0x846ca68bu;
  return double(h>>16)/65535.;
 };
 auto slice=[&](int k){
  return std::lerp(std::lerp(sample(0,0,k),sample(1,0,k),u),
                   std::lerp(sample(0,1,k),sample(1,1,k),u),v);
 };
 return std::lerp(slice(0),slice(1),w);
}
unsigned char displayByte(double light,double gain,bool linear){
 double c=std::max(0.,light*gain);
 if(!linear){
  c=std::clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);
  c=c<=.0031308?12.92*c:1.055*std::pow(c,1./2.4)-.055;
 }
 return static_cast<unsigned char>(std::clamp(c,0.,1.)*255.+.5);
}

struct Instance{float hi[3],lo[3],color[3],properties[4],seed;};
constexpr const char* vs=R"GLSL(#version 330 core
layout(location=0) in vec2 corner;
layout(location=1) in vec3 positionHigh;
layout(location=2) in vec3 positionLow;
layout(location=3) in vec3 pointColor;
// magnitude, estimated radius in pc, photospheric brightness, type
layout(location=4) in vec4 properties;
layout(location=5) in float instanceSeed;
uniform vec3 cameraHigh,cameraLow,forwardDir,rightDir,upDir;
uniform vec2 viewport;
uniform float focal,haloOn;
uniform int renderPass;
out vec2 pixelOffset;
flat out vec3 rgb,centerRadius;
flat out vec4 optics;
flat out float type,discRadius,surfaceBrightness,centerDepth,stellarSeed;
void main(){
 vec3 relative=(positionHigh-cameraHigh)+(positionLow-cameraLow);
 float z=dot(relative,forwardDir);centerDepth=z;stellarSeed=instanceSeed;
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
flat in float type,discRadius,surfaceBrightness,centerDepth,stellarSeed;
uniform vec3 forwardDir,rightDir,upDir;
uniform vec4 surfaceOptions; // time, enhanced detail, corona, activity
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
vec3 stellarWorld(vec3 n){return rightDir*n.x+upDir*n.y+forwardDir*n.z;}
vec3 rotateStellar(vec3 n,float t){
 float angle=t*.035+stellarSeed*.013,c=cos(angle),s=sin(angle);
 return vec3(c*n.x+s*n.z,n.y,-s*n.x+c*n.z);
}
vec2 cellularGranules(vec3 p,float time){
 vec3 cell=floor(p),f=fract(p);float a=10.,b=10.;
 for(int z=-1;z<=1;z++)for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
  vec3 g=vec3(x,y,z),k=cell+g;
  vec3 rnd=vec3(hash(k+vec3(19,3,7)),hash(k+vec3(5,31,11)),hash(k+vec3(13,17,29)));
  vec3 point=g+.5+.28*sin(6.2831853*rnd+time*(.8+.4*rnd));
  vec3 q=point-f;float d=dot(q,q);
  if(d<a){b=a;a=d;}else if(d<b)b=d;
 }
 return vec2(sqrt(a),max(0.,sqrt(b)-sqrt(a)));
}
float surfacePattern(vec3 n){
 float t=surfaceOptions.x;
 vec3 p=rotateStellar(n,t)+vec3(stellarSeed*.17);
 // Continuous LOD blend, not a rescaling of the same lattice as the camera moves.
 float blend=smoothstep(42.,130.,discRadius);
 vec3 drift=vec3(uaStellarValueNoise(p*3.+t*.08),uaStellarValueNoise(p*3.+vec3(4,8,2)-t*.07),uaStellarValueNoise(p*3.+vec3(1,7,5)+t*.06))-.5;
 vec3 q=p+drift*.045;
 vec2 coarse=cellularGranules(q*10.,t*.65);
 vec2 fine=coarse;
 if(blend>0.)fine=cellularGranules(q*38.,t*1.1);
 float lane=mix(smoothstep(.02,.17,coarse.y),smoothstep(.025,.16,fine.y),blend);
 float core=mix(1.-smoothstep(.22,.80,coarse.x),1.-smoothstep(.18,.75,fine.x),blend);
 float activeRegion=uaStellarValueNoise(p*5.+vec3(t*.014,0,0));
 float spots=smoothstep(.74,.87,activeRegion)*(.5+.5*uaStellarValueNoise(p*21.));
 float heat=.58+.49*lane+.20*core-.34*spots*surfaceOptions.w;
 return mix(.92+.08*lane,heat,surfaceOptions.y);
}
// A few optically thin magnetic-loop illustrations in fixed star coordinates.
// Evaluate the plane crossing of each arc; only off-limb emission is drawn.
float prominence(vec3 ray,vec3 p,float b,float time){
 vec3 dir=stellarWorld(ray),closest=stellarWorld(p);
 float sum=0.;
 for(int j=0;j<4;j++){
  float id=float(j)+stellarSeed;
  float longitude=6.2831853*hash(vec3(id,12,4))-time*.035;
  float latitude=(hash(vec3(id,8,23))-.5)*1.5;
  vec3 radial=vec3(cos(latitude)*cos(longitude),sin(latitude),cos(latitude)*sin(longitude));
  vec3 tangent=normalize(cross(vec3(0,1,0),radial));
  vec3 plane=normalize(cross(radial,tangent));
  float denom=dot(dir,plane);if(abs(denom)<.035)continue;
  float delta=-dot(closest,plane)/denom;if(b+delta<=0.)continue;
  vec3 hit=closest+dir*delta;
  float x=dot(hit,tangent),y=dot(hit,radial);
  float span=.09+.10*hash(vec3(id,19,7));
  float height=span*(.75+.25*sin(time*.45+id));
  if(y<.985||abs(x)>span*1.15||y>1.+height*1.2)continue;
  float arc=length(vec2(x/span,(y-.99)/height));
  float distanceToArc=(arc-1.)/.075;
  float tube=exp(-distanceToArc*distanceToArc);
  sum+=tube*(.65+.35*sin(time*1.4+x*25.+id));
 }
 return sum;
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
   float detail=surfacePattern(stellarWorld(n));
   float limb=.18+.82*pow(mu,.55);
   // Enhanced display mode reveals granules without changing incident irradiance.
   float level=mix(surfaceBrightness*1.7,min(surfaceBrightness,.95),surfaceOptions.y);
   // False color brings out darker lanes while retaining the star's temperature tint.
   vec3 dye=mix(vec3(1.,.52,.23),vec3(1.,.95,.80),smoothstep(.62,1.22,detail));
   float warm=smoothstep(-.05,.27,rgb.r-rgb.b);
   vec3 tint=rgb*mix(vec3(1.),dye,surfaceOptions.y*warm);
   light=tint*level*detail*limb;
  }else{
   if(renderPass==0||haloOn<.5||b<=0.)discard;
   float x=max(0.,length(p)-1.);
   // Smooth, faint coronal wings, not an opaque enlarged sphere.
   float halo=(.045*exp(-x*16.)+.012*exp(-x*5.))*(1.-smoothstep(.35,.65,x));
   light=rgb*surfaceBrightness*halo;
   if(surfaceOptions.z>.5&&discRadius>=40.){
    vec3 n=rotateStellar(stellarWorld(normalize(p)),surfaceOptions.x);
    float filament=pow(uaStellarValueNoise(n*13.+vec3(stellarSeed*.17)),3.);
    float stream=filament*exp(-x*8.)*(1.-smoothstep(.35,.64,x));
    float chromosphere=.045*exp(-x*55.);
    float loops=prominence(ray,p,b,surfaceOptions.x)*.42*surfaceOptions.w;
    light+=rgb*min(surfaceBrightness,1.4)*(stream*.11+chromosphere+loops);
   }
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
 const char* names[]={"cameraHigh","cameraLow","forwardDir","rightDir","upDir","viewport","focal","haloOn","linearOutput","exposure","renderPass","surfaceOptions"};
 for(int i=0;i<12;++i){uniforms_[i]=rlGetLocationUniform(shader_,names[i]);if(uniforms_[i]<0)throw std::runtime_error("Missing native star shader uniform");}
 vao_=rlLoadVertexArray();if(!vao_||!rlEnableVertexArray(vao_))throw std::runtime_error("OpenGL vertex arrays unavailable");
 constexpr float corners[]={-1,-1,1,-1,1,1,-1,-1,1,1,-1,1};
 quad_=rlLoadVertexBuffer(corners,sizeof(corners),false);
 rlEnableVertexBuffer(quad_);rlSetVertexAttribute(0,2,RL_FLOAT,false,2*sizeof(float),0);rlEnableVertexAttribute(0);
 instances_=rlLoadVertexBuffer(nullptr,capacity*sizeof(Instance),true);
 if(!quad_||!instances_)throw std::runtime_error("Cannot allocate native star buffers");
 rlEnableVertexBuffer(instances_);
 auto attr=[](int index,int count,int offset){rlSetVertexAttribute(index,count,RL_FLOAT,false,sizeof(Instance),offset);rlEnableVertexAttribute(index);rlSetVertexAttributeDivisor(index,1);};
 attr(1,3,offsetof(Instance,hi));attr(2,3,offsetof(Instance,lo));attr(3,3,offsetof(Instance,color));attr(4,4,offsetof(Instance,properties));attr(5,1,offsetof(Instance,seed));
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
 if(fallbackSurface_.texture.id)UnloadTexture(fallbackSurface_.texture);
 fallbackSurface_.texture={};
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
   a.properties[3]=float(type);a.seed=float(stellarSeed(o)%4093u);data.push_back(a);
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
 // rlSetBlendMode may flush raylib's batch and change GL program/VAO.
 // Always set the raw program and uniforms AFTER blend-state transitions.
 rlDrawRenderBatchActive();
 auto pass=[&](int mode){
  rlSetBlendMode(mode==0?BLEND_ALPHA:BLEND_ADDITIVE);
  if(mode==0)rlDisableColorBlend();else rlEnableColorBlend();
  if(hasDisc){rlEnableDepthTest();if(mode==0)rlEnableDepthMask();else rlDisableDepthMask();}else rlDisableDepthTest();
  rlEnableShader(shader_);
  rlSetUniform(uniforms_[0],c.hi.data(),RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[1],c.lo.data(),RL_SHADER_UNIFORM_VEC3,1);
  rlSetUniform(uniforms_[2],forward,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[3],right,RL_SHADER_UNIFORM_VEC3,1);rlSetUniform(uniforms_[4],up,RL_SHADER_UNIFORM_VEC3,1);
  rlSetUniform(uniforms_[5],viewport,RL_SHADER_UNIFORM_VEC2,1);rlSetUniform(uniforms_[6],&focal,RL_SHADER_UNIFORM_FLOAT,1);
  float halo=halos?1.f:0.f,lin=linear?1.f:0.f,ev=float(exposure);
  rlSetUniform(uniforms_[7],&halo,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[8],&lin,RL_SHADER_UNIFORM_FLOAT,1);rlSetUniform(uniforms_[9],&ev,RL_SHADER_UNIFORM_FLOAT,1);
  rlSetUniform(uniforms_[10],&mode,RL_SHADER_UNIFORM_INT,1);rlSetUniform(uniforms_[11],surface_.data(),RL_SHADER_UNIFORM_VEC4,1);
  rlEnableVertexArray(vao_);rlDrawVertexArrayInstanced(0,6,int(ids.size()));rlDisableVertexArray();rlDisableShader();
 };
 if(hasDisc)pass(0);pass(1);
 rlEnableColorBlend();rlSetBlendMode(BLEND_ALPHA);rlEnableDepthMask();rlDisableDepthTest();
}
bool StarGpu::drawFallbackSurface(const Object& star,const Camera& cam,float x,float y,float radius,bool linear,double exposure){
 const auto seed=stellarSeed(star);
 const auto tint=stellarTint(star),right=cam.right(),up=cam.up(),forward=cam.forward();
 // Limit texture uploads while the camera is stationary. Pausing keeps the same phase.
 const double time=std::floor(surface_[0]*24.)/24.;
 const double gain=linear?1.:std::exp2(exposure);
 const double fine=std::clamp((double(radius)-42.)/52.,0.,1.);
 const std::array<double,16> parameters{right.x,right.y,right.z,up.x,up.y,up.z,
  forward.x,forward.y,forward.z,tint.x,tint.y,tint.z,time,surface_[1],surface_[3],fine};
 auto& cache=fallbackSurface_;
 if(!cache.texture.id||cache.seed!=seed||cache.parameters!=parameters||cache.gain!=gain||cache.linear!=linear){
  constexpr int size=fallbackSurfaceSize;
  std::array<Color,size*size> pixels{};
  const double angle=.035*time,c=std::cos(angle),s=std::sin(angle);
  const bool detail=surface_[1]>.5f;
  const double warm=smoothUnit((tint.x-tint.z+.05)/.32);
  for(int row=0;row<size;++row)for(int col=0;col<size;++col){
   const double sx=2.*(col+.5)/size-1.,sy=1.-2.*(row+.5)/size;
   const double distance=std::hypot(sx,sy);
   const double alpha=std::clamp((1.-distance)*size*.5+.5,0.,1.);
   if(alpha==0.)continue;
   const double mu=std::sqrt(std::max(0.,1.-distance*distance));
   const Vec n=(right*sx+up*sy)/std::max(1.,distance)-forward*mu;
   const Vec p{c*n.x+s*n.z,n.y,-s*n.x+c*n.z};
   const double flow=surfaceNoise(p*6.+Vec{time*.4,0.,0.},seed)-.5;
   const Vec q=p+Vec{flow*.037,flow*-.025,flow*.018};
   const double cell=surfaceNoise(q*14.+Vec{0.,time*.9,0.},seed);
   const double fineCell=surfaceNoise(q*30.+Vec{0.,0.,time*1.35},seed^0x2479u);
   // Bright interiors separated by thin, darker ridges of the evolving field.
   const double coarseLane=smoothUnit(std::abs(cell-.5)*8.);
   const double fineLane=smoothUnit(std::abs(fineCell-.5)*8.);
   const double lane=std::lerp(coarseLane,fineLane,fine*.58);
   const double spots=smoothUnit((surfaceNoise(p*5.+Vec{time*.04,0.,0.},seed^0x37a2u)-.7)*7.);
   const double heat=.52+.66*lane+.18*cell-.24*spots*surface_[3];
   const double limb=.20+.80*std::sqrt(mu);
   const double energy=limb*(detail?heat*.76:(.92+.08*lane)*1.25);
   const double hot=detail?warm*smoothUnit((heat-.55)/.68):0.;
   const double dye=detail?warm:0.;
   pixels[row*size+col]={
    displayByte(tint.x*energy,gain,linear),
    displayByte(tint.y*energy*(1.-dye*.47+hot*.40),gain,linear),
    displayByte(tint.z*energy*(1.-dye*.76+hot*.56),gain,linear),
    static_cast<unsigned char>(alpha*255.+.5)
   };
  }
  rlDrawRenderBatchActive();
  if(cache.texture.id)UpdateTexture(cache.texture,pixels.data());
  else{
   Image image{pixels.data(),size,size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
   cache.texture=LoadTextureFromImage(image);
   if(!cache.texture.id)return false;
   SetTextureFilter(cache.texture,TEXTURE_FILTER_BILINEAR);
  }
  cache.parameters=parameters;
  cache.seed=seed;
  cache.gain=gain;
  cache.linear=linear;
 }
 const float size=float(fallbackSurfaceSize);
 DrawTexturePro(cache.texture,{0,0,size,size},{x-radius,y-radius,2*radius,2*radius},{0,0},0,WHITE);
 return true;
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
  if(halos&&opaque&&surface_[2]>.5f){
   const Color edge{0,0,0,0};
   DrawCircleGradient(int(p->x),int(p->y),radius*1.12f,color(tint,.38),edge);
   DrawCircleGradient(int(p->x),int(p->y),radius*1.34f,color(tint,.17),edge);
  }
  if(halos&&flux>.5){Color edge=color(tint,0);edge.a=0;Color core=color(tint,std::min(.55,flux*.06));DrawCircleGradient(int(p->x),int(p->y),radius+halo,core,edge);}
  if(opaque){
   // Opaque disc must replace far sources, even in safe mode.
   EndBlendMode();
   if(!drawFallbackSurface(o,cam,center.x,center.y,radius,linear,exposure)){
    double brightness=std::clamp(gain,.2,1.);
    DrawCircleGradient(int(p->x),int(p->y),radius,color(tint,.88*brightness),color(tint,.23*brightness));
   }
   BeginBlendMode(BLEND_ADDITIVE);
  }else DrawCircleV(center,radius,color(tint,std::clamp(flux*.35,.035,1.)));
 }
 EndBlendMode();
}
}
