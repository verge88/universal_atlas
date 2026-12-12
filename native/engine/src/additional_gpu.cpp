#include "atlas/additional_gpu.hpp"
#include "atlas/additional_visual.hpp"
#include "atlas/body_visual.hpp"
#include "atlas/deep_space.hpp"
#include "atlas/minor.hpp"
#include "rlgl.h"
#include <algorithm>
namespace ua {
namespace {
constexpr const char* fs=R"GLSL(#version 330 core
uniform vec3 center,axisRight,axisUp,axisForward,sun,tint;
uniform vec2 viewport;
uniform float seed,flux,gain;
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
vec3 display(vec3 c){c=max(c*gain,vec3(0));c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.,1.);return mix(12.92*c,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));}
void main(){
 vec3 ray=normalize(vec3((gl_FragCoord.xy-.5*viewport)*1.1547005/viewport.y,1.));
 float b=dot(ray,center);vec3 perpendicular=ray*b-center;
 float h=1.-dot(perpendicular,perpendicular);if(h<0.)discard;
 float a=max(0.,b-sqrt(h)),e=b+sqrt(h);if(e<=a)discard;
 if(shape<3){
  if(b-sqrt(h)<=0.)discard;
  // Camera-relative sphere intersections, in units of this small body's radius.
  // Especially important with a path-traced orbital image already composited.
  float hit=b-sqrt(h);
  for(int j=0;j<15;j++){
   if(j>=blockerCount)break;
   vec4 body=opaqueBodies[j];if(body.w<=0.)continue;
   vec3 q=body.xyz/body.w;float k=dot(q,ray);
   if(k<=0.)continue;
   vec3 p=q-k*ray;float h2=1.-dot(p,p);if(h2<0.)continue;
   float t=(k-sqrt(h2))*body.w;if(t<=0.)t=(k+sqrt(h2))*body.w;
   if(t>0.&&t<hit)discard;
  }
  vec3 n=world(normalize(perpendicular-ray*sqrt(h)));
  vec3 q=n*8.+vec3(seed);
  float rock=uaFbm(q),fine=uaNoise(q*5.);
  // Synthetic albedo and microstructure; no fabricated measured shape or map.
  vec3 albedo=tint*(.48+.65*rock+.15*fine);
  float nl=max(0.,dot(n,sun));vec3 v=world(-ray),halfDir=normalize(v+sun+vec3(1e-8));
  float spec=.025*pow(max(0.,dot(n,halfDir)),22.)*nl;
  vec3 c=flux*(albedo*nl+vec3(spec));
  finalColor=vec4(display(c),1.);return;
 }
 vec3 radiance=vec3(0.);float trans=1.,ds=(e-a)/32.;
 for(int i=0;i<32;i++){
  // Center-relative sampling avoids cancellation at large observer distances.
  vec3 p=world(perpendicular+ray*(a-b+(float(i)+.5)*ds));
  float r=length(p),edge=1.-smoothstep(.72,1.,r);
  float f=uaFbm(p*5.+vec3(seed)),density=0.;vec3 color=tint;
  if(shape==4){density=1.8*pow(1.+r*r*22.,-2.4)*edge;color=mix(vec3(1.,.61,.29),vec3(.76,.84,1.),f);}
  else if(shape==7||shape==10){
   if(shape==10){
    // IAU north Galactic pole in the atlas equatorial coordinate frame.
    vec3 north=normalize(vec3(-.867666,.455984,.198076));
    vec3 a=normalize(cross(north,vec3(0.,1.,0.))),b=cross(a,north);
    p=vec3(dot(p,a),dot(p,north),dot(p,b));
   }
   float rr=length(p.xz),angle=atan(p.z,p.x)+seed;
   float arms=.5+.5*cos(2.*angle-5.*log(max(.08,rr)));
   float disk=exp(-rr*3.5-p.y*p.y*95.)*(.22+1.4*pow(arms,3.));
   float bulge=1.5*exp(-r*r*120.);
   density=(disk+bulge)*edge*(.55+.8*f);
   color=mix(vec3(.42,.58,1.),vec3(1.,.78,.43),exp(-rr*5.));
  }
  else if(shape==8){density=2.2*exp(-4.8*length(p*vec3(1.,1.6,1.)))*edge*(.8+.4*f);color=vec3(1.,.78,.51);}
  else if(shape==9){density=2.5*pow(smoothstep(.42,.92,uaNoise(p*16.+vec3(seed))),3.)*edge; color=vec3(1.,.78,.52);}
  else if(shape==5){float ring=length(p.xz);density=3.*exp(-pow((ring-.58)*6.,2.)-p.y*p.y*9.)*edge*(.5+f);color=mix(vec3(.15,.83,.62),vec3(1.,.22,.10),smoothstep(.42,.85,ring));}
  else if(shape==6){density=3.*exp(-pow((r-.62)*5.,2.))*edge*smoothstep(.35,.8,f);color=mix(vec3(.28,.57,1.),vec3(1.,.21,.12),f);}
  else{density=2.2*edge*smoothstep(.28,.76,f);color=mix(vec3(.25,.48,1.),tint,smoothstep(.25,.78,f));}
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
AdditionalGpu::~AdditionalGpu(){if(shader_.id)UnloadShader(shader_);}
bool AdditionalGpu::draw(const Object& o,const Camera& cam,int w,int h,double ev,bool adaptive,std::span<const OpaqueSphere> blockers,Vec lamp){
 if(failed_)return false;bool planet=o.kind==Kind::exoplanet;bool solid=isMinor(o.kind)||planet;
 double radius=solid?o.radiusKm/(auKm*pcAu):illustrationRadiusPc(o);
 if(radius<=0)return false;
 Vec f=cam.forward(),r=cam.right(),u=cam.up(),d=o.position-cam.position,c{d.dot(r),d.dot(u),d.dot(f)};
 if(solid&&d.length()<=radius)return false;
 if(c.z>0&&radius*h/(2*std::tan(pi/6)*c.z)<3.)return false;
 auto bounds=bodyBounds(c,radius,w,h);if(!bounds)return false;
 if(!shader_.id){shader_=LoadShaderFromMemory(nullptr,fs);if(!shader_.id||shader_.id==rlGetShaderIdDefault()){shader_={};failed_=true;TraceLog(LOG_WARNING,"Additional body shader unavailable; markers retained");return false;}TraceLog(LOG_INFO,"Additional object volume/surface shader ready");}
 int shape=planet?0:o.kind==Kind::asteroid?0:o.kind==Kind::dwarf?1:o.kind==Kind::comet?2:o.kind==Kind::cluster?4:o.kind==Kind::galaxy?(o.id=="Milky Way"?10:o.morphology<0?8:7):o.kind==Kind::galaxyCluster?9:o.id=="M57"?5:o.id=="M1"?6:3;
 Vec tint=planet?Vec{.35,.52,.72}:shape==1?Vec{.57,.47,.35}:shape==2?Vec{.21,.19,.17}:shape==0?Vec{.36,.32,.28}:Vec{1.,.22,.48};
 float packed[15*4]{};int count=0;
 if(solid)for(const auto& body:blockers){
  if(count==15)break;Vec p=(body.center-cam.position)/radius;
  packed[count*4]=float(p.dot(r));packed[count*4+1]=float(p.dot(u));packed[count*4+2]=float(p.dot(f));packed[count*4+3]=float(body.radius/radius);++count;
 }
 SetShaderValue(shader_,GetShaderLocation(shader_,"blockerCount"),&count,SHADER_UNIFORM_INT);
 if(count)SetShaderValueV(shader_,GetShaderLocation(shader_,"opaqueBodies[0]"),packed,SHADER_UNIFORM_VEC4,count);
 float viewport[]={float(GetRenderWidth()),float(GetRenderHeight())};
 SetShaderValue(shader_,GetShaderLocation(shader_,"viewport"),viewport,SHADER_UNIFORM_VEC2);
 SetShaderValue(shader_,GetShaderLocation(shader_,"shape"),&shape,SHADER_UNIFORM_INT);
 v(shader_,"center",c/radius);v(shader_,"axisRight",r);v(shader_,"axisUp",u);v(shader_,"axisForward",f);v(shader_,"sun",(lamp-o.position).unit());v(shader_,"tint",tint);
 double flux=solid&&!planet?1./std::max(1e-12,std::pow(o.position.length()*pcAu,2)):1.;
 scalar(shader_,"flux",flux);scalar(shader_,"gain",std::exp2(ev)*(solid&&adaptive?1./flux:1.));
 scalar(shader_,"seed",double(deepSeed(o.id)%8192u)*.031);
 BeginShaderMode(shader_);DrawRectangleRec({float(bounds->x0),float(bounds->y0),float(bounds->x1-bounds->x0),float(bounds->y1-bounds->y0)},WHITE);EndShaderMode();return true;
}
}
