#pragma once
#include "atlas/galaxy.hpp"
#include "atlas/stellar_evolution.hpp"
#include "atlas/star_gpu.hpp"
#include "raylib.h"
#include <unordered_set>
namespace ua {
class DeepGpu {
 Shader volume_{},evolution_{};
 Texture2D nebulaVolume_{};
 bool evolutionFailed_=false;
 StarGpu stars_,localStars_;
 Texture2D photo_{};
 Image photoImage_{};
 double photoScale_=1.;
 GalaxyProfile profile_{};
 GalaxyPopulation population_;
 GalaxyCatalogIndex observed_,archiveIndex_;
 std::vector<Object> archive_;
 std::unordered_set<std::string> residentIds_;
 int archiveGeneration_=-2;
 std::optional<Object> pinnedTarget_;
 bool occupied(Vec p)const{return observed_.occupied(p)||archiveIndex_.occupied(p)||(pinnedTarget_&&!isProcedural(*pinnedTarget_)&&(p-pinnedTarget_->position).length()<=2.);}
 const std::vector<Object>* catalog_=nullptr;
 Object observedObject(const GalaxyCatalogPoint& point)const;
 std::vector<Object> local_;
 std::vector<std::size_t> localIds_;
 Vec localOrigin_{};
 bool localValid_=false;
 std::uint32_t populationSeed_=0;
 DeepKind populationKind_=DeepKind::nebula;
 void prepare(DeepKind kind,std::uint32_t seed);
 std::vector<Object> points_;
 std::vector<std::size_t> ids_,drawnOverview_,drawnLocal_;
 std::vector<std::uint64_t> overviewStarIds_;
 DeepKind kind_=DeepKind::spiral;
 std::uint32_t seed_=42;
 std::size_t count_=0;
 public:
 ~DeepGpu();
 DeepGpu()=default;
 DeepGpu(const DeepGpu&)=delete;
 DeepGpu& operator=(const DeepGpu&)=delete;
 void configure(std::string_view id,const std::filesystem::path& data,const Object* catalog=nullptr);
 void preparePopulation(DeepKind kind,std::uint32_t seed){if(kind<DeepKind::cluster)prepare(kind,seed);}
 void attachCatalog(const GalaxyFrame& frame,const std::vector<Object>& catalog,std::size_t count);
 void updateArchive(const GalaxyFrame& frame,const std::vector<Object>& stars,int generation);
 void pinTarget(std::optional<Object> star);
 bool hasCatalog()const{return catalog_!=nullptr;}
 std::size_t observedCount()const{return observed_.size();}
 std::size_t archiveCount()const{return archiveIndex_.size();}
 std::optional<Object> catalogStar(std::string_view id)const;
 DeepKind morphology()const{return profile_.kind;}
 bool drawEvolution(double mass,double age,double time,int quality,double zoom,bool magneticMap);
 void stellarSurface(double time,bool detail,bool corona,double activity,int quality){localStars_.surfaceEffects(time,detail,corona,activity);localStars_.plasmaQuality(quality);}
 bool photographed()const{return photo_.id!=0;}
 double radiusPc()const{return profile_.radiusPc;}
 std::uint64_t population()const{return population_.size();}
 std::optional<Object> address(std::uint64_t id)const;
 std::optional<Object> nearest(const Camera& cam)const;
 std::optional<std::pair<Object,double>> systemEntry(Vec fromNormalized,Vec toNormalized)const;
 std::optional<Object> pick(const Camera& cam,double x,double y,int w,int h)const;
 void draw(const Camera& cam,DeepKind kind,std::uint32_t seed,std::size_t count,int steps,bool dust,bool stars,std::string_view omitStar={},bool overlay=false);
};
}
