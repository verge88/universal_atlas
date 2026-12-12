#pragma once
#include "atlas/core.hpp"
#include "atlas/hydrology.hpp"
#include <cstdint>
#include <memory>
#include <vector>
#include <iosfwd>
namespace ua {
class ElevationGrid;
struct SurfaceCamera;
struct ExoWeather {double base{},top{},coverage{},seed{};};
enum class ExoRegion {bareRock,dunes,grasslike,forestlike,tundra,snow,glacier,basalt,lava,river,canyon,shallowWater,deepWater,cloudBands,lake};
const char* exoRegionName(ExoRegion region);
enum class ExoBiome {airless,desert,temperate,ocean,ice,volcanic,gas};
struct ExoSurface {
 std::uint32_t seed{};
 ExoBiome biome=ExoBiome::airless;
 double radiusM=6371000,temperatureK=250,irradiance=1,yearDays=365.25;
 bool radiusAssumed=true,temperatureAssumed=true;
 bool solid()const{return biome!=ExoBiome::gas;}
 bool hasAtmosphere()const{return biome!=ExoBiome::airless&&(biome!=ExoBiome::ice||(radiusM>=1500000&&temperatureK>=100));}
 bool ocean()const{return biome==ExoBiome::temperate||biome==ExoBiome::ocean;}
 int atmosphereProfile()const;
 ExoWeather weather()const;
 ExoRegion region(Vec direction)const;
 bool hasDrainage()const{return ocean()||biome==ExoBiome::desert;}
 std::shared_ptr<const Hydrology> hydrology()const;
 double waterDepth(Vec direction,double bedM)const;
 double channel(Vec direction)const;
 double height(Vec direction)const;
 Vec color(Vec direction)const;
 Vec detailedColor(Vec direction,double angularFootprint)const;
};
double exoWeatherClock(double jd);
std::optional<double> exoEntryFraction(Vec previousRelativePc,Vec currentRelativePc,double radiusM);
void enterExoFrame(SurfaceCamera& surface,Vec relativePc,Vec forward,Vec up={});
inline constexpr double exoBlendOuter=3.2,exoBlendInner=1.75;
double exoTerrainBlend(double radiusRatio);
// The planet-relative camera is authoritative near a world; the atlas
// projection is only for distant background and may round at large distances.
Camera leaveExoLocalFrame(const SurfaceCamera& surface,bool outside);
Camera exoAtlasCamera(const Camera& local,Vec hostPc,Vec orbitPc);
Camera exoHostCamera(const Camera& local,Vec orbitPc);
Camera leaveExoFrame(const SurfaceCamera& surface,Vec centerPc,bool outside);
ExoSurface exoplanetSurface(const Object& planet);
const char* exoBiomeName(ExoBiome b);
std::shared_ptr<const ElevationGrid> exoElevation(const ExoSurface& model);
struct Tile;
struct ExoMaterial {Vec gradient{};double roughness=.8;};
ExoMaterial exoMaterial(const ExoSurface& model,Vec direction,double angularFootprint);
std::vector<unsigned char> exoMaterialPage(const ExoSurface& model,const Tile& tile);
std::vector<unsigned char> exoColorPage(const ExoSurface& model,const Tile& tile);
void writeExoColorMap(const ExoSurface& model,int width,std::ostream& out);
std::vector<unsigned char> exoColorMap(const ExoSurface& model,int width=512,int height=256);
}
