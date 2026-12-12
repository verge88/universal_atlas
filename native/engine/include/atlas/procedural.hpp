#pragma once
#include "atlas/core.hpp"
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
namespace ua {
// An explicitly fictional, reproducible population; never part of survey data.
inline constexpr std::uint64_t proceduralSeed=0x55412d554e495631ULL;
struct ProceduralCounts {std::size_t stars{},galaxies{},planets{},nebulae{},clusters{};std::size_t total()const{return stars+galaxies+planets+nebulae+clusters;}};
struct ProceduralPopulation {std::vector<Object> objects;ProceduralCounts counts;};
struct SectorKey {
 std::uint64_t galaxy{};int x{},y{},z{};
 bool operator==(const SectorKey&)const=default;
 bool operator<(const SectorKey& b)const{return std::tie(galaxy,x,y,z)<std::tie(b.galaxy,b.x,b.y,b.z);}
};
struct SectorGalaxy {std::uint64_t id{};Vec center{};double radius{};bool home=false;};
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
 explicit SectorStream(const std::vector<Object>& catalog,std::uint64_t seed=proceduralSeed);
 bool update(Vec observer,bool enabled=true,std::optional<Vec> pin={});
 ProceduralPopulation population()const;
 std::size_t residentCount()const{return resident_.size();}
};
ProceduralPopulation generateUniverse(const std::vector<Object>& observed,std::uint64_t seed=proceduralSeed);
}
