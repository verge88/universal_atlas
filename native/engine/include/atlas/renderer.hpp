#pragma once
#include "atlas/core.hpp"
#include "atlas/system_model.hpp"
#include "atlas/spatial.hpp"
#include "atlas/star_gpu.hpp"
#include "atlas/deep_gpu.hpp"
#include "atlas/terrain_gpu.hpp"
#include "atlas/body_gpu.hpp"
#include "atlas/additional_gpu.hpp"
#include "atlas/orbital_visibility.hpp"
#include "atlas/hdr.hpp"
#include "raylib.h"
#include <vector>
namespace ua {
struct Hit {std::size_t index;double x,y;double radius=12;};
class Renderer {
 std::vector<Hit> hits_;
 StarGpu stars_,archiveStars_,localSun_,exoplanetSun_,galaxyStars_;
 std::vector<Object> exoplanetHost_;
 std::optional<std::size_t> primaryCatalogId_;
 SystemModel localSystemModel_;
 std::vector<Object> companionStars_;
 StarGpu companionGpu_;
 int archivePage_=-1;
 PlanetHdr stellarHdr_;
 double starExposure_=0,starBackgroundBias_=0,starAdaptation_=0;
 bool starAutoExposure_=false;
 bool spaceWeather_=true;double plasmaTime_=0,plasmaActivity_=1;
 int plasmaQuality_=2;
 bool solarContrastActive_=false;
 bool starHalos_=true,starHdr_=true,sunRendered_=false,solarGlareActive_=false;
 const std::vector<Object>* sunCatalog_{};
 std::optional<std::size_t> sunIndex_;
 BodyGpu globes_;
 AdditionalGpu additionalGpu_;
 bool additionalAdapt_=true;
 const std::vector<Object>* pickObjects_{};
 std::vector<std::size_t> pickIds_;
 Camera pickCamera_;
 int pickWidth_{},pickHeight_{};
 TerrainGpu terrain_;
 DeepGpu galaxyPreview_;
 std::filesystem::path galaxyData_;
 std::string previewGalaxyId_;
 std::size_t previewCount_=32768;
 int previewSteps_=48;
 bool previewDust_=true,previewStars_=true;
 std::size_t candidates_{},tiles_{};
 void additionalBody(const Object& object,std::size_t id,const Camera& cam,int selected,int w,int h,std::span<const OpaqueSphere> blockers={},double jd=2451545.);
 double labelScale_=1;
 public:
 ~Renderer();
 void stellarSurface(double time,bool detail,bool corona,double activity,int quality=2){spaceWeather_=corona;plasmaTime_=time;plasmaActivity_=activity;plasmaQuality_=quality;globes_.spaceWeather(time,corona,activity);globes_.quality(quality);stars_.plasmaQuality(quality);archiveStars_.plasmaQuality(quality);localSun_.plasmaQuality(quality);stars_.surfaceEffects(time,detail,corona,activity);archiveStars_.surfaceEffects(time,detail,corona,activity);localSun_.surfaceEffects(time,detail,corona,activity);exoplanetSun_.plasmaQuality(quality);exoplanetSun_.surfaceEffects(time,detail,corona,activity);}
 void stellarPhotography(double ev,bool halos,bool hdr,double backgroundBias=0,bool solarContrast=false,bool autoExposure=false){starAutoExposure_=autoExposure;starExposure_=ev;starHalos_=halos;starHdr_=hdr;starBackgroundBias_=backgroundBias;solarContrastActive_=solarContrast;}
 void atmosphere(bool on){globes_.atmosphere(on);}
 void clouds(bool on){globes_.clouds(on);}
 void labelScale(double scale){labelScale_=scale;}
 void lighting(bool reflected,bool adapt,double ev,const std::vector<StellarEmitter>& stars){globes_.lighting(reflected,adapt,ev,stars);additionalAdapt_=adapt;}
 void nightInspection(bool on){globes_.nightInspection(on);additionalGpu_.nightInspection(on);}
 void virtualPlanetColor(bool on,int mib){globes_.virtualColor(on,mib);additionalGpu_.virtualColor(on,mib);}
 std::size_t exoOrbitalPages()const{return additionalGpu_.orbitalPages();}
 std::size_t orbitalColorPages()const{return globes_.orbitalPages();}
 int orbitalMapWidth()const{return globes_.orbitalMapWidth();}
 int cloudMapWidth()const{return globes_.cloudMapWidth();}
 Renderer()=default;
 Renderer(const Renderer&)=delete;
 Renderer& operator=(const Renderer&)=delete;
 void galaxyPreviewSettings(const std::filesystem::path& data,std::size_t count,int steps,bool dust,bool stars){if(data!=galaxyData_){galaxyData_=data;previewGalaxyId_.clear();}previewCount_=count;previewSteps_=steps;previewDust_=dust;previewStars_=stars;}
 void catalog(const std::vector<Object>& objects,const SpatialIndex& spatial,const Camera& camera,Mode mode,bool gaia,int filter,int selected,int w,int h,std::size_t budget,bool hideSun=false,const std::vector<Object>* archive=nullptr,const std::vector<std::size_t>* archiveIds=nullptr,int archivePage=-1,const std::vector<std::size_t>* system=nullptr,const SpatialIndex* generated=nullptr,const SpatialIndex* streamed=nullptr,const std::vector<Object>* aggregates=nullptr,std::string_view omitGalaxy={});
 void exoplanetSystem(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& camera,double jd,int selected,int w,int h,bool atmosphere=true,bool clouds=true,int quality=2,const Camera* hostCamera=nullptr,int resolvedBody=-1);
 void invalidateGalaxy(){galaxyStars_.invalidate();}
 void invalidateCatalog(){stars_.invalidate();exoplanetHost_.clear();primaryCatalogId_.reset();clearHits();}
 void clearHits(){hits_.clear();pickObjects_=nullptr;pickIds_.clear();}
 std::size_t candidates()const{return candidates_;}
 std::size_t tiles()const{return tiles_;}
 std::size_t uploads()const{return stars_.uploads();}
 bool stellarFallback()const{return stars_.usingFallback();}
 bool solarGlareActive()const{return solarGlareActive_;}
 int stellarFallbackResolution()const{return stars_.fallbackResolution();}
 int stellarObservationResolution()const{return stars_.observationResolution();}
 int stellarMicroResolution()const{return stars_.microResolution();}
 void additional(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Camera& cam,int selected,int filter,int w,int h,bool includeMinor=true);
 void solar(const Camera& camera,double jd,int selected,int w,int h,bool physical,bool world=false,std::size_t idOffset=0,bool traced=false,const std::vector<Object>* extraObjects=nullptr,const std::vector<std::size_t>* extraIds=nullptr,int filter=0,int selectedCatalog=-1,int resolvedBody=-1);
 std::optional<std::size_t> pick(float x,float y)const;
 // Emergency render-only fallback if the terrain renderer cannot draw.
 bool solarSurfaceFallback(int id,Vec center,double radius,const Camera& camera,int w,int h,double jd){
  Camera safe=camera;Vec d=safe.position-center;
  if(d.length()<=radius*1.001){auto dir=d.unit();if(dir.length()==0.)dir=camera.forward()*-1.;safe.position=center+dir*(radius*1.001);}
  return globes_.draw(id,center,radius,safe,w,h,jd,true);
 }
 int terrainMapWidth()const{return terrain_.mappedSurfaceWidth();}
 void terrain(const SurfaceCamera& camera,std::size_t budget,const PlanetEffects& effects){terrain_.draw(camera,budget,effects);}
 std::size_t terrainColorCache()const{return terrain_.colorCached();}
 bool terrainGpuActive()const{return terrain_.gpuActive();}
 bool terrainPathActive()const{return terrain_.pathActive();}
 int terrainPathSamples()const{return terrain_.pathSamples();}
 std::size_t terrainScatterCount()const{return terrain_.scatterCount();}
 std::size_t terrainTiles()const{return terrain_.active();}
 std::size_t terrainCache()const{return terrain_.cached();}
};
}
