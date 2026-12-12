#pragma once
#include "atlas/core.hpp"
#include <cstdint>
namespace ua {
// An explicitly fictional, reproducible population; never part of survey data.
inline constexpr std::uint64_t proceduralSeed=0x55412d554e495631ULL;
struct ProceduralCounts {std::size_t stars{},galaxies{},planets{},nebulae{},clusters{};std::size_t total()const{return stars+galaxies+planets+nebulae+clusters;}};
struct ProceduralPopulation {std::vector<Object> objects;ProceduralCounts counts;};
ProceduralPopulation generateUniverse(const std::vector<Object>& observed,std::uint64_t seed=proceduralSeed);
}
