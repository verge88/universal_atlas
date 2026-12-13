#pragma once
#include "atlas/core.hpp"
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
namespace ua {
// An explicitly fictional, reproducible population; never part of survey data.
inline constexpr std::uint64_t proceduralSeed=0x55412d554e495631ULL;
struct ProceduralCounts {std::size_t stars{},galaxies{},planets{},nebulae{},clusters{},moons{},companions{},smallBodies{};std::size_t total()const{return stars+galaxies+planets+nebulae+clusters+moons+companions+smallBodies;}};
struct ProceduralPopulation {std::vector<Object> objects;ProceduralCounts counts;};
struct SectorKey {
 std::uint64_t galaxy{};int x{},y{},z{};
 bool operator==(const SectorKey&)const=default;
 bool operator<(const SectorKey& b)const{return std::tie(galaxy,x,y,z)<std::tie(b.galaxy,b.x,b.y,b.z);}
};
struct SectorGalaxy {
 std::uint64_t id{};Vec center{};double radius{};bool home=false;
 double morphology=4.;Vec normal{0,1,0},right{1,0,0},up{0,0,1};
};
struct GalacticDensity {double disk{},bulge{},halo{},cluster{},dust{};double stars()const{return disk+bulge+halo+cluster;}};
GalacticDensity galacticDensity(const SectorGalaxy& galaxy,Vec worldPosition);
double virtualStarCount(const SectorGalaxy& galaxy);
struct GalacticAggregate {
 Vec center{};double half{},population{};std::uint64_t id{};
};
struct GalacticLod {
 std::vector<Object> points;
 std::vector<GalacticAggregate> cells;
 double virtualStars{},representedStars{},localStars{};
};
GalacticLod galaxyLod(const SectorGalaxy& galaxy,Vec observer,std::size_t budget=2048);

inline constexpr double sectorSizePc=16.;
inline constexpr std::size_t sectorResidentLimit=28,sectorStarLimit=128;
class SectorStream {
 std::vector<SectorGalaxy> galaxies_;
 std::set<SectorKey> occupied_;
 std::map<SectorKey,ProceduralPopulation> resident_;
 std::uint64_t seed_;
 std::optional<SectorGalaxy> nearest(Vec observer)const;
 SectorKey key(const SectorGalaxy& galaxy,Vec observer)const;
 ProceduralPopulation generate(const SectorGalaxy& galaxy,SectorKey key)const;
 public:
 explicit SectorStream(const std::vector<Object>& catalog,std::uint64_t seed=proceduralSeed,bool legacyExternalStars=true);
 bool update(Vec observer,bool enabled=true,std::optional<Vec> pin={});
 ProceduralPopulation population()const;
 GalacticLod hierarchy(Vec observer,std::size_t budget=2048)const;
 std::size_t residentCount()const{return resident_.size();}
};
ProceduralPopulation generateUniverse(const std::vector<Object>& observed,std::uint64_t seed=proceduralSeed,bool legacyExternalStars=true);
}
