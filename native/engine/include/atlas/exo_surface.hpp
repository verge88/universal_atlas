#pragma once
#include "atlas/core.hpp"
#include <cstdint>
#include <memory>
#include <vector>
namespace ua {
class ElevationGrid;
enum class ExoBiome {airless,desert,temperate,ocean,ice,volcanic,gas};
struct ExoSurface {
 std::uint32_t seed{};
 ExoBiome biome=ExoBiome::airless;
 double radiusM=6371000,temperatureK=250,irradiance=1;
 bool radiusAssumed=true,temperatureAssumed=true;
 bool solid()const{return biome!=ExoBiome::gas;}
 bool ocean()const{return biome==ExoBiome::temperate||biome==ExoBiome::ocean;}
 int atmosphereProfile()const;
 double height(Vec direction)const;
 Vec color(Vec direction)const;
};
ExoSurface exoplanetSurface(const Object& planet);
const char* exoBiomeName(ExoBiome b);
std::shared_ptr<const ElevationGrid> exoElevation(const ExoSurface& model);
std::vector<unsigned char> exoColorMap(const ExoSurface& model,int width=512,int height=256);
}
