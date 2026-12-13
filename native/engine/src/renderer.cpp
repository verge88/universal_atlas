#include "atlas/ui_font.hpp"
#include "atlas/renderer.hpp"
#include "atlas/solar.hpp"
#include "atlas/stellar.hpp"
#include "atlas/stellar_surface.hpp"
#include "atlas/exoplanet.hpp"
#include "atlas/system_model.hpp"
#include "atlas/exo_surface.hpp"
#include "atlas/minor.hpp"
#include "atlas/additional_visual.hpp"
#include "atlas/universe.hpp"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <limits>
namespace ua {
static Color rgba(unsigned rgb){return {static_cast<unsigned char>(rgb>>16),static_cast<unsigned char>(rgb>>8),static_cast<unsigned char>(rgb),255};}
static bool onscreen(const ScreenPoint& p,int w,int h){return p.x>=0&&p.x<w&&p.y>=0&&p.y<h;}
static Vector2 point(ScreenPoint p){return {float(p.x),float(p.y)};}
Renderer::~Renderer()=default;
void Renderer::catalog(const std::vector<Object>& objects,const SpatialIndex& spatial,const Camera& cam,Mode mode,bool gaia,int filter,int selected,int w,int h,std::size_t budget,bool hideSun,const std::vector<Object>* archive,const std::vector<std::size_t>* archiveIds,int archivePage,const std::vector<std::size_t>* system,const SpatialIndex* generated,const SpatialIndex* streamed,const std::vector<Object>* aggregates,std::string_view omitGalaxy){
 hits_.clear();
 auto local=streamed?streamed->select(cam,mode,false,filter,w,h,budget/4):SpatialSelection{};
 std::vector<std::size_t> aggregateIds;
 if(aggregates&&(filter==0||filter==1)&&mode==Mode::universe){
  const auto cap=std::min(budget/8,aggregates->size());aggregateIds.reserve(cap);
  for(std::size_t i=0;i<aggregates->size()&&aggregateIds.size()<cap;++i){
   const auto& o=(*aggregates)[i];auto p=cam.project(o.position,w,h);
   if(p&&p->x>=-8&&p->x<=w+8&&p->y>=-8&&p->y<=h+8)aggregateIds.push_back(i);
  }
 }
 auto selection=selectCombined(spatial,generated,cam,mode,gaia,filter,w,h,budget-local.indices.size()-aggregateIds.size());
 selection.indices.insert(selection.indices.end(),local.indices.begin(),local.indices.end());
 selection.tiles+=local.tiles;selection.culled+=local.culled;tiles_=selection.tiles;
 auto allowed=[&](const Object& o){return (!isProcedural(o)||generated)&&inLayer(o,mode,gaia,filter);};
 if(selected>=0&&std::size_t(selected)<objects.size()&&!isMinor(objects[std::size_t(selected)].kind)&&allowed(objects[std::size_t(selected)])&&std::find(selection.indices.begin(),selection.indices.end(),std::size_t(selected))==selection.indices.end()&&budget){if(selection.indices.size()>=budget)selection.indices.pop_back();selection.indices.push_back(std::size_t(selected));}
 // The orbital pass owns the Sun, including its animated photographic mode.
 sunRendered_=false;
 if(hideSun){
  if(sunCatalog_!=&objects){sunCatalog_=&objects;sunIndex_.reset();auto it=std::find_if(objects.begin(),objects.end(),[](const auto& o){return o.id=="Sun";});if(it!=objects.end())sunIndex_=std::size_t(it-objects.begin());localSun_.invalidate();}
  std::erase_if(selection.indices,[&](auto id){return objects[id].id=="Sun";});
 }
 if(archive&&archiveIds&&!archiveIds->empty()&&archivePage>=0&&(filter==0||filter==1)){
  // Do not mix unmatched HYG or Gaia sample stars with the active archival page.
  std::erase_if(selection.indices,[&](auto id){return objects[id].kind==Kind::star&&objects[id].id!="Sun"&&!isProcedural(objects[id]);});
 }
 if(system&&!system->empty())std::erase_if(selection.indices,[&](auto id){return std::find(system->begin(),system->end(),id)!=system->end()||(objects[id].kind==Kind::star&&(objects[id].id==objects[system->front()].hostName||objects[id].name==objects[system->front()].hostName)&&(objects[id].position-objects[system->front()].position).length()<1e-4);});
 if(!omitGalaxy.empty())std::erase_if(selection.indices,[&](auto id){return objects[id].kind==Kind::galaxy&&objects[id].id==omitGalaxy;});
 candidates_=selection.indices.size()+aggregateIds.size();hits_.reserve(selection.indices.size());
 // The GPU receives stable high/low coordinates; only selected labels and click picking use CPU projection.
 // Adapt only for a resolved inspection target; ordinary catalog photometry remains unchanged.
 double targetExposure=0.;bool inspection=false;
 auto inspect=[&](const Object& o){
  if(o.kind!=Kind::star)return;
  double radius=estimatedRadiusPc(o);
  if(!resolvedStellarVisible(cam,o.position,radius,w,h))return;
  inspection=true;
  double z=(o.position-cam.position).dot(cam.forward());
  double px=radius*h/(2*std::tan(pi/6)*z);
  double brightness=std::clamp(std::pow(std::max(2500.,stellarTemperature(o))/solarTemperature,1.15),.55,2.4);
  targetExposure=std::min(targetExposure,stellarInspectionExposure(px,h,brightness));
 };
 if(selected>=0&&std::size_t(selected)<objects.size())inspect(objects[std::size_t(selected)]);
 if(hideSun&&sunIndex_)inspect(objects[*sunIndex_]);
 if(starAutoExposure_)starAdaptation_+=(targetExposure-starAdaptation_)*(1.-std::exp(-std::clamp(double(GetFrameTime()),0.,.1)*3.));
 else starAdaptation_=0.;
 const double catalogExposure=starExposure_+starBackgroundBias_+(hideSun?0.:starAdaptation_)-(system&&!system->empty()?4.:0.);
 const bool catalogHalos=starHalos_&&!solarContrastActive_&&(!system||system->empty());
 // Forced compatibility uses an RGBA8 cached photosphere, so avoid a second
 // tone map and loss of highlight range in that path.
 const bool hdr=starHdr_&&!stars_.usingFallback()&&stellarHdr_.begin(w,h);
 bool archiveGlare=false;
 if(archive&&archiveIds&&archivePage>=0&&(filter==0||filter==1)){
  if(archivePage_!=archivePage){archivePage_=archivePage;archiveStars_.invalidate();}
  // Bound GPU work by the chosen quality budget, while retaining the whole disk page.
  std::vector<std::size_t> drawIds(archiveIds->begin(),archiveIds->begin()+std::min(budget>selection.indices.size()+aggregateIds.size()?budget-selection.indices.size()-aggregateIds.size():std::size_t(0),archiveIds->size()));
  archiveStars_.draw(*archive,drawIds,cam,w,h,false,hdr,catalogHalos,catalogExposure);archiveGlare=archiveStars_.glareActive();candidates_+=drawIds.size();
 }
 // Use the same spatial budget for all observed objects. Only a few nearby
 // extended objects take the more expensive volumetric pass.
 std::vector<std::pair<double,std::size_t>> resolved;
 const Vec forward=cam.forward();
 const double focal=h/(2*std::tan(pi/6));
 auto extendedRadius=[&](const Object& o){return o.kind==Kind::galaxy&&!galaxyData_.empty()?galaxyProfile(o).radiusPc:illustrationRadiusPc(o);};
 for(auto id:selection.indices){
  const auto& o=objects[id];if(!extendedObject(o.kind))continue;
  const double radius=extendedRadius(o);
  const Vec d=o.position-cam.position;
  if(radius<=0||d.dot(forward)+radius<=0)continue;
  // The home galaxy encloses the Sun. Its external overview is illustrative;
  // avoid painting that large volume over the local observed star field.
  if(o.kind==Kind::galaxy&&(o.id=="Milky Way"||galaxyData_.empty())&&d.length()<radius*1.05)continue;
  const double angular=radius/std::max(radius*.01,d.length());
  if(angular*focal<12.)continue;
  if(o.extentPc<=0&&extragalactic(o.kind)&&angular<.09&&int(id)!=selected)continue;
  resolved.push_back({int(id)==selected?1e6:angular,id});
 }
 std::sort(resolved.begin(),resolved.end(),[](auto a,auto b){return a.first>b.first;});
 if(resolved.size()>8)resolved.resize(8);
 // At most one expensive detailed galaxy in the atlas. Prefer the selected
 // galaxy, otherwise the largest apparent galaxy. The explorer uses the
 // identical profile, camera transform, texture, volume and point samples.
 std::optional<std::size_t> detailedGalaxy;
 if(!galaxyData_.empty()&&omitGalaxy.empty())for(auto entry:resolved){if(objects[entry.second].kind==Kind::galaxy){detailedGalaxy=entry.second;break;}}
 std::vector<std::size_t> points;points.reserve(selection.indices.size());
 for(auto id:selection.indices){
  const auto& o=objects[id];
  if(o.kind==Kind::galaxy&&(o.id=="Milky Way"||galaxyData_.empty())&&(o.position-cam.position).length()<extendedRadius(o)*1.05)continue;
  if(o.kind!=Kind::exoplanet&&std::none_of(resolved.begin(),resolved.end(),[&](auto p){return p.second==id;}))points.push_back(id);
 }
 if(aggregates&&!aggregateIds.empty())galaxyStars_.draw(*aggregates,aggregateIds,cam,w,h,false,hdr,false,catalogExposure);
 stars_.draw(objects,points,cam,w,h,false,hdr,catalogHalos,catalogExposure);
 const bool hasHosts=std::any_of(selection.indices.begin(),selection.indices.end(),[&](auto id){return objects[id].kind==Kind::exoplanet;});
 if(hdr)stellarHdr_.end(catalogExposure,catalogHalos&&((inspection&&!hideSun)||stars_.glareActive()||archiveGlare),.65);
 // The explicit host layer uses neutral hollow symbols after tone mapping.
 // No emission, bloom or additive overlap for multi-planet systems.
 if(hasHosts)for(auto id:selection.indices){
  const auto& o=objects[id];if(o.kind!=Kind::exoplanet||int(id)==selected)continue;
  if(auto p=cam.project(o.position,w,h);p&&onscreen(*p,w,h))DrawCircleLines(int(p->x),int(p->y),float(std::clamp(h/480.,1.5,3.)),Color{139,155,172,140});
 }
 std::sort(resolved.begin(),resolved.end(),[&](auto a,auto b){return (objects[a.second].position-cam.position).dot(forward)>(objects[b.second].position-cam.position).dot(forward);});
 for(auto entry:resolved){
  const auto& o=objects[entry.second];
  if(detailedGalaxy&&entry.second==*detailedGalaxy){
   if(previewGalaxyId_!=o.id){galaxyPreview_.configure(o.id,galaxyData_,&o);previewGalaxyId_=o.id;}
   auto frame=galaxyFrame(o,galaxyPreview_.radiusPc());
   galaxyPreview_.draw(frame.enter(cam),galaxyPreview_.morphology(),deepSeed(o.id),previewCount_,previewSteps_,previewDust_,previewStars_,{},true);
   if(auto p=cam.project(o.position,w,h);p&&onscreen(*p,w,h)){
    double rad=std::clamp(galaxyPreview_.radiusPc()*focal/p->depth,9.,1200.);
    hits_.push_back({entry.second,p->x,p->y,rad});
   }
  }else additionalBody(o,entry.second,cam,selected,w,h);
 }
 pickObjects_=&objects;pickIds_=std::move(selection.indices);pickCamera_=cam;pickWidth_=w;pickHeight_=h;
 if(!system&&selected>=0&&std::size_t(selected)<objects.size()&&allowed(objects[std::size_t(selected)])){
  const auto& o=objects[std::size_t(selected)];auto p=cam.project(o.position,w,h);
  if(p&&onscreen(*p,w,h)){DrawCircleLines(int(p->x),int(p->y),12,SKYBLUE);ua::drawUiText(o.name.c_str(),int(p->x+14*labelScale_),int(p->y-7*labelScale_),int(14*labelScale_),RAYWHITE);}
 }

}
void Renderer::exoplanetSystem(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& atlasCam,double jd,int selected,int w,int h,bool atmosphere,bool clouds,int quality,const Camera* hostCamera,int resolvedBody){
 if(ids.empty())return;
 const Object& first=objects[ids.front()];
 if(exoplanetHost_.empty()||exoplanetHost_.front().id!=first.hostName){
  Object host;host.id=first.hostName;host.name=first.hostName;host.kind=Kind::star;
  host.position={};host.distancePc=first.distancePc;host.source=isProcedural(first)?first.source:"NASA Exoplanet Archive";
  for(auto id:ids){const auto& o=objects[id];if(host.radiusKm<=0)host.radiusKm=o.hostRadiusKm;if(host.temperatureK<=0)host.temperatureK=o.temperatureK;}
  if(host.radiusKm>0&&host.temperatureK>0)host.luminositySolar=std::pow(host.radiusKm/solarRadiusKm,2)*std::pow(host.temperatureK/solarTemperature,4);
  localSystemModel_={};if(isProcedural(first)){std::vector<Object> planets;for(auto id:ids)if(!objects[id].localBody)planets.push_back(objects[id]);localSystemModel_=modelSystem(host,planets);}
  primaryCatalogId_.reset();auto primary=std::find_if(objects.begin(),objects.end(),[&](const Object& o){return !o.localBody&&o.kind==Kind::star&&(o.id==first.hostName||o.name==first.hostName)&&(o.position-first.position).length()<1e-4;});if(primary!=objects.end())primaryCatalogId_=std::size_t(primary-objects.begin());
  exoplanetHost_={std::move(host)};exoplanetSun_.invalidate();
 }
 const auto& host=exoplanetHost_.front();
 Camera cam=hostCamera?*hostCamera:atlasCam;if(!hostCamera)cam.position=atlasCam.position-first.position;
 const Vec hostWorld=first.position;
 const double focal=h/(2*std::tan(pi/6));
 // Synthetic system decorations are local-frame objects, not survey entries.
 auto ring=[&](Vec center,double radius,Color color,Vec normal){
  Vec u=normal.cross(std::abs(normal.y)<.9?Vec{0,1,0}:Vec{1,0,0}).unit(),v=normal.cross(u).unit();
  auto previous=cam.project(center+u*radius,w,h);
  for(int j=1;j<=96;++j){double a=2*pi*j/96;auto next=cam.project(center+(u*std::cos(a)+v*std::sin(a))*radius,w,h);
   if(previous&&next&&onscreen(*previous,w,h)&&onscreen(*next,w,h))DrawLineEx(point(*previous),point(*next),1.f,color);previous=next;}
 };
 companionStars_.clear();std::vector<std::size_t> companions;
 for(auto id:ids){const auto& original=objects[id];if(!original.localBody||original.localBody->role!=LocalBodyRole::companion)continue;
  auto star=original;star.position=exoplanetOffsetAt(original,jd);
  if(star.kind!=Kind::blackHole){companions.push_back(companionStars_.size());companionStars_.push_back(star);}
  if(auto p=cam.project(star.position,w,h);p&&onscreen(*p,w,h)){
   if(star.kind==Kind::blackHole)DrawCircleLines(int(p->x),int(p->y),5,ORANGE);
   float marker=float(std::clamp(star.radiusKm/(auKm*pcAu)*focal/p->depth,4.,1200.));
   if(marker<100)ua::drawUiText(star.name.c_str(),int(p->x+marker+5),int(p->y),int(12*labelScale_),ORANGE);
   if(int(id)==selected)DrawCircleLines(int(p->x),int(p->y),marker+4,SKYBLUE);
   hits_.push_back({id,p->x,p->y,std::max(12.,double(marker))});
  }
 }
 if(!companions.empty()){companionGpu_.invalidate();companionGpu_.draw(companionStars_,companions,cam,w,h,false,false,false,starExposure_);}
 if(localSystemModel_.beltOuterAu>0){
  Vec normal=hostWorld.unit();if(normal.length()==0)normal={0,0,1};
  for(int j=0;j<5;++j)ring({},(localSystemModel_.beltInnerAu+(localSystemModel_.beltOuterAu-localSystemModel_.beltInnerAu)*j/4.)/pcAu,Color{144,126,104,50},normal);
 }
 for(auto id:ids){
  Object o=objects[id];if(o.orbitAu<=0||o.localBody)continue;o.position=hostWorld;
  auto previous=cam.project(exoplanetOrbitOffset(o,0),w,h);
  for(int i=1;i<=96;++i){
   auto next=cam.project(exoplanetOrbitOffset(o,2*pi*i/96),w,h);
   if(previous&&next&&onscreen(*previous,w,h)&&onscreen(*next,w,h))
    DrawLineEx(point(*previous),point(*next),int(id)==selected?1.6f:1.0f,Color{82,146,194,200});
   previous=next;
  }
 }
 std::vector<OpaqueSphere> blockers;
 if(host.radiusKm>0){
  exoplanetSun_.draw(exoplanetHost_,{0},cam,w,h,false,false,starHalos_,starExposure_);
  blockers.push_back({host.position,host.radiusKm/(auKm*pcAu)});
 }else if(auto p=cam.project(host.position,w,h);p&&onscreen(*p,w,h))DrawCircleV(point(*p),4,Color{255,230,180,255});
 if(auto p=cam.project(host.position,w,h);p&&onscreen(*p,w,h)){
  ua::drawUiText(host.name.c_str(),int(p->x)+8,int(p->y)+8,int(12*labelScale_),RAYWHITE);
  if(primaryCatalogId_){double marker=std::clamp(host.radiusKm/(auKm*pcAu)*focal/p->depth,4.,1200.);hits_.push_back({*primaryCatalogId_,p->x,p->y,std::max(12.,marker)});if(int(*primaryCatalogId_)==selected&&marker<100.)DrawCircleLines(int(p->x),int(p->y),float(marker+4),SKYBLUE);}
 }
 std::vector<std::pair<double,std::size_t>> order;
 for(auto id:ids){Object o=objects[id];o.position=hostWorld;if(o.orbitAu>0&&o.kind==Kind::exoplanet)order.push_back({(exoplanetOffsetAt(o,jd)-cam.position).dot(cam.forward()),id});}
 std::sort(order.begin(),order.end(),[](auto a,auto b){return a.first>b.first;});
 // Stream only the largest visible disc, avoiding cache churn between
 // neighbouring worlds. Other planets retain their small global maps.
 std::string textureFocus;double bestPixels=64.;
 for(const auto& entry:order){if(int(entry.second)==resolvedBody)continue;const auto& o=objects[entry.second];Vec p=exoplanetOffsetAt(o,jd);double radius=exoplanetSurface(o).radiusM/metresPerPc;
  Vec delta=p-cam.position;Vec view{delta.dot(cam.right()),delta.dot(cam.up()),delta.dot(cam.forward())};
  double pixels=radius*focal/std::max(radius,delta.length());
  if(pixels>bestPixels&&bodyBounds(view,radius,w,h)){bestPixels=pixels;textureFocus=o.id;}
 }
 additionalGpu_.virtualFocus(textureFocus);
 for(const auto& entry:order){
  auto id=entry.second;Object o=objects[id];o.position=hostWorld;o.position=exoplanetOffsetAt(o,jd);
  if(int(id)==resolvedBody){if(auto p=cam.project(o.position,w,h);p&&onscreen(*p,w,h))hits_.push_back({id,p->x,p->y,std::max(12.,exoplanetSurface(o).radiusM/metresPerPc*focal/p->depth)});continue;}
  double radius=exoplanetSurface(o).radiusM/metresPerPc;
  auto detail=std::find_if(localSystemModel_.planets.begin(),localSystemModel_.planets.end(),[&](const auto& p){return p.id==o.id;});
  auto light=systemLight(objects,ids,objects[id],jd);
  // All other solid bodies can occult the current disc; never include self.
  auto occluders=blockers;
  for(auto other:ids)if(other!=id){const auto& body=objects[other];if(body.radiusKm>0)occluders.push_back({exoplanetOffsetAt(body,jd),body.radiusKm/(auKm*pcAu)});}
  std::sort(occluders.begin(),occluders.end(),[&](auto a,auto b){return (a.center-cam.position).length()<(b.center-cam.position).length();});
  bool rendered=additionalGpu_.draw(o,cam,w,h,starExposure_,additionalAdapt_,occluders,jd,host.position,atmosphere,clouds,quality,light.primaryVisibility,light.secondaryDirection,light.secondaryFlux);
  if(detail!=localSystemModel_.planets.end()&&detail->ringOuterKm>0){
   Vec normal=exoWorldVector(o,jd,{0,1,0});
   if(!additionalGpu_.drawRing(o.position,radius,detail->ringInnerKm/(auKm*pcAu),detail->ringOuterKm/(auKm*pcAu),normal,o.position.unit()*-1.,cam,w,h,starExposure_,light.primaryVisibility))
    ring(o.position,detail->ringOuterKm/(auKm*pcAu),Color{175,155,119,95},normal);
  }
  if(o.localBody&&o.localBody->role==LocalBodyRole::comet){
   auto p=cam.project(o.position,w,h);auto tail=cam.project(o.position+o.position.unit()*std::min(.12/pcAu,o.position.length()*.15),w,h);
   if(p&&tail&&onscreen(*p,w,h)&&!hiddenCenter(cam.position,o.position,occluders,radius)){for(int k=0;k<8;++k){float a=float(k)/8,b=float(k+1)/8;DrawLineEx({float(p->x+(tail->x-p->x)*a),float(p->y+(tail->y-p->y)*a)},{float(p->x+(tail->x-p->x)*b),float(p->y+(tail->y-p->y)*b)},4.f*(1-a)+1.f,Fade(SKYBLUE,.35f*(1-a)));}}
  }
  auto p=cam.project(o.position,w,h);
  if(!p||!onscreen(*p,w,h)||hiddenCenter(cam.position,o.position,occluders,radius))continue;
  float marker=float(std::clamp(radius*focal/p->depth,3.,1200.));
  if(!rendered)DrawCircleV(point(*p),std::min(marker,7.f),Color{120,192,230,255});
  if(marker<100){ua::drawUiText(o.name.c_str(),int(p->x+marker+5),int(p->y),int(12*labelScale_),RAYWHITE);if(int(id)==selected)DrawCircleLines(int(p->x),int(p->y),marker+4,SKYBLUE);}
  hits_.push_back({id,p->x,p->y,std::max(12.,double(marker))});
 }
}
void Renderer::solar(const Camera& cam,double jd,int selected,int w,int h,bool physical,bool world,std::size_t idOffset,bool traced,const std::vector<Object>* extraObjects,const std::vector<std::size_t>* extraIds,int filter,int selectedCatalog,int resolvedBody){
 if(!world)clearHits();
 solarGlareActive_=false;
 auto pos=[&](Vec p){return world?eclipticToWorld(p):p;};
 if(!traced)for(std::size_t i=0;i<planets.size();++i){
  auto prev=cam.project(pos(orbitPoint(planets[i],jd,0)),w,h);
  for(int s=1;s<=180;++s){
   auto next=cam.project(pos(orbitPoint(planets[i],jd,2*pi*s/180)),w,h);
   if(prev&&next&&onscreen(*prev,w,h)&&onscreen(*next,w,h)){
    Vector2 a=point(*prev),b=point(*next);bool active=selected==int(i)+1;
    DrawLineEx(a,b,active?3.6f:3.0f,Color{1,4,10,205});
    DrawLineEx(a,b,active?1.8f:1.15f,active?Color{105,196,255,235}:Color{82,112,158,205});
   }
   prev=next;
  }
 }
 struct Body{int i;ScreenPoint p;Vec position;double radius,actual,worldRadius,depth;Color col;const char* name;bool projected;std::optional<std::size_t> minorId;};
 std::vector<Body> bodies;
 auto add=[&](int i,Vec bodyPos,double radius,Color col,const char* name){
  Vec pworld=pos(bodyPos),delta=pworld-cam.position;double wr=radius/auKm/(world?pcAu:1);
  double depth=delta.dot(cam.forward()),distance=delta.length();
  bool insideSunWind=i==0&&world&&spaceWeather_&&starHalos_&&distance>wr&&distance<2.4*wr;
  if(distance<=wr||(!insideSunWind&&depth+wr<=0))return;
  auto p=cam.project(pworld,w,h);
  double actual=wr*h/(2*std::tan(pi/6)*std::max(wr,depth));
  if(actual<2&&(!p||!onscreen(*p,w,h)))return;
  ScreenPoint projected=p.value_or(ScreenPoint{w*.5,h*.5,depth});
  double marker=physical?std::max(.5,actual):std::max(i==0?7.:3.,actual);
  bodies.push_back({i,projected,pworld,marker,actual,wr,depth,col,name,bool(p),{}});
 };
 add(0,{},695700,Color{255,208,91,255},"Sun");
 for(std::size_t i=0;i<planets.size();++i)add(int(i)+1,solarBodyPosition(int(i)+1,jd),planets[i].radiusKm,rgba(planets[i].rgb),solarBodyName(int(i)+1));
 for(int id=moonId;id<=lastSolarBody;++id)add(id,solarBodyPosition(id,jd),solarBodyRadius(id),id==10?Color{218,194,116,255}:Color{177,176,171,255},solarBodyName(id));
 // Minor bodies join the same far-to-near list, rather than overlaying planets.
 std::vector<OpaqueSphere> major;
 for(const auto& b:bodies)major.push_back({b.position,b.worldRadius});
 if(world&&extraObjects&&extraIds){
  for(auto id:*extraIds){const auto& o=extraObjects->at(id);if(!isMinor(o.kind)||(filter&&filter!=int(o.kind)+1))continue;
   Vec d=o.position-cam.position;double z=d.dot(cam.forward()),radius=o.radiusKm/(auKm*pcAu);
   if(d.length()<=radius||z+radius<=0)continue;
   bodies.push_back({-1,{},o.position,0,0,radius,z,WHITE,o.name.c_str(),false,id});
  }
 }
 // Keep a single bounded orbital color cache for the largest visible rocky body.
 int virtualBody=-1;double largest=100.;
 for(const auto& b:bodies)if(!b.minorId&&(b.i==1||b.i==2||b.i==3||b.i==4||b.i>=moonId)&&b.actual>largest&&bodyBounds({(b.position-cam.position).dot(cam.right()),(b.position-cam.position).dot(cam.up()),b.depth},b.worldRadius,w,h)){largest=b.actual;virtualBody=b.i;}
 globes_.virtualBody(virtualBody);
 std::stable_sort(bodies.begin(),bodies.end(),[](const auto& a,const auto& b){return a.depth>b.depth;});
 for(auto b:bodies){
  if(b.minorId){
   additionalBody(extraObjects->at(*b.minorId),*b.minorId,cam,selectedCatalog,w,h,major,jd);
   continue;
  }
  // Zero is the Sun's body ID, but nearestSolar() returns zero when no
  // solid planet is resolved. Never omit the Sun as a terrain body.
  if(b.i>0&&b.i==resolvedBody){if(b.projected&&onscreen(b.p,w,h))hits_.push_back({idOffset+std::size_t(b.i),b.p.x,b.p.y,std::max(12.,b.radius)});continue;}
  bool detailed=traced;
  // Solar contrast dims background stars, never the local Sun. The Sun is
  // an actual physical emitter even if the HYG/Gaia page is absent.
  if(b.i==0&&world){
   bool visible=b.projected&&onscreen(b.p,w,h);
   bool resolved=resolvedStellarVisible(cam,b.position,b.worldRadius,w,h);
   bool inside=spaceWeather_&&starHalos_&&(cam.position-b.position).length()<2.4*b.worldRadius;
   if((!traced&&(resolved||inside||b.actual>=2||visible))||(traced&&starHalos_&&visible)){
    static const std::vector<Object> solarEmitter=[](){
     Object o;o.id="Sun";o.name="Sun";o.kind=Kind::star;o.position={};o.absoluteMagnitude=4.83;o.luminositySolar=1.;o.colorIndex=.65;o.radiusKm=solarRadiusKm;
     return std::vector<Object>{o};
    }();
    Vec direction=b.position-cam.position;double distance=direction.length();
    double visibility=1.,angular=std::asin(std::clamp(b.worldRadius/distance,0.,1.));
    for(const auto& other:bodies){
     if(other.i==0||other.worldRadius<=0.)continue;
     Vec q=other.position-cam.position;double length=q.length();
     if(length<=other.worldRadius||length-other.worldRadius>=distance-b.worldRadius)continue;
     double separation=std::atan2(direction.unit().cross(q.unit()).length(),direction.unit().dot(q.unit()));
     visibility=std::min(visibility,stellarDiscVisibility(angular,std::asin(std::clamp(other.worldRadius/length,0.,1.)),separation));
    }
    // Preserve the actual geometric disc at intermediate scales (2–24px).
    // Only the photographic wings are added to this disc; the stellar
    // point-spread core must not replace its physical angular diameter.
    bool baseReady=traced;
    if(!traced&&!resolved&&!inside&&b.actual>=2.)
     baseReady=globes_.draw(b.i,b.position,b.worldRadius,cam,w,h,jd,world);
    // Render additive optics directly into the current destination. The
    // existing HDR resolve is opaque and would erase the already drawn sky.
    // In a successful orbital path pass add only optics, never a second Sun.
    localSun_.draw(solarEmitter,{0},cam,w,h,false,false,starHalos_,starExposure_+starAdaptation_,baseReady,visibility);
    solarGlareActive_=localSun_.glareActive();
    detailed=true;
   }
  }
  if(!detailed&&b.actual>=2)detailed=globes_.draw(b.i,b.position,b.worldRadius,cam,w,h,jd,world);
  // Selected magnetized planet: sparse, depth-clipped dipole field lines.
  // Planetary weather remains illustrative and uses the existing corona toggle.
  if(!traced&&spaceWeather_&&b.i==selected&&b.actual>=22&&b.actual<300){
   auto magnetic=planetMagnetosphere(b.i);
   if(magnetic.strength>0.&&plasmaActivity_>0.){
    Vec observer=(cam.position-b.position)/b.worldRadius;
    Vec sun=(b.position*-1).unit();
    Vec axis=world?eclipticToWorld(magnetic.axis).unit():magnetic.axis;
    double wind=solarWindActivity(b.position.length()*(world?pcAu:1.),plasmaTime_,plasmaActivity_);
    double opacity=smoothUnit((b.actual-22.)/35.)*(1.-smoothUnit((b.actual-220.)/80.));
    Color color{75,170,235,static_cast<unsigned char>(std::clamp(95.*opacity*wind,0.,150.))};
    auto project=[&](Vec p)->std::optional<Vector2>{
     if(!prominenceOffLimb(observer,p))return {};
     auto q=cam.project(b.position+p*b.worldRadius,w,h);
     if(!q||!onscreen(*q,w,h))return {};
     return point(*q);
    };
    for(int k=0;k<6+3*plasmaQuality_;++k){
     double longitude=2*pi*k/(6+3*plasmaQuality_),shell=2.2+double(k%3)*.65;
     double start=std::asin(std::sqrt(1./shell));
     std::optional<Vector2> prev;
     for(int j=0;j<=48;++j){
      double theta=std::lerp(start,pi-start,double(j)/48.);
      auto p=magnetospherePoint(axis,sun,longitude,theta,shell,wind);
      auto q=project(p);
      if(q&&prev){
       double mid=std::lerp(start,pi-start,(j-.5)/48.);
       if(prominenceOffLimb(observer,magnetospherePoint(axis,sun,longitude,mid,shell,wind)))DrawLineEx(*prev,*q,1.0f,color);
      }
      prev=q;
     }
    }
   }
  }
  if(!b.projected)continue;
  if(!detailed&&onscreen(b.p,w,h)){
   float rr=float(std::min(b.radius,3000.));
   DrawCircleV(point(b.p),rr+2.2f,Color{0,2,7,235});
   DrawCircleV(point(b.p),rr,b.col);
  }
  // Center-based visibility for labels, never draw a hidden satellite label on a foreground planet.
  std::vector<OpaqueSphere> others;for(const auto& sphere:major)if((sphere.center-b.position).length()>0)others.push_back(sphere);
  bool covered=hiddenCenter(cam.position,b.position,others,b.worldRadius);
  if(onscreen(b.p,w,h)&&!covered){
   if((!traced||b.actual>=2)&&b.radius<250){
    int fs=std::max(11,int(12*labelScale_)),x=int(b.p.x+b.radius+5*labelScale_),y=int(b.p.y);
    int tw=ua::measureUiText(b.name,fs);DrawRectangle(x-3,y-2,tw+6,fs+5,Color{2,7,14,185});
    ua::drawUiText(b.name,x+1,y+1,fs,Color{0,0,0,230});ua::drawUiText(b.name,x,y,fs,Color{226,236,248,255});
   }
   if(b.i==selected&&b.radius<250){DrawCircleLines(int(b.p.x),int(b.p.y),float(b.radius+6),Color{0,4,10,230});DrawCircleLines(int(b.p.x),int(b.p.y),float(b.radius+4),SKYBLUE);}
   hits_.push_back({idOffset+std::size_t(b.i),b.p.x,b.p.y,std::max(12.,b.radius)});
  }
 }

}
void Renderer::additionalBody(const Object& o,std::size_t id,const Camera& cam,int selected,int w,int h,std::span<const OpaqueSphere> blockers,double jd){
 bool minor=isMinor(o.kind);
 double physical=minor?o.radiusKm/auKm/pcAu*minorBound(minorVisual(o)):illustrationRadiusPc(o);
 bool covered=hiddenCenter(cam.position,o.position,blockers,physical);
 Color c=extragalactic(o.kind)?Color{255,204,140,255}:o.kind==Kind::nebula?Color{220,116,181,255}:o.kind==Kind::cluster?Color{255,220,150,255}:o.kind==Kind::dwarf?Color{190,170,152,255}:o.kind==Kind::comet?Color{100,220,230,255}:Color{145,139,130,255};
 bool rendered=additionalGpu_.draw(o,cam,w,h,starExposure_,additionalAdapt_,blockers,jd);
 auto p=cam.project(o.position,w,h);if(!p||!onscreen(*p,w,h))return;
 float radius=float(std::clamp(physical*h/(2*std::tan(pi/6)*p->depth),minor?1.5:5.,1200.));
 // The shader clips resolved bodies per pixel. Markers and labels use center visibility.
 if(covered)return;
 if(!rendered){if(minor)DrawCircleV(point(*p),std::min(radius,8.f),c);else{DrawCircleLines(int(p->x),int(p->y),5,c);DrawCircleV(point(*p),1,c);}}
 if((int(id)==selected||o.kind==Kind::dwarf||!minor)&&radius<250)ua::drawUiText(o.name.c_str(),int(p->x+radius+4),int(p->y),int(12*labelScale_),c);
 hits_.push_back({id,p->x,p->y,std::max(9.,double(radius))});
}
void Renderer::additional(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int selected,int filter,int w,int h,bool includeMinor){
 std::vector<std::size_t> visible;visible.reserve(ids.size());
 for(auto id:ids){const auto& o=objects[id];if(filter&&filter!=int(o.kind)+1)continue;if(isMinor(o.kind)&&(!includeMinor||!solarDetail(cam.position)))continue;visible.push_back(id);}
 const Vec f=cam.forward();
 std::stable_sort(visible.begin(),visible.end(),[&](auto a,auto b){return (objects[a].position-cam.position).dot(f)>(objects[b].position-cam.position).dot(f);});
 for(auto id:visible)additionalBody(objects[id],id,cam,selected,w,h);
}
std::optional<std::size_t> Renderer::pick(float x,float y)const{
 double best=144;std::optional<std::size_t> index;
 if(pickObjects_){for(auto i:pickIds_){auto p=pickCamera_.project((*pickObjects_)[i].position,pickWidth_,pickHeight_);if(!p||!onscreen(*p,pickWidth_,pickHeight_))continue;double d=(p->x-x)*(p->x-x)+(p->y-y)*(p->y-y);if(d<=best){best=d;index=i;}}}
 // Overlay hits follow back-to-front drawing order. The top visible body
 // takes priority over a background star, even if the star center is closer.
 for(auto it=hits_.rbegin();it!=hits_.rend();++it){const auto& h=*it;double d=(h.x-x)*(h.x-x)+(h.y-y)*(h.y-y);if(d<=h.radius*h.radius)return h.index;}
 return index;
}
}
