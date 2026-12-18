#include "atlas/additional_gpu.hpp"
#include "atlas/additional_visual.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/exoplanet.hpp"
#include "atlas/atmosphere.hpp"
#include "atlas/body_visual.hpp"
#include "atlas/deep_space.hpp"
#include "atlas/minor.hpp"
#include "atlas/minor_visual.hpp"
#include <filesystem>
#include "rlgl.h"
#include <algorithm>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform vec3 center,axisRight,axisUp,axisForward,sun,tint;
uniform vec2 viewport;
uniform vec3 noiseOffset,structureAxes,spiral;
uniform float flux,gain,irregular,spin,axialTilt,primaryVisibility,secondaryFlux;
uniform vec3 secondaryDirection;
uniform vec3 axes;
uniform vec3 exoAirTint,exoCloudParams;
uniform float exoBound,exoAirScale,exoAirDensity,exoCloudSeed,exoClock;
uniform int exoCloudSteps;
uniform int form,mapOn,observedOn,mapRelative;
uniform sampler2D surfaceMap,observedMap,orbitalAtlas,orbitalTable;
uniform int orbitalOn,orbitalDepth,orbitalColumns;
uniform int shape,blockerCount;
uniform vec4 opaqueBodies[15];
out vec4 finalColor;
float uaHash(vec3 p){return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453);}
float uaNoise(vec3 p){
 vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(uaHash(i),uaHash(i+vec3(1,0,0)),f.x),mix(uaHash(i+vec3(0,1,0)),uaHash(i+vec3(1,1,0)),f.x),f.y),
 mix(mix(uaHash(i+vec3(0,0,1)),uaHash(i+vec3(1,0,1)),f.x),mix(uaHash(i+vec3(0,1,1)),uaHash(i+vec3(1,1,1)),f.x),f.y),f.z);
}
float uaFbm(vec3 p){return .55*uaNoise(p)+.28*uaNoise(p*2.03)+.12*uaNoise(p*4.07)+.05*uaNoise(p*8.11);}
vec3 world(vec3 v){return axisRight*v.x+axisUp*v.y+axisForward*v.z;}
vec3 rotateBody(vec3 p,float angle){float c=cos(angle),s=sin(angle);return vec3(c*p.x+s*p.z,p.y,-s*p.x+c*p.z);}
vec3 rotateTilt(vec3 p,float a){float c=cos(a),s=sin(a);return vec3(c*p.x-s*p.y,s*p.x+c*p.y,p.z);}
vec3 local(vec3 p){return rotateBody(rotateTilt(world(p),-axialTilt),spin)/axes;}
vec2 minorUV(vec3 n){return vec2(fract(.5-atan(n.z,n.x)/6.2831853),.5-asin(clamp(n.y,-1.,1.))/3.14159265);}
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

// Negative displacement only: stay within the conservative ray bounds.
float excavation(vec3 n){
 if(form==3)return .52*max(0.,max(abs(n.x),max(abs(n.y),abs(n.z)))-.74);
 vec3 pole=normalize(noiseOffset-vec3(64.)+vec3(.001));
 float a=dot(n,pole);
 if(form==4){
  float t=(1.-a)/(.07+.19*structureAxes.z);
  return .11*(1.-smoothstep(.3,1.,t))+.025*(1.-smoothstep(0.,.16,abs(t-1.28)));
 }
 if(form==5)return .042*(1.-smoothstep(.0,.105,abs(a+.12*sin(7.*n.z))));
 return 0.;
}
float shapeRadius(vec3 n){
 if(observedOn==1){vec2 radialBytes=textureLod(observedMap,minorUV(n),0.).rg;return dot(radialBytes,vec2(65280.,255.))/65535.;}
 float r=1.+irregular*(2.*uaFbm(n*(2.+2.5*structureAxes.z)+noiseOffset)-1.);
 if(form==1)r*=1.+.12*exp(-abs(n.y)*7.);
 if(form==2)r*=1.-.25*exp(-n.x*n.x*18.);
 if(form>=3)r*=1.-excavation(n)*(irregular<.05?.18:1.);
 return r;
}
float field(vec3 p){float l=length(p);return l-shapeRadius(p/max(l,1e-6));}
vec3 display(vec3 c){c=max(c*gain,vec3(0));c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));}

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

float exoWeatherField(vec3 p,float seed,float clock){
 vec3 q=normalize(p)*8.+vec3(clock+seed,seed*.37,seed*.73);
 q+=.9*vec3(uaNoise(q*.47+vec3(3,0,0)),uaNoise(q*.47+vec3(0,7,0)),uaNoise(q*.47+vec3(0,0,13)));
 return clamp(.6*uaNoise(q)+.3*uaNoise(q*2.1)+.1*uaNoise(q*4.3)+.36*(climateField(p,0.).x-.45)*step(.5,climateParams.x),0.,1.);
}
float cloudDensity(vec3 p,vec3 params,float seed,float clock,int quality){
 float thickness=params.y-params.x;if(thickness<=0.)return 0.;
 float h=(length(p)-1.-params.x)/thickness;if(h<=0.||h>=1.)return 0.;
 float coverage=exoWeatherField(p,seed,clock);
 float profile=smoothstep(0.,.16,h)*(1.-smoothstep(.66,1.,h));
 if(quality<16)return smoothstep(params.z,min(.99,params.z+.24),coverage)*profile;
 vec3 q=p*(1./max(.00025,thickness))+vec3(seed*.73,seed*.39,clock*.4);
 // Low-frequency column structure plus true 3D erosion at cloud edges.
 float billow=uaNoise(q*.65),detail=.65*uaNoise(q*2.7)+.35*uaNoise(q*6.1);
 float body=coverage+.19*(billow-.5)-.12*(detail-.35);
 float top=mix(.63,1.05,billow);
 profile=smoothstep(0.,.13,h)*(1.-smoothstep(top-.25,top,h));
 return smoothstep(params.z,min(1.05,params.z+.20),body)*profile;
}
float cloudPhase(float mu){
 float g=.72;float hg=(1.-g*g)/pow(max(.04,1.+g*g-2.*g*mu),1.5);
 return clamp(.55+.35*hg,.5,3.8);
}

vec3 bodyCloud(vec3 p){return rotateBody(rotateTilt(p,-axialTilt),spin);}
float orbitalCloudDensity(vec3 p){return cloudDensity(bodyCloud(p),exoCloudParams,exoCloudSeed,exoClock,exoCloudSteps);}
float orbitalCloudSun(vec3 p){
 if(exoCloudParams.y<=exoCloudParams.x)return 1.;
 float b=dot(p,sun),l2=dot(p,p),ro=1.+exoCloudParams.y,ri=1.+exoCloudParams.x;
 float h=b*b-l2+ro*ro;if(h<=0.)return 1.;
 float lo=max(0.,-b-sqrt(h)),hi=-b+sqrt(h),inner=b*b-l2+ri*ri;
 if(inner>0.){float q=sqrt(inner),a=-b-q,z=-b+q;if(a>lo)hi=min(hi,a);else if(z>lo)lo=max(lo,z);}
 if(hi<=lo)return 1.;
 float ds=(hi-lo)/4.,tau=0.;
 for(int i=0;i<4;i++)tau+=orbitalCloudDensity(p+sun*(lo+(float(i)+.5)*ds))*1200.*ds;
 return exp(-tau);
}
bool blocked(vec3 ray,float hit){
 for(int j=0;j<15;j++){
  if(j>=blockerCount)break;
  vec4 body=opaqueBodies[j];if(body.w<=0.)continue;
  vec3 q=body.xyz/body.w;float k=dot(q,ray);
  if(k<=0.)continue;
  vec3 p=q-k*ray;float h2=1.-dot(p,p);if(h2<0.)continue;
  float t=(k-sqrt(h2))*body.w;if(t<=0.)t=(k+sqrt(h2))*body.w;
  if(t>0.&&t<hit)return true;
 }
 return false;
}
vec4 exoEnvelope(vec3 ray,vec3 perpendicular,float start,float stop){
 if((exoAirDensity<=0.&&exoCloudParams.y<=exoCloudParams.x)||stop<=start)return vec4(0.);
 float trans=1.;vec3 sum=vec3(0.);
 float ds=(stop-start)/float(max(1,exoCloudSteps));
 for(int i=0;i<64;i++){
  if(i>=exoCloudSteps||trans<.008)break;
  vec3 p=world(perpendicular+ray*(start+(float(i)+.5)*ds))*exoBound;
  float altitude=length(p)-1.;if(altitude<0.)continue;
  float outer=max(.0001,exoBound-1.);
  float air=exoAirDensity*exp(-altitude/max(.0001,exoAirScale))*(1.-smoothstep(.48*outer,outer,altitude));
  float cloud=1200.*orbitalCloudDensity(p);
  float light=max(0.,dot(normalize(p),sun));
  float shadow=exoCloudSteps>=32&&cloud>.01?orbitalCloudSun(p):1.;
  vec3 airColor=exoAirTint*(.002+.35*sqrt(light));
  vec3 cloudColor=vec3(.055,.075,.12)+light*vec3(.16,.18,.21)*(1.-shadow)+vec3(.98,.94,.88)*light*shadow*cloudPhase(dot(world(ray),sun));
  float density=air+cloud,alpha=1.-exp(-density*ds*exoBound);
  vec3 col=(airColor*air+cloudColor*cloud)/max(.00001,density);
  sum+=trans*alpha*col;trans*=1.-alpha;
 }
 return vec4(sum,1.-trans);
}
void main(){
 vec3 ray=normalize(vec3((gl_FragCoord.xy-.5*viewport)*1.1547005/viewport.y,1.));
 float b=dot(ray,center);vec3 perpendicular=ray*b-center;
 float h=1.-dot(perpendicular,perpendicular);if(h<0.)discard;
 float a=max(0.,b-sqrt(h)),e=b+sqrt(h);if(e<=a)discard;
 if(shape<3){
  // Intersect a conservative bounding ellipsoid in body coordinates.
  vec3 d=local(ray),p=local(perpendicular);
  float aa=dot(d,d),bb=dot(p,d),outer=(1.+irregular)*(form==1?1.12:1.);
  float hh=bb*bb-aa*(dot(p,p)-outer*outer);
  if(hh<0.){
   if(blocked(ray,a))discard;
   vec4 env=exoEnvelope(ray,perpendicular,a-b,e-b);
   if(env.a<.0005)discard;
   // Tone-map the integrated radiance before converting to straight alpha.
   vec3 glow=display(flux*primaryVisibility*env.rgb);
   float opacity=clamp(max(env.a*.35,max(glow.r,max(glow.g,glow.b))),.0005,1.);
   finalColor=vec4(clamp(glow/opacity,0.,1.),opacity);return;
  }
  float lo=(-bb-sqrt(hh))/aa,hi=(-bb+sqrt(hh))/aa;
  lo=max(lo,-b);if(hi<=lo)discard;
  float t=lo;bool found=false;
  if(observedOn==0&&irregular==0.&&form==0){found=true;}
  else{
   float prev=lo;
   if(field(p+d*lo)<=0.)found=true;
   int steps=observedOn==1?96:48;
   for(int i=1;i<=96;i++){
    if(found||i>steps)break;
    float next=mix(lo,hi,float(i)/float(steps));
    if(field(p+d*next)<=0.){
     float left=prev,right=next;
     for(int k=0;k<8;k++){float mid=(left+right)*.5;if(field(p+d*mid)>0.)left=mid;else right=mid;}
     t=(left+right)*.5;found=true;
    }
    prev=next;
   }
  }
  if(!found||b+t<=0.)discard;
  float hit=b+t;
  if(blocked(ray,hit))discard;
  vec3 point=p+d*t,dir=normalize(point);
  float eps=.002;vec3 normal=dir;
  if(observedOn==1||irregular>0.||form!=0)normal=normalize(vec3(field(point+vec3(eps,0,0))-field(point-vec3(eps,0,0)),field(point+vec3(0,eps,0))-field(point-vec3(0,eps,0)),field(point+vec3(0,0,eps))-field(point-vec3(0,0,eps))));
  vec3 n=normalize(rotateTilt(rotateBody(normal/axes,-spin),axialTilt));
  vec3 q=dir*(5.+6.*structureAxes.y)+noiseOffset;
  float rock=uaFbm(q),fine=uaNoise(q*5.);
  vec3 albedo=tint*(.48+.65*rock+.15*fine);
  if(shape==1&&mapOn==0){
   float ice=smoothstep(.43,.69,uaFbm(dir*3.+noiseOffset.zxy)+.16*abs(dir.y));
   albedo=mix(albedo,vec3(.76,.81,.87),ice*.70);
  }
  if(form>=3&&mapOn==0)albedo*=1.-.63*smoothstep(.002,.047,excavation(dir));
  if(mapOn==1){
   vec2 uv=minorUV(dir);
   vec3 tex=texture(surfaceMap,uv).rgb;
   float resolution=1./max(1e-8,max(length(dFdx(dir)),length(dFdy(dir))));
   if(orbitalOn!=0)tex=virtualSample(dir,vec4(tex,1.),resolution,false).rgb;
   vec3 lin=mix(tex/12.92,pow((tex+.055)/1.055,vec3(2.4)),step(vec3(.04045),tex));
   if(max(tex.r,max(tex.g,tex.b))>.015)albedo=mapRelative==1?tint*(.35+1.5*tex):lin*.65;
  }
  float rough=.55;
  if(orbitalOn!=0){
   float resolution=1./max(1e-8,max(length(dFdx(dir)),length(dFdy(dir))));
   vec4 response=virtualSample(dir,vec4(.5,.5,.5,.8),resolution,true);rough=response.a;
   vec3 gradient=rotateTilt(rotateBody(response.rgb*2.-1.,-spin),axialTilt);
   n=normalize(n-(gradient-n*dot(gradient,n)));
  }
  float nl=max(0.,dot(n,sun));vec3 v=world(-ray),halfDir=normalize(v+sun+vec3(1e-8));
  float mu=max(0.,dot(n,v));
  float diffuse=mix(nl,2.*nl/max(.025,nl+mu),.55);
  float spec=.008*pow(max(0.,dot(n,halfDir)),mix(110.,5.,rough))*nl;
  if(exoCloudSteps>=16&&nl>0.&&exoCloudParams.y>exoCloudParams.x){float shadow=mix(.12,1.,orbitalCloudSun(rotateTilt(rotateBody(dir,-spin),axialTilt)));diffuse*=shadow;spec*=shadow;}
  vec4 env=exoEnvelope(ray,perpendicular,a-b,t);
  vec3 c=flux*primaryVisibility*((albedo*diffuse+vec3(spec))*(1.-env.a)+env.rgb)+secondaryFlux*albedo*max(0.,dot(n,secondaryDirection))*(1.-env.a);
  finalColor=vec4(display(c),1.);return;
 }
 vec3 radiance=vec3(0.);float trans=1.,ds=(e-a)/32.;
 for(int i=0;i<32;i++){
  // Center-relative sampling avoids cancellation at large observer distances.
  vec3 p=world(perpendicular+ray*(a-b+(float(i)+.5)*ds));
  float r=length(p),edge=1.-smoothstep(.72,1.,r);
  float f=uaFbm(p*5.+noiseOffset),density=0.;vec3 color=tint;
  if(shape==4){density=1.8*pow(1.+r*r*22./(structureAxes.x*structureAxes.x),-2.4)*edge;color=mix(vec3(1.,.61,.29),vec3(.76,.84,1.),f);}
  else if(shape==7||shape==10){
   if(shape==10){
    // IAU north Galactic pole in the atlas equatorial coordinate frame.
    vec3 north=normalize(vec3(-.867666,.455984,.198076));
    vec3 a=normalize(cross(north,vec3(0.,1.,0.))),b=cross(a,north);
    p=vec3(dot(p,a),dot(p,north),dot(p,b));
   }
   float rr=length(p.xz),angle=atan(p.z,p.x);
   float arms=.5+.5*cos(spiral.x*(angle-spiral.y*rr*(1.+(structureAxes.z-.815)*2.8*(1.-rr)))+spiral.z);
   float disk=exp(-rr*3.5/structureAxes.x-p.y*p.y*95./(structureAxes.y*structureAxes.y))*(.22+1.4*pow(arms,3.));
   float bulge=1.5*exp(-r*r*120.);
   density=(disk+bulge)*edge*(.55+.8*f);
   color=mix(vec3(.42,.58,1.),vec3(1.,.78,.43),exp(-rr*5.));
  }
  else if(shape==8){density=2.2*exp(-4.8*length(p*vec3(1.,1.6,1.)/structureAxes))*edge*(.8+.4*f);color=vec3(1.,.78,.51);}
  else if(shape==9){density=2.5*pow(smoothstep(.42,.92,uaNoise(p*16.+noiseOffset)),3.)*edge; color=vec3(1.,.78,.52);}
  else if(shape==5){float ring=length(p.xz);density=3.*exp(-pow((ring-.58)*6.,2.)-p.y*p.y*9.)*edge*(.5+f);color=mix(vec3(.15,.83,.62),vec3(1.,.22,.10),smoothstep(.42,.85,ring));}
  else if(shape==6){density=3.*exp(-pow((r-.62)*5.,2.))*edge*smoothstep(.35,.8,f);color=mix(vec3(.28,.57,1.),vec3(1.,.21,.12),f);}
  else{density=2.2*edge*smoothstep(.28,.76,f)*(1.-smoothstep(.48,1.12,length(p/structureAxes)));color=mix(vec3(.25,.48,1.),tint,smoothstep(.25,.78,f));}
  float sigma=density*(shape==4?.12:.8),absorb=exp(-sigma*ds);
  radiance+=trans*color*density*(sigma>1e-5?(1.-absorb)/sigma:ds);trans*=absorb;if(trans<.005)break;
 }
 // Approximate emission/absorption composited onto the existing star field.
 float alpha=max(1.-trans,1.-exp(-length(radiance)*.45));
 if(alpha<.001)discard;
 finalColor=vec4(clamp(display(radiance)/alpha,0.,1.),alpha);
}
)GLSL";
void v(Shader s,const char* n,Vec p){float a[]={float(p.x),float(p.y),float(p.z)};SetShaderValue(s,GetShaderLocation(s,n),a,SHADER_UNIFORM_VEC3);}
void scalar(Shader s,const char* n,double x){float a=float(x);SetShaderValue(s,GetShaderLocation(s,n),&a,SHADER_UNIFORM_FLOAT);}
}
AdditionalGpu::~AdditionalGpu(){if(ringShader_.id)UnloadShader(ringShader_);for(auto& [id,tex]:exoMaps_)if(tex.id)UnloadTexture(tex);for(auto& [key,texture]:maps_)if(texture.id)UnloadTexture(texture);for(auto& [key,entry]:shapes_)if(entry.texture.id)UnloadTexture(entry.texture);if(shader_.id)UnloadShader(shader_);}
bool AdditionalGpu::draw(const Object& o,const Camera& cam,int w,int h,double ev,bool adaptive,std::span<const OpaqueSphere> blockers,double jd,Vec lamp,bool atmosphere,bool clouds,int cloudQuality,double primaryVisibility,Vec secondaryDirection,double secondaryFlux){
 if(failed_)return false;bool minor=isMinor(o.kind),planet=o.kind==Kind::exoplanet,solid=minor||planet;
 const auto exo=planet?std::optional<ExoSurface>(exoplanetSurface(o)):std::nullopt;
 double radius=exo?exo->radiusM/metresPerPc:solid?o.radiusKm/(auKm*pcAu):illustrationRadiusPc(o);
 if(radius<=0)return false;
 Vec f=cam.forward(),r=cam.right(),u=cam.up(),d=o.position-cam.position,c{d.dot(r),d.dot(u),d.dot(f)};
 if(solid&&d.length()<=radius)return false;
 if(c.z>0&&radius*h/(2*std::tan(pi/6)*c.z)<3.)return false;
 auto profile=minor?minorVisual(o):MinorVisual{};if(!minor)profile.irregular=0.;
 const auto air=exo?atmospherePreset(exo->atmosphereProfile()):Atmosphere{};
 const auto weather=exo&&clouds?exo->weather():ExoWeather{};
 const auto climate=exo?exoClimate(*exo,jd):ClimateFrame{};
 const bool envelope=exo&&exo->hasAtmosphere()&&atmosphere&&(air.rayleigh.length()>0||air.mie>0);
 double bound=minor?minorBound(profile):envelope?1.+std::max(air.height,weather.top):1.;
 Texture2D observed{};
 if(minor){unsigned number=minorDesignation(o);if(number&&hasObservedShape(number)){
  auto [it,inserted]=shapes_.try_emplace(number);auto& entry=it->second;
  if(inserted){auto root=std::filesystem::path(GetApplicationDirectory())/"data"/"minor-shapes";auto stem=std::to_string(number);std::ifstream header(root/(stem+".txt"));std::string magic;double scale=0.;int width=0,height=0;
   if(header>>magic>>scale>>width>>height&&magic=="UA-RADIAL-1"&&std::isfinite(scale)&&scale>=1.&&scale<=5.&&width==512&&height==256){
    entry.texture=LoadTexture((root/(stem+".png")).string().c_str());
    if(entry.texture.id&&(entry.texture.width!=width||entry.texture.height!=height)){UnloadTexture(entry.texture);entry.texture={};}
    if(entry.texture.id){entry.bound=scale;SetTextureFilter(entry.texture,TEXTURE_FILTER_BILINEAR);SetTextureWrap(entry.texture,TEXTURE_WRAP_REPEAT);rlTextureParameters(entry.texture.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);TraceLog(LOG_INFO,"Observed minor-body radial shape: %u",number);}
   }
  }
  if(entry.texture.id){observed=entry.texture;bound=entry.bound;profile.axes={1.,1.,1.};profile.irregular=0.;profile.form=0;}
 }}
 if(minor&&d.length()<=radius*bound)return false;
 auto bounds=bodyBounds(c,radius*bound,w,h);if(!bounds)return false;
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};failed_=true;TraceLog(LOG_WARNING,"Additional body shader unavailable; markers retained");return false;}TraceLog(LOG_INFO,"Additional object volume/surface shader ready");}
 int shape=planet?0:o.kind==Kind::asteroid?0:o.kind==Kind::dwarf?1:o.kind==Kind::comet?2:o.kind==Kind::cluster?4:o.kind==Kind::galaxy?(o.id=="Milky Way"?10:o.morphology<0?8:7):o.kind==Kind::galaxyCluster?9:o.id=="M57"?5:o.id=="M1"?6:3;
 Vec tint=planet?Vec{.35,.52,.72}:minor?profile.tint:Vec{1.,.22,.48};
 float packed[15*4]{};int count=0;
 if(solid)for(const auto& body:blockers){
  if(count==15)break;Vec p=(body.center-cam.position)/radius;
  packed[count*4]=float(p.dot(r)/bound);packed[count*4+1]=float(p.dot(u)/bound);packed[count*4+2]=float(p.dot(f)/bound);packed[count*4+3]=float(body.radius/(radius*bound));++count;
 }
 SetShaderValue(shader_,GetShaderLocation(shader_,"blockerCount"),&count,SHADER_UNIFORM_INT);
 if(count)SetShaderValueV(shader_,GetShaderLocation(shader_,"opaqueBodies[0]"),packed,SHADER_UNIFORM_VEC4,count);
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 SetShaderValue(shader_,GetShaderLocation(shader_,"shape"),&shape,SHADER_UNIFORM_INT);
 v(shader_,"center",c/(radius*bound));v(shader_,"axisRight",r);v(shader_,"axisUp",u);v(shader_,"axisForward",f);v(shader_,"sun",(lamp-o.position).unit());v(shader_,"tint",tint);
 double flux=minor?1./std::max(1e-12,std::pow(o.position.length()*pcAu,2)):exo?exo->irradiance:1.;
 double peak=std::max({air.rayleigh.x,air.rayleigh.y,air.rayleigh.z,1.});
 v(shader_,"exoAirTint",air.rayleigh/peak);v(shader_,"exoCloudParams",{weather.base,weather.top,weather.coverage});
 scalar(shader_,"exoBound",bound);scalar(shader_,"exoAirScale",air.scaleR);scalar(shader_,"exoAirDensity",envelope?(peak+air.mie)*.65:0.);
 auto climate4=[&](const char* name,Vec xyz,double w){float f[]={float(xyz.x),float(xyz.y),float(xyz.z),float(w)};int loc=GetShaderLocation(shader_,name);if(loc>=0)SetShaderValue(shader_,loc,f,SHADER_UNIFORM_VEC4);};
 climate4("climateParams",{climate.enabled?(climate.liquid?2.:1.):0.,climate.meanK,climate.declination},climate.humidity);
 for(int i=0;i<3;++i)climate4(TextFormat("climateStorm%d",i),climate.storms[i].center,climate.storms[i].strength);
 v(shader_,"climateFront",climate.front);
 scalar(shader_,"exoCloudSeed",weather.seed);scalar(shader_,"exoClock",exoWeatherClock(jd));int cloudSteps=cloudQuality<=0?12:cloudQuality==1?24:56;
 SetShaderValue(shader_,GetShaderLocation(shader_,"exoCloudSteps"),&cloudSteps,SHADER_UNIFORM_INT);
 scalar(shader_,"primaryVisibility",primaryVisibility);scalar(shader_,"secondaryFlux",secondaryFlux);v(shader_,"secondaryDirection",secondaryDirection);
 scalar(shader_,"flux",flux);scalar(shader_,"gain",std::exp2(ev)*(solid&&adaptive?1./flux:1.));
 const auto model=deepStructure(deepSeed(o.id));
 v(shader_,"noiseOffset",model.offset);v(shader_,"structureAxes",model.axes);
 v(shader_,"spiral",{double(model.arms),model.winding,model.phase});
 v(shader_,"axes",observed.id?Vec{1.,1.,1.}:profile.axes/bound);scalar(shader_,"irregular",profile.irregular);
 scalar(shader_,"spin",planet?exoSpin(o,jd):profile.periodHours>0.?std::remainder((jd-2451545.)*24./profile.periodHours,1.)*2*pi:0.);
 scalar(shader_,"axialTilt",planet?o.axialTiltDeg*pi/180.:0.);
 SetShaderValue(shader_,GetShaderLocation(shader_,"form"),&profile.form,SHADER_UNIFORM_INT);
 Texture2D map{};
 if(minor&&profile.map){auto [it,inserted]=maps_.try_emplace(profile.map);if(inserted){auto path=std::filesystem::path(GetApplicationDirectory())/"data"/"minor-textures"/(std::string(profile.map)+".jpg");if(std::filesystem::is_regular_file(path)){it->second=LoadTexture(path.string().c_str());if(it->second.id){GenTextureMipmaps(&it->second);SetTextureFilter(it->second,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(it->second,TEXTURE_WRAP_REPEAT);rlTextureParameters(it->second.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);}}}map=it->second;}
 if(planet){
  auto it=exoMaps_.find(o.id);
  if(it==exoMaps_.end()){
   if(exoMaps_.size()>=8){auto old=exoMaps_.begin();if(old->second.id)UnloadTexture(old->second);exoMaps_.erase(old);}
   auto pixels=exoColorMap(*exo,256,128);Image im{pixels.data(),256,128,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
   Texture2D texture=LoadTextureFromImage(im);if(texture.id){GenTextureMipmaps(&texture);SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);rlTextureParameters(texture.id,RL_TEXTURE_WRAP_T,RL_TEXTURE_WRAP_CLAMP);}
   it=exoMaps_.emplace(o.id,texture).first;
  }
  map=it->second;
 }
 Texture2D table{},atlas{};
 if(planet&&virtualColor_&&virtualFocus_==o.id){
  Vec observer=exoBodyVector(o,jd,(cam.position-o.position)/radius);
  double focal=h/(2*std::tan(pi/6));
  auto wanted=orbitalColorTiles(observer,focal,cloudQuality==2?96:42,exoColorDepth(cloudQuality));
  orbitalColor_.prepareModel(*exo,cloudQuality,colorBudget_,observer,wanted);
  if(orbitalColor_.cached()){table=orbitalColor_.pageTable();atlas=orbitalColor_.texture();}
 }
 int orbitalOn=table.id&&atlas.id?1:0;
 int depth=orbitalColor_.depth(),columns=orbitalColor_.columns();
 SetShaderValue(shader_,GetShaderLocation(shader_,"orbitalOn"),&orbitalOn,SHADER_UNIFORM_INT);
 SetShaderValue(shader_,GetShaderLocation(shader_,"orbitalDepth"),&depth,SHADER_UNIFORM_INT);
 SetShaderValue(shader_,GetShaderLocation(shader_,"orbitalColumns"),&columns,SHADER_UNIFORM_INT);
 int mapOn=map.id?1:0,observedOn=observed.id?1:0;SetShaderValue(shader_,GetShaderLocation(shader_,"mapOn"),&mapOn,SHADER_UNIFORM_INT);
 int mapRelative=minor&&(minorDesignation(o)==1||minorDesignation(o)==4||minorDesignation(o)==101955)?1:0;
 SetShaderValue(shader_,GetShaderLocation(shader_,"mapRelative"),&mapRelative,SHADER_UNIFORM_INT);
 SetShaderValue(shader_,GetShaderLocation(shader_,"observedOn"),&observedOn,SHADER_UNIFORM_INT);
 BeginShaderMode(shader_);if(orbitalOn){SetShaderValueTexture(shader_,GetShaderLocation(shader_,"orbitalAtlas"),atlas);SetShaderValueTexture(shader_,GetShaderLocation(shader_,"orbitalTable"),table);}if(map.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"surfaceMap"),map);if(observed.id)SetShaderValueTexture(shader_,GetShaderLocation(shader_,"observedMap"),observed);DrawRectangleRec({float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},WHITE);EndShaderMode();return true;
}

// Optical-depth slab at the planet's equator; all lengths normalized by
// planetary radius, so the same shader works in a distant local host frame.
static constexpr const char* ringFs=R"GLSL(#version 330 core
uniform vec2 viewport;
uniform vec3 center,normal,sun;
uniform float innerRadius,outerRadius,gain,visibility;
out vec4 finalColor;
void main(){
 vec3 ray=normalize(vec3((gl_FragCoord.xy-.5*viewport)*1.1547005/viewport.y,1.));
 float mu=dot(ray,normal);
 if(abs(mu)<.00001)discard;
 float t=dot(center,normal)/mu;
 if(t<=0.)discard;
 vec3 q=ray*t-center;float rr=length(q);
 if(rr<innerRadius||rr>outerRadius)discard;
 float b=dot(center,ray),impact2=dot(cross(center,ray),cross(center,ray));
 if(impact2<1.&&b-sqrt(max(0.,1.-impact2))>0.&&b-sqrt(max(0.,1.-impact2))<t)discard;
 float f=(rr-innerRadius)/(outerRadius-innerRadius);
 float bands=.50+.24*sin(f*110.)+.13*sin(f*290.)+.09*sin(f*510.);
 float gaps=1.-.91*exp(-pow((f-.62)/.025,2.));
 float edge=smoothstep(0.,.025,f)*(1.-smoothstep(.97,1.,f));
 float tau=max(0.,bands*gaps*edge)*.45;
 float alpha=1.-exp(-tau/max(.055,abs(mu)));
 float shadow=1.;
 float along=dot(-q,sun);
 if(along>0.&&length(q+sun*along)<1.)shadow=.045;
 vec3 col=mix(vec3(.48,.37,.25),vec3(.88,.81,.65),bands);
 col*=gain*(.055+.945*abs(dot(normal,sun))*shadow*visibility);
 finalColor=vec4(clamp(pow(max(col,vec3(0.)),vec3(1./2.2)),0.,1.),alpha);
}
)GLSL";
bool AdditionalGpu::drawRing(Vec position,double planetRadius,double inner,double outer,Vec normal,Vec sun,const Camera& cam,int w,int h,double exposure,double visibility){
 if(!(planetRadius>0&&inner>planetRadius&&outer>inner))return false;
 Vec f=cam.forward(),r=cam.right(),u=cam.up(),d=position-cam.position;
 Vec center{d.dot(r),d.dot(u),d.dot(f)};auto bounds=bodyBounds(center,outer,w,h);
 if(!bounds||outer*h/(2*std::tan(pi/6)*std::max(outer,d.length()))<2.)return false;
 if(!ringShader_.id){ringShader_=LoadShaderFromMemory(nullptr,ringFs);if(!ringShader_.id||ringShader_.id==rlGetShaderIdDefault()){ringShader_={};return false;}}
 auto view=[&](Vec p){return Vec{p.dot(r),p.dot(u),p.dot(f)};};
 v(ringShader_,"center",center/planetRadius);v(ringShader_,"normal",view(normal.unit()));v(ringShader_,"sun",view(sun.unit()));
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};SetShaderValue(ringShader_,GetShaderLocation(ringShader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 scalar(ringShader_,"innerRadius",inner/planetRadius);scalar(ringShader_,"outerRadius",outer/planetRadius);scalar(ringShader_,"gain",std::exp2(exposure));scalar(ringShader_,"visibility",visibility);
 BeginShaderMode(ringShader_);DrawRectangleRec({float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},WHITE);EndShaderMode();return true;
}
}
