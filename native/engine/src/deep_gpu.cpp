#include "atlas/deep_gpu.hpp"
#include "atlas/graphics_assets.hpp"
#include "atlas/stellar.hpp"
#include "rlgl.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <fstream>
#include <stdexcept>
#include <unordered_set>
namespace ua {
namespace {
constexpr const char* fragment=R"GLSL(#version 330 core
uniform vec3 observer,viewForward,viewRight,viewUp;
uniform vec2 viewport;
uniform vec3 structureAxes,structureLight,noiseOffset;
uniform float armCount,armWinding,armPhase,photoScale;
uniform int morphology,steps,dustOn,photoOn,overlayOn;
uniform sampler2D galaxyPhoto,nebulaVolume;
uniform int nebulaVolumeOn;
out vec4 finalColor;
float hash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float n(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),f.x),f.y),f.z);
}
float nebulaDensity(vec3 p){
 vec3 q=clamp(p,0.,1.)*63.;
 float z=floor(q.z),z1=min(63.,z+1.);
 vec2 a=(vec2(mod(z,8.),floor(z/8.))*64.+q.xy+.5)/512.;
 vec2 b=(vec2(mod(z1,8.),floor(z1/8.))*64.+q.xy+.5)/512.;
 return mix(texture(nebulaVolume,a).r,texture(nebulaVolume,b).r,fract(q.z));
}
float fbm(vec3 p){return .58*n(p)+.27*n(p*2.03)+.15*n(p*4.11);}
void medium(vec3 p,vec3 ray,out vec3 emission,out float extinction){
 float r=length(p.xz),y=abs(p.y),s=length(p);
 vec3 q=p*5.+noiseOffset;
 float fog=fbm(q),edge=1.-smoothstep(1.,1.35,s);
 float glow=0.,dust=0.;
 vec3 tint=vec3(.62,.75,1.);
 if(morphology==0){
  float turn=armWinding*r*(1.+(structureAxes.z-.815)*2.8*(1.-r));
  float arm=pow(.5+.5*cos(armCount*(atan(p.z,p.x)-turn)+armPhase),structureLight.y);
  float disc=exp(-r*3.2/structureAxes.x-y*25./structureAxes.y)*(1.-smoothstep(.85,1.08,r));
  float bulge=exp(-s*10.);
  glow=disc*(.25+arm*2.4)+bulge*6.*structureLight.x;
  // A thin, clumpy dust layer offset from the luminous spiral ridge.
  float dustLane=pow(.5+.5*cos(armCount*(atan(p.z,p.x)-turn)+armPhase-.48),9.);
  float clouds=smoothstep(.22,.74,fbm(q*2.7+vec3(3.,7.,1.)));
  dust=exp(-r*2.8/structureAxes.x-y*65./structureAxes.y)*dustLane*(.28+clouds*2.1)*3.*structureLight.z;
  tint=mix(vec3(.44,.62,1.),vec3(1.,.72,.38),exp(-r*5.));
 }else if(morphology==1){
  float ell=length(p/(vec3(.74,.38,.55)*structureAxes));
  glow=3.*exp(-ell*4.);dust=.08*glow;tint=vec3(1.,.77,.5);
 }else if(morphology==2){
  glow=exp(-length(p.xz/structureAxes.xz)*2.8-y*8./structureAxes.y)*pow(fog,2.)*4.;dust=glow*.35;tint=mix(vec3(.38,.58,1.),vec3(1.,.42,.32),fog);
 }else if(morphology==3){
  glow=2.2*pow(1.+s*s*24./(structureAxes.x*structureAxes.x),-2.5);dust=0.;tint=vec3(1.,.85,.64);
 }else{
  float filaments=smoothstep(.35,.76,fog);
  if(nebulaVolumeOn==1)filaments=mix(filaments,nebulaDensity(p/2.7+.5),.85);
  glow=filaments*pow(max(0.,1.-length(p/structureAxes)/1.35),1.2)*3.;
  dust=glow*(.5+1.6*n(q*1.7));tint=mix(vec3(.14,.46,1.),vec3(1.,.12,.32),smoothstep(.2,.8,n(q*.7)));
 }
 if(photoOn==1&&morphology<3){
  vec2 uv=vec2(p.x,p.z)*(.5/max(.05,photoScale))+.5;
  if(any(lessThan(uv,vec2(0.)))||any(greaterThan(uv,vec2(1.)))){emission=vec3(0.);extinction=0.;return;}
  vec3 observed=texture(galaxyPhoto,uv).rgb;
  vec3 light=pow(max(observed-vec3(.035),vec3(0.)),vec3(2.2));
  float depth=morphology==1?.23:.09;
  float vertical=exp(-y/depth);
  // A bounded inferred dust component only for oblique views: the original
  // face-on column already contains the observed attenuation.
  float inclination=1.-abs(ray.y);
  float luminance=dot(light,vec3(.2126,.7152,.0722));
  float lane=pow(max(0.,1.-luminance*3.),2.)*smoothstep(.2,.8,fog);
  float thin=exp(-y/max(.015,depth*.24));
  float inferredDust=(morphology==1?.10:.70)*lane*thin*inclination;
  emission=light*vertical/(2.*depth)*2.5*edge;
  extinction=dustOn==1?inferredDust*edge:0.;return;
 }
 emission=tint*glow*edge;extinction=(dustOn==1?dust:0.)*edge;
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y;
 vec3 d=normalize(viewForward+1.1547005*(viewRight*uv.x+viewUp*uv.y));
 float b=dot(observer,d),h=b*b-dot(observer,observer)+1.35*1.35;
 vec3 base=overlayOn==1?vec3(0.):vec3(.001,.002,.006),col=vec3(0.);
 float trans=1.;
 if(h>=0.){
  float a=max(0.,-b-sqrt(h)),e=-b+sqrt(h);
  if(e>a){
   float ds=(e-a)/float(max(1,steps));
   for(int i=0;i<80;i++){
    if(i>=steps||trans<.005)break;
    vec3 emit;float sigma;medium(observer+d*(a+(float(i)+.5)*ds),d,emit,sigma);
    float absorb=exp(-sigma*ds);
    col+=trans*emit*(sigma>1e-5?(1.-absorb)/sigma:ds);trans*=absorb;
   }
  }
 }
 col+=base*trans;finalColor=vec4(pow(clamp(1.-exp(-col),0.,1.),vec3(1./2.2)),1.);
}
)GLSL";
constexpr const char* evolutionFragment=R"GLSL(#version 330 core
uniform vec2 viewport;
uniform float age,clockTime,displayRadius,temperature,shellRadius,flash,zoom;
uniform int stage,compactKind,steps,magneticMap;
out vec4 finalColor;
float hashE(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float noiseE(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(hashE(i),hashE(i+vec3(1,0,0)),f.x),mix(hashE(i+vec3(0,1,0)),hashE(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(hashE(i+vec3(0,0,1)),hashE(i+vec3(1,0,1)),f.x),mix(hashE(i+vec3(0,1,1)),hashE(i+vec3(1,1,1)),f.x),f.y),f.z);
}
vec3 tempColor(){
 return mix(vec3(1.,.43,.16),mix(vec3(1.,.95,.79),vec3(.52,.72,1.),smoothstep(6000.,20000.,temperature)),smoothstep(3500.,6000.,temperature));
}
void main(){
 vec2 uv=(gl_FragCoord.xy-.5*viewport)/viewport.y*2.6/zoom;
 float r=length(uv);vec3 color=vec3(.001,.002,.006),tint=tempColor();
 if(stage<=1){
  float disk=1.-smoothstep(displayRadius-.004,displayRadius+.004,r);
  vec3 n=vec3(uv/max(displayRadius,.001),sqrt(max(0.,1.-r*r/(displayRadius*displayRadius))));
  float gran=noiseE(n*(stage==1?13.:28.)+vec3(clockTime*.12,0,0));
  color+=tint*(disk*(.45+.55*n.z)*(.6+.65*gran)+.09*exp(-max(0.,r-displayRadius)*14.));
 }else{
  // Optically thin, clumpy expanding shell; finite forward integration.
  float R=shellRadius;
  float h=R*R-r*r;
  if(h>0.){
   float chord=sqrt(h),ds=2.*chord/float(max(steps,1));
   for(int i=0;i<64;i++){
    if(i>=steps)break;
    vec3 p=vec3(uv,-chord+(float(i)+.5)*ds);
    float rad=length(p),band=(rad-R*.83)/max(.04,R*.13);
    float clump=noiseE(p/max(R,.001)*12.+vec3(age*4.));
    float filament=noiseE(p/max(R,.001)*27.);
    float den=exp(-band*band)*(.15+.85*clump*filament)*ds/max(R,.1);
    color+=mix(vec3(.19,.48,1.),vec3(1.,.22,.08),clump)*den*1.8;
   }
  }
  if(stage==2)color+=vec3(1.,.8,.53)*flash*(2.*exp(-r*r/.022)+.25*exp(-r*4.));
  else if(compactKind==1){
   float phase=clockTime*2.4;
   vec2 axis=normalize(vec2(cos(phase),.5+.35*sin(phase)));
   float along=dot(uv,axis),across=length(uv-axis*along);
   float jet=exp(-across*across/max(.0001,.004*abs(along)))*exp(-abs(along)*3.);
   float pulse=.35+.65*pow(.5+.5*cos(phase),5.);
   color+=vec3(.45,.72,1.)*(jet*.8*pulse+2.*exp(-r*r/.002));
   // Analytic charged-particle helices around the moving projected axis.
   for(int j=0;j<20;j++){
    float q=fract(clockTime*.23+float(j)/20.);
    float theta=q*19.+float(j)*2.39996;
    vec2 pos=axis*(q-.5)*1.25+vec2(-axis.y,axis.x)*(.07*cos(theta)) + axis*(.025*sin(theta));
    vec2 delta=uv-pos;color+=vec3(.26,.65,1.)*exp(-dot(delta,delta)/.00012)*sin(3.14159265*q)*.14;
   }
  }else if(compactKind==2){
   float ring=(r-.055)/.015;color+=vec3(1.,.49,.18)*exp(-ring*ring)*.7;
  }else color+=vec3(.65,.83,1.)*exp(-r*r/.0012);
 }
 // Optional illustrative projected dipole map, rotating with the magnetic axis.
 if(magneticMap==1&&(stage<=1||compactKind==1)){
  float coreR=stage<=1?displayRadius:.045;
  float angle=clockTime*.45;
  vec2 axis=normalize(vec2(.45*cos(angle),1.));
  float mu=dot(uv,axis)/max(r,.001);
  float L=r/max(.025,1.-mu*mu);
  float field=pow(coreR/max(r,coreR),3.)*sqrt(1.+3.*mu*mu);
  float lines=1.-smoothstep(.035,.12,abs(fract(L*8.)-.5));
  float mask=smoothstep(coreR,coreR+.02,r)*(1.-smoothstep(.85,1.15,r));
  color+=mix(vec3(.12,.22,.85),vec3(.16,.95,.62),sqrt(clamp(field,0.,1.)))*lines*mask*(.07+.65*sqrt(field));
 }
 finalColor=vec4(pow(clamp(1.-exp(-max(color,vec3(0.))),0.,1.),vec3(1./2.2)),1.);
}
)GLSL";
void vec(Shader s,const char* name,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,name),a,SHADER_UNIFORM_VEC3);}
void integer(Shader s,const char* name,int x){SetShaderValue(s,GetShaderLocation(s,name),&x,SHADER_UNIFORM_INT);}
}
DeepGpu::~DeepGpu(){if(nebulaVolume_.id)UnloadTexture(nebulaVolume_);if(evolution_.id)UnloadShader(evolution_);if(volume_.id)UnloadShader(volume_);if(photo_.id)UnloadTexture(photo_);if(photoImage_.data)UnloadImage(photoImage_);}
void DeepGpu::configure(std::string_view id,const std::filesystem::path& data,const Object* catalog){
 if(photo_.id)UnloadTexture(photo_);if(photoImage_.data)UnloadImage(photoImage_);
 photo_={};photoImage_={};photoScale_=1.;profile_=id.empty()?GalaxyProfile{}:galaxyProfile(id);
 if(catalog&&catalog->kind==Kind::galaxy)profile_=galaxyProfile(*catalog);
 if(!id.empty()&&!data.empty()){
  std::string key;
  for(unsigned char c:id)key+=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')?char(c):'_';
  auto path=data/"galaxy-images"/(std::to_string(deepSeed(id))+"-"+key+".jpg");
  if(std::filesystem::exists(path)){
   auto scalePath=path;scalePath.replace_extension(".scale");std::ifstream scaleFile(scalePath);
   double scale=1.;if(scaleFile>>scale&&std::isfinite(scale))photoScale_=std::clamp(scale,.05,64.);
   photoImage_=LoadImage(path.string().c_str());
   if(photoImage_.data&&photoImage_.width>0&&photoImage_.height>0){photo_=LoadTextureFromImage(photoImage_);if(photo_.id)SetTextureFilter(photo_,TEXTURE_FILTER_BILINEAR);}
  }
 }
 observed_=GalaxyCatalogIndex{};archiveIndex_=GalaxyCatalogIndex{};archive_.clear();residentIds_.clear();archiveGeneration_=-2;pinnedTarget_.reset();catalog_=nullptr;
 population_=GalaxyPopulation{};populationKind_=DeepKind::nebula;localValid_=false;count_=0;points_.clear();ids_.clear();drawnOverview_.clear();drawnLocal_.clear();overviewStarIds_.clear();stars_.invalidate();localStars_.invalidate();
}
void DeepGpu::attachCatalog(const GalaxyFrame& frame,const std::vector<Object>& catalog,std::size_t count){
 observed_.reset(frame,catalog,count);catalog_=&catalog;localValid_=false;count_=0;
 residentIds_.clear();
 for(std::size_t i=0;i<std::min(count,catalog.size());++i)if(catalog[i].kind==Kind::star&&!isProcedural(catalog[i]))residentIds_.insert(catalog[i].id);
}
void DeepGpu::updateArchive(const GalaxyFrame& frame,const std::vector<Object>& stars,int generation){
 if(!catalog_||generation==archiveGeneration_)return;
 archiveGeneration_=generation;archive_.clear();archive_.reserve(stars.size());
 std::unordered_set<std::string> seen;
 for(const auto& o:stars)if(!residentIds_.contains(o.id)&&seen.insert(o.id).second)archive_.push_back(o);
 archiveIndex_.reset(frame,archive_,archive_.size());localValid_=false;
}
void DeepGpu::pinTarget(std::optional<Object> star){
 if(!star&&!pinnedTarget_)return;
 if(star&&pinnedTarget_&&star->id==pinnedTarget_->id&&(star->position-pinnedTarget_->position).length()==0.)return;
 pinnedTarget_=std::move(star);localValid_=false;
}
Object DeepGpu::observedObject(const GalaxyCatalogPoint& p)const{
 Object o=catalog_->at(p.index);o.position=p.position;return o;
}
std::optional<Object> DeepGpu::catalogStar(std::string_view id)const{
 if(!catalog_)return {};
 if(auto p=observed_.find(*catalog_,id))return observedObject(*p);
 if(auto p=archiveIndex_.find(archive_,id)){Object o=archive_[p->index];o.position=p->position;return o;}
 if(pinnedTarget_&&!isProcedural(*pinnedTarget_)&&lowercase(pinnedTarget_->id)==lowercase(std::string(id)))return pinnedTarget_;
 return {};
}
void DeepGpu::prepare(DeepKind kind,std::uint32_t seed){
 if(kind==populationKind_&&seed==populationSeed_&&population_.size())return;
 auto p=profile_;p.kind=kind;
 if(photographed()){
  population_.reset(p,seed,[&](Vec v){
   double u=.5+.5*v.x/photoScale_,t=.5+.5*v.z/photoScale_;if(u<0||u>=1||t<0||t>=1)return 0.;
   auto c=GetImageColor(photoImage_,int(u*photoImage_.width),int(t*photoImage_.height));
   double l=(.2126*c.r+.7152*c.g+.0722*c.b)/255.;return std::pow(std::max(0.,l-.035),2.2);
  });
 }else population_.reset(p,seed);
 populationKind_=kind;populationSeed_=seed;localValid_=false;drawnOverview_.clear();drawnLocal_.clear();
}
std::optional<Object> DeepGpu::address(std::uint64_t id)const{if(id>=population_.size())return {};auto o=population_.star(id);if(pinnedTarget_&&pinnedTarget_->id==o.id)return o;if(occupied(o.position))return {};return o;}
std::optional<Object> DeepGpu::nearest(const Camera& cam)const{
 Vec p=cam.position*profile_.radiusPc;
 auto stars=population_.nearby(p,observed_.size()||archiveIndex_.size()?64:1);
 auto observed=observed_.nearby(p,1,profile_.radiusPc*5.);
 std::optional<Object> best;
 if(!observed.empty())best=observedObject(observed.front());
 auto archived=archiveIndex_.nearby(p,1,profile_.radiusPc*5.);
 if(!archived.empty()&&(!best||(archived.front().position-p).length()<(best->position-p).length())){
  best=archive_[archived.front().index];best->position=archived.front().position;
 }
 if(pinnedTarget_&&(!best||(pinnedTarget_->position-p).length()<(best->position-p).length()))best=pinnedTarget_;
 for(const auto& o:stars)if(!occupied(o.position)){
  if(!best||(o.position-p).length()<(best->position-p).length())best=o;
  break;
 }
 return best;
}
std::optional<std::pair<Object,double>> DeepGpu::systemEntry(Vec from,Vec to)const{
 if(!localValid_)return {};
 from=from*profile_.radiusPc;to=to*profile_.radiusPc;
 std::optional<std::pair<Object,double>> best;
 for(const auto& o:local_)if(isProcedural(o)){
  // An archive update invalidates localValid_ before this cache is reused.
  if(auto t=galaxySystemEntry(from,to,o.position)){
   if(!best||*t<best->second||(*t==best->second&&o.id<best->first.id))best=std::pair{o,*t};
  }
 }
 return best;
}
std::optional<Object> DeepGpu::pick(const Camera& cam,double x,double y,int w,int h)const{
 if(x<0||x>=w||y<0||y>=h)return {};
 Camera c=cam;c.position=c.position*profile_.radiusPc;
 std::optional<Object> best;double tolerance=std::clamp(h/50.,12.,24.),bestDistance=tolerance;
 auto score=[&](const std::optional<ScreenPoint>& p,double radius){
  if(!p||p->x<0||p->x>=w||p->y<0||p->y>=h)return std::numeric_limits<double>::infinity();
  double r=std::hypot(p->x-x,p->y-y);
  return r<=std::max(tolerance,radius)?r/std::max(1.,radius/tolerance):std::numeric_limits<double>::infinity();
 };
 // Only IDs submitted in the previous frame are eligible. A resolved
 // stellar disc may be selected anywhere on its visible surface.
 for(auto i:drawnLocal_)if(i<local_.size()){
  const auto& o=local_[i];auto p=c.project(o.position,w,h);
  double radius=p?estimatedRadiusPc(o)*h/(2*std::tan(pi/6)*p->depth):0.;
  double r=score(p,radius);
  if(r<bestDistance){best=o;bestDistance=r;}
 }
 for(auto i:drawnOverview_)if(i<points_.size()&&i<overviewStarIds_.size()){
  double r=score(cam.project(points_[i].position,w,h),0.);
  if(r<bestDistance){
   // Retrieve the canonical double-precision coordinates, not a rescaled
   // rounded render proxy.
   auto o=population_.star(overviewStarIds_[i]);
   if(!occupied(o.position)||(pinnedTarget_&&pinnedTarget_->id==o.id)){best=std::move(o);bestDistance=r;}
  }
 }
 return best;
}
bool DeepGpu::drawEvolution(double mass,double age,double time,int quality,double zoom,bool magneticMap){
 if(evolutionFailed_)return false;
 if(!evolution_.id){evolution_=LoadShaderFromMemory(nullptr,evolutionFragment);if(!evolution_.id||evolution_.id==rlGetShaderIdDefault()){evolution_={};evolutionFailed_=true;return false;}}
 auto state=stellarEvolution(mass,age);
 auto scalar=[&](const char* n,double x){float v=float(x);SetShaderValue(evolution_,GetShaderLocation(evolution_,n),&v,SHADER_UNIFORM_FLOAT);};
 float vp[]={float(GetRenderWidth()),float(GetRenderHeight())};SetShaderValue(evolution_,GetShaderLocation(evolution_,"viewport"),vp,SHADER_UNIFORM_VEC2);
 scalar("age",age);scalar("clockTime",time);scalar("temperature",state.temperatureK);scalar("shellRadius",state.shellRadius);scalar("flash",state.pulse);scalar("zoom",zoom);
 scalar("displayRadius",std::clamp(.15+.12*std::log10(std::max(.1,state.radiusSolar)),.08,.65));
 integer(evolution_,"magneticMap",magneticMap?1:0);integer(evolution_,"stage",int(state.stage));integer(evolution_,"compactKind",state.neutronStar?1:state.blackHole?2:0);integer(evolution_,"steps",24+20*std::clamp(quality,0,2));
 BeginShaderMode(evolution_);DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),WHITE);EndShaderMode();return true;
}
void DeepGpu::draw(const Camera& cam,DeepKind kind,std::uint32_t seed,std::size_t count,int steps,bool dust,bool showStars,std::string_view omitStar,bool overlay){
 drawnOverview_.clear();drawnLocal_.clear();
 if(!volume_.id){volume_=LoadShaderFromMemory(nullptr,fragment);if(!volume_.id||volume_.id==rlGetShaderIdDefault()){volume_={};throw std::runtime_error("Deep space shader compilation failed");}nebulaVolume_=loadFloatAsset("nebula.uaf",512,512);}
 vec(volume_,"observer",cam.position);vec(volume_,"viewForward",cam.forward());vec(volume_,"viewRight",cam.right());vec(volume_,"viewUp",cam.up());
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(volume_,GetShaderLocation(volume_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 const auto model=deepStructure(seed);
 vec(volume_,"structureAxes",model.axes);vec(volume_,"structureLight",model.light);
 vec(volume_,"noiseOffset",model.offset);
 float arms=float(model.arms),winding=float(model.winding),phase=float(model.phase);
 SetShaderValue(volume_,GetShaderLocation(volume_,"armCount"),&arms,SHADER_UNIFORM_FLOAT);
 SetShaderValue(volume_,GetShaderLocation(volume_,"armWinding"),&winding,SHADER_UNIFORM_FLOAT);
 SetShaderValue(volume_,GetShaderLocation(volume_,"armPhase"),&phase,SHADER_UNIFORM_FLOAT);
 float imageScale=float(photoScale_);SetShaderValue(volume_,GetShaderLocation(volume_,"photoScale"),&imageScale,SHADER_UNIFORM_FLOAT);
 integer(volume_,"photoOn",photographed()&&kind<DeepKind::cluster?1:0);
 integer(volume_,"overlayOn",overlay?1:0);
 integer(volume_,"morphology",int(kind));integer(volume_,"steps",steps);integer(volume_,"dustOn",dust?1:0);
 if(overlay)BeginBlendMode(BLEND_ADDITIVE);
 BeginShaderMode(volume_);integer(volume_,"nebulaVolumeOn",nebulaVolume_.id?1:0);if(nebulaVolume_.id)SetShaderValueTexture(volume_,GetShaderLocation(volume_,"nebulaVolume"),nebulaVolume_);if(photographed())SetShaderValueTexture(volume_,GetShaderLocation(volume_,"galaxyPhoto"),photo_);DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),WHITE);EndShaderMode();
 if(overlay)EndBlendMode();
 const bool galaxy=kind<DeepKind::cluster;
 const double localWeight=galaxy?galaxyLocalWeight(cam.position.length()):0.;
 if(galaxy){
  prepare(kind,seed);
  if(!showStars){localValid_=false;return;}
  if(localWeight>0.){
   Camera physical=cam;physical.position=cam.position*profile_.radiusPc;
   if(!localValid_||(physical.position-localOrigin_).length()>std::clamp(local_.empty()?3.:(local_.back().position-localOrigin_).length()*.2,.001,3.)){
    local_=population_.nearby(physical.position,2048);
    if(observed_.size()||archiveIndex_.size()||pinnedTarget_){
     std::erase_if(local_,[&](const Object& o){return occupied(o.position);});
     // Up to 2048 resident catalog stars in the local 250pc neighbourhood.
     // Known stars take priority in occupied regions, not fake replacements.
     for(const auto& p:observed_.nearby(physical.position,2048,250.))local_.push_back(observedObject(p));
     for(const auto& p:archiveIndex_.nearby(physical.position,2048,250.)){
      Object o=archive_[p.index];o.position=p.position;
      if(!pinnedTarget_||o.id!=pinnedTarget_->id)local_.push_back(std::move(o));
     }
     if(pinnedTarget_){
      std::erase_if(local_,[&](const Object& o){return o.id==pinnedTarget_->id;});
      local_.push_back(*pinnedTarget_);
     }
     std::sort(local_.begin(),local_.end(),[&](const Object& a,const Object& b){return (a.position-physical.position).length()<(b.position-physical.position).length();});
    }
    localOrigin_=physical.position;localValid_=true;
    localIds_.resize(local_.size());std::iota(localIds_.begin(),localIds_.end(),std::size_t(0));localStars_.invalidate();
   }
  }else localValid_=false;
 }
 if(!showStars){localValid_=false;return;}
 // Integrated light is already in the volume. Fade the subdued overview
 // samples out over a broad shell rather than replacing them abruptly.
 const double overviewWeight=galaxy?1.-localWeight:1.;
 // The unresolved volume already accounts for integrated starlight. Keep
 // the finite sample subtle rather than drawing a bright artificial swarm.
 const double overviewEV=(galaxy?(photographed()?-5.5:-3.5):0.)+std::log2(std::max(1e-8,overviewWeight));
 if(overviewWeight>0.){
 if(kind!=kind_||seed!=seed_||count!=count_){
  points_.clear();overviewStarIds_.clear();points_.reserve(count);ids_.resize(count);std::iota(ids_.begin(),ids_.end(),std::size_t(0));
  if(kind<DeepKind::cluster){
   // A stratified subset of the actual virtual IDs, not an unrelated point cloud.
   auto n=population_.size();
   for(std::size_t i=0;i<count;++i){
    auto id=(std::uint64_t(i)*n+n/2)/count;
    auto o=population_.star(id);if(observed_.occupied(o.position))continue;overviewStarIds_.push_back(id);o.position=o.position/profile_.radiusPc;points_.push_back(std::move(o));
   }
  }else for(auto p:generateDeepPoints(kind,seed,count)){Object o;o.position=p;o.kind=Kind::star;points_.push_back(std::move(o));}
  ids_.resize(points_.size());std::iota(ids_.begin(),ids_.end(),std::size_t(0));
  kind_=kind;seed_=seed;count_=count;stars_.invalidate();
 }
  if(galaxy&&localValid_){
   std::unordered_set<std::string_view> nearby;
   nearby.reserve(local_.size());
   for(const auto& o:local_)nearby.insert(o.id);
   std::vector<std::size_t> filtered;filtered.reserve(ids_.size());
   for(auto i:ids_)if(!nearby.contains(points_[i].id)&&points_[i].id!=omitStar)filtered.push_back(i);
   drawnOverview_=std::move(filtered);
  }else drawnOverview_=ids_;
  if(galaxy&&(archiveIndex_.size()||pinnedTarget_))std::erase_if(drawnOverview_,[&](auto i){return occupied(points_[i].position*profile_.radiusPc)&&(!pinnedTarget_||points_[i].id!=pinnedTarget_->id);});
  stars_.draw(points_,drawnOverview_,cam,GetScreenWidth(),GetScreenHeight(),true,false,false,overviewEV);
 }
 if(galaxy&&localValid_&&localWeight>0.){
  Camera physical=cam;physical.position=cam.position*profile_.radiusPc;
  const double ev=std::log2(std::max(1e-8,localWeight));
  drawnLocal_=localIds_;
  if(!omitStar.empty())std::erase_if(drawnLocal_,[&](std::size_t i){return local_[i].id==omitStar;});
  localStars_.draw(local_,drawnLocal_,physical,GetScreenWidth(),GetScreenHeight(),false,false,true,ev);
 }
}
}
