#include "atlas/deep_gpu.hpp"
#include "rlgl.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>
namespace ua {
namespace {
constexpr const char* fragment=R"GLSL(#version 330 core
uniform vec3 observer,viewForward,viewRight,viewUp;
uniform vec2 viewport;
uniform float seed,armCount,armWinding,armPhase;
uniform int morphology,steps,dustOn,photoOn;
uniform sampler2D galaxyPhoto;
out vec4 finalColor;
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float n(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
}
float fbm(vec3 p){return .58*n(p)+.27*n(p*2.03)+.15*n(p*4.11);}
void medium(vec3 p,out vec3 emission,out float extinction){
 float r=length(p.xz),y=abs(p.y),s=length(p);
 vec3 q=p*5.+vec3(seed);
 float fog=fbm(q),edge=1.-smoothstep(1.,1.35,s);
 float glow=0.,dust=0.;
 vec3 tint=vec3(.62,.75,1.);
 if(morphology==0){
  float arm=pow(.5+.5*cos(armCount*(atan(p.z,p.x)-armWinding*r)+armPhase),5.);
  float disc=exp(-r*3.2-y*25.)*(1.-smoothstep(.85,1.08,r));
  float bulge=exp(-s*10.);
  glow=disc*(.25+arm*2.4)+bulge*6.;
  dust=disc*arm*max(0.,fog-.25)*2.8;
  tint=mix(vec3(.44,.62,1.),vec3(1.,.72,.38),exp(-r*5.));
 }else if(morphology==1){
  float ell=length(p/vec3(.74,.38,.55));
  glow=3.*exp(-ell*4.);dust=.08*glow;tint=vec3(1.,.77,.5);
 }else if(morphology==2){
  glow=exp(-r*2.8-y*8.)*pow(fog,2.)*4.;dust=glow*.35;tint=mix(vec3(.38,.58,1.),vec3(1.,.42,.32),fog);
 }else if(morphology==3){
  glow=2.2*pow(1.+s*s*24.,-2.5);dust=0.;tint=vec3(1.,.85,.64);
 }else{
  float filaments=smoothstep(.35,.76,fog);
  glow=filaments*pow(max(0.,1.-s/1.35),1.2)*3.;
  dust=glow*(.5+1.6*n(q*1.7));tint=mix(vec3(.14,.46,1.),vec3(1.,.12,.32),smoothstep(.2,.8,n(q*.7)));
 }
 if(photoOn==1&&morphology<3){
  vec2 uv=vec2(p.x,p.z)*.5+.5;
  if(any(lessThan(uv,vec2(0.)))||any(greaterThan(uv,vec2(1.)))){emission=vec3(0.);extinction=0.;return;}
  vec3 observed=texture(galaxyPhoto,uv).rgb;
  vec3 light=pow(max(observed-vec3(.035),vec3(0.)),vec3(2.2));
  float depth=morphology==1?.23:.09;
  emission=light*exp(-y/depth)/(2.*depth)*2.5;
  extinction=0.;return;
 }
 emission=tint*glow*edge;extinction=(dustOn==1?dust:0.)*edge;
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 d=normalize(viewForward+1.1547005*(viewRight*uv.x+viewUp*uv.y));
 float b=dot(observer,d),h=b*b-dot(observer,observer)+1.35*1.35;
 vec3 base=vec3(.001,.002,.006),col=vec3(0.);
 float trans=1.;
 if(h>=0.){
  float a=max(0.,-b-sqrt(h)),e=-b+sqrt(h);
  if(e>a){
   float ds=(e-a)/float(steps);
   for(int i=0;i<80;i++){
    if(i>=steps||trans<.005)break;
    vec3 emit;float sigma;medium(observer+d*(a+(float(i)+.5)*ds),emit,sigma);
    float absorb=exp(-sigma*ds);
    col+=trans*emit*(sigma>1e-5?(1.-absorb)/sigma:ds);trans*=absorb;
   }
  }
 }
 col+=base*trans;finalColor=vec4(pow(clamp(1.-exp(-col),0.,1.),vec3(1./2.2)),1.);
}
)GLSL";
void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void integer(Shader s,const char* name,int x){SetShaderValue(s,GetShaderLocation(s,name),&x,SHADER_UNIFORM_INT);}
}
DeepGpu::~DeepGpu(){if(volume_.id)UnloadShader(volume_);if(photo_.id)UnloadTexture(photo_);if(photoImage_.data)UnloadImage(photoImage_);}
void DeepGpu::configure(std::string_view id,const std::filesystem::path& data){
 if(photo_.id)UnloadTexture(photo_);if(photoImage_.data)UnloadImage(photoImage_);
 photo_={};photoImage_={};profile_=id.empty()?GalaxyProfile{}:galaxyProfile(id);
 if(!id.empty()&&!data.empty()){
  std::string key;
  for(unsigned char c:id)key+=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')?char(c):'_';
  auto path=data/"galaxy-images"/(std::to_string(deepSeed(id))+"-"+key+".jpg");
  if(std::filesystem::exists(path)){
   photoImage_=LoadImage(path.string().c_str());
   if(photoImage_.data&&photoImage_.width>0&&photoImage_.height>0){photo_=LoadTextureFromImage(photoImage_);if(photo_.id)SetTextureFilter(photo_,TEXTURE_FILTER_BILINEAR);}
  }
 }
 population_=GalaxyPopulation{};populationKind_=DeepKind::nebula;localValid_=false;count_=0;localStars_.invalidate();
}
void DeepGpu::prepare(DeepKind kind,std::uint32_t seed){
 if(kind==populationKind_&&seed==populationSeed_&&population_.size())return;
 auto p=profile_;p.kind=kind;
 if(photographed()){
  population_.reset(p,seed,[&](Vec v){
   double u=.5+.5*v.x,t=.5+.5*v.z;if(u<0||u>=1||t<0||t>=1)return 0.;
   auto c=GetImageColor(photoImage_,int(u*photoImage_.width),int(t*photoImage_.height));
   double l=(.2126*c.r+.7152*c.g+.0722*c.b)/255.;return std::pow(std::max(0.,l-.035),2.2);
  });
 }else population_.reset(p,seed);
 populationKind_=kind;populationSeed_=seed;localValid_=false;
}
std::optional<Object> DeepGpu::address(std::uint64_t id)const{if(id>=population_.size())return {};return population_.star(id);}
std::optional<Object> DeepGpu::nearest(const Camera& cam)const{
 auto stars=population_.nearby(cam.position*profile_.radiusPc,1);if(stars.empty())return {};return stars.front();
}
std::optional<Object> DeepGpu::pick(const Camera& cam,double x,double y,int w,int h)const{
 if(!localValid_)return {};
 Camera c=cam;c.position=c.position*profile_.radiusPc;
 const Object* best=nullptr;double d=18.;
 for(const auto& o:local_)if(auto p=c.project(o.position,w,h)){double r=std::hypot(p->x-x,p->y-y);if(r<d){best=&o;d=r;}}
 if(best)return *best;return {};
}
void DeepGpu::draw(const Camera& cam,DeepKind kind,std::uint32_t seed,std::size_t count,int steps,bool dust,bool showStars){
 if(!volume_.id){volume_=LoadShaderFromMemory(nullptr,fragment);if(!volume_.id||volume_.id==rlGetShaderIdDefault()){volume_={};throw std::runtime_error("Deep space shader compilation failed");}}
 vec(volume_,"observer",cam.position);vec(volume_,"viewForward",cam.forward());vec(volume_,"viewRight",cam.right());vec(volume_,"viewUp",cam.up());
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())},s=float(seed%8192u)*.031f;
 SetShaderValue(volume_,GetShaderLocation(volume_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 SetShaderValue(volume_,GetShaderLocation(volume_,"seed"),&s,SHADER_UNIFORM_FLOAT);
 float arms=2.f+float(seed%4),winding=3.5f+float((seed>>8)%401)*.01f,phase=float((seed>>16)%628)*.01f;
 SetShaderValue(volume_,GetShaderLocation(volume_,"armCount"),&arms,SHADER_UNIFORM_FLOAT);
 SetShaderValue(volume_,GetShaderLocation(volume_,"armWinding"),&winding,SHADER_UNIFORM_FLOAT);
 SetShaderValue(volume_,GetShaderLocation(volume_,"armPhase"),&phase,SHADER_UNIFORM_FLOAT);
 integer(volume_,"photoOn",photographed()&&kind<DeepKind::cluster?1:0);
 integer(volume_,"morphology",int(kind));integer(volume_,"steps",steps);integer(volume_,"dustOn",dust?1:0);
 BeginShaderMode(volume_);if(photographed())SetShaderValueTexture(volume_,GetShaderLocation(volume_,"galaxyPhoto"),photo_);DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),WHITE);EndShaderMode();
 if(kind<DeepKind::cluster){
  prepare(kind,seed);
  if(!showStars)return;
  if(cam.position.length()<1.38){
   Camera physical=cam;physical.position=cam.position*profile_.radiusPc;
   if(!localValid_||(physical.position-localOrigin_).length()>std::clamp(local_.empty()?3.:(local_.back().position-localOrigin_).length()*.2,.001,3.)){
    local_=population_.nearby(physical.position,2048);localOrigin_=physical.position;localValid_=true;
    localIds_.resize(local_.size());std::iota(localIds_.begin(),localIds_.end(),std::size_t(0));localStars_.invalidate();
   }
   localStars_.draw(local_,localIds_,physical,GetScreenWidth(),GetScreenHeight());
   return;
  }
  localValid_=false;
  // The photograph is already the integrated light of unresolved stars.
  if(photographed())return;
 }
 if(!showStars)return;
 if(kind!=kind_||seed!=seed_||count!=count_){
  points_.clear();points_.reserve(count);ids_.resize(count);std::iota(ids_.begin(),ids_.end(),std::size_t(0));
  if(kind<DeepKind::cluster){
   // A stratified subset of the actual virtual IDs, not an unrelated point cloud.
   auto n=population_.size();
   for(std::size_t i=0;i<count;++i){
    auto id=(std::uint64_t(i)*n+n/2)/count;
    auto o=population_.star(id);o.position=o.position/profile_.radiusPc;points_.push_back(std::move(o));
   }
  }else for(auto p:generateDeepPoints(kind,seed,count)){Object o;o.position=p;o.kind=Kind::star;points_.push_back(std::move(o));}
  kind_=kind;seed_=seed;count_=count;stars_.invalidate();
 }
 stars_.draw(points_,ids_,cam,GetScreenWidth(),GetScreenHeight(),true);
}
}
