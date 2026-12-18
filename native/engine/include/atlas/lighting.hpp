#pragma once
#include "atlas/solar.hpp"
#include "atlas/stellar.hpp"
#include "atlas/universe.hpp"
#include <algorithm>
#include <array>
namespace ua {
struct LightSample {Vec direction{};Vec rgb{};};
struct StellarEmitter {Vec positionAu;double luminosity;Vec tint;};
struct Lighting {double solar=1,visible=1,gain=1;std::array<LightSample,4> extra{};};
inline double stellarFlux(double luminosity,double distanceAu){return luminosity/std::max(1e-12,distanceAu*distanceAu);}
inline double lambertPhase(double cosine){
 double a=std::acos(std::clamp(cosine,-1.,1.));return std::max(0.,(std::sin(a)+(pi-a)*std::cos(a))/pi);
}
inline double visibleDisc(double source,double blocker,double separation){
 if(source<=0||blocker<=0||separation>=source+blocker)return 1.;
 if(separation<=std::abs(source-blocker))return blocker>=source?0.:1.-blocker*blocker/(source*source);
 double d=separation,a=source,b=blocker;
 double x=std::clamp((d*d+a*a-b*b)/(2*d*a),-1.,1.),y=std::clamp((d*d+b*b-a*a)/(2*d*b),-1.,1.);
 double overlap=a*a*std::acos(x)+b*b*std::acos(y)-.5*std::sqrt(std::max(0.,(-d+a+b)*(d+a-b)*(d-a+b)*(d+a+b)));
 return std::clamp(1.-overlap/(pi*a*a),0.,1.);
}
inline std::vector<StellarEmitter> brightestEmitters(const std::vector<Object>& objects,Vec observerPc={}){
 Vec observer=worldToEcliptic(observerPc);
 std::vector<StellarEmitter> result;
 for(const auto& o:objects)if(!isProcedural(o)&&o.kind==Kind::star&&o.distancePc>.01&&o.luminositySolar>0){
  auto p=worldToEcliptic(o.position);
  StellarEmitter e{p,o.luminositySolar,stellarEmissionTint(o)};
  if(result.size()<8||stellarFlux(e.luminosity,(e.positionAu-observer).length())>stellarFlux(result.back().luminosity,(result.back().positionAu-observer).length())){
   result.push_back(e);std::sort(result.begin(),result.end(),[&](auto a,auto b){return stellarFlux(a.luminosity,(a.positionAu-observer).length())>stellarFlux(b.luminosity,(b.positionAu-observer).length());});if(result.size()>8)result.pop_back();
  }
 }
 return result;
}
inline double geometricAlbedo(int id){
 constexpr double a[]={0,.142,.689,.434,.170,.538,.499,.488,.442,.12,.63,.67,.43,.22,1.0};
 return id>=0&&id<=lastSolarBody?a[id]:0.;
}
inline Vec reflectTint(int id){
 switch(id){case 2:return {1,.88,.62};case 3:return {.66,.83,1};case 4:return {1,.65,.42};case 5:return {1,.85,.67};case 6:return {1,.87,.61};case 7:case 8:return {.55,.83,1};case 10:return {1,.86,.54};default:return {1,1,1};}
}
inline Lighting solarLighting(int id,double jd,bool reflected,bool adapt,const std::vector<StellarEmitter>& stars={}){
 Lighting l;if(id<=0||id>lastSolarBody)return l;
 std::array<Vec,lastSolarBody+1> p{};for(int i=1;i<=lastSolarBody;++i)p[i]=solarBodyPosition(i,jd);
 auto visibility=[&](int from,int source){Vec ray=p[source]-p[from];double dist=ray.length();if(dist<=0)return 1.;Vec n=ray/dist;double sa=std::asin(std::min(1.,solarBodyRadius(source)/auKm/dist)),v=1.;
  for(int j=0;j<=lastSolarBody;++j)if(j!=from&&j!=source){Vec r=p[j]-p[from];double d=r.length();if(d<=0||d>=dist||r.dot(n)<=0)continue;double a=std::asin(std::min(1.,solarBodyRadius(j)/auKm/d));double sep=std::acos(std::clamp(n.dot(r/d),-1.,1.));v=std::min(v,visibleDisc(sa,a,sep));}return v;};
 l.solar=stellarFlux(1,p[id].length());l.visible=visibility(id,0);l.gain=adapt?1./std::max(l.solar,1e-10):1.;
 std::vector<LightSample> candidates;
 if(reflected)for(int j=1;j<=lastSolarBody;++j)if(j!=id){
  Vec delta=p[j]-p[id];double d=delta.length(),r=solarBodyRadius(j)/auKm;if(d<=r)continue;
  double phase=lambertPhase((p[j]*-1).unit().dot((p[id]-p[j]).unit()));
  double flux=stellarFlux(1,p[j].length())*geometricAlbedo(j)*phase*(r*r/(d*d))*visibility(j,0)*visibility(id,j);
  if(flux>0)candidates.push_back({delta/d,reflectTint(j)*flux});
 }
 for(const auto& star:stars){Vec delta=star.positionAu-p[id];double d=delta.length();if(d>0)candidates.push_back({delta/d,star.tint*stellarFlux(star.luminosity,d)});}
 std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.rgb.length()>b.rgb.length();});
 for(std::size_t k=0;k<l.extra.size()&&k<candidates.size();++k)l.extra[k]=candidates[k];
 return l;
}
}
