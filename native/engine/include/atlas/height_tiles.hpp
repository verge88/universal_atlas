#pragma once
#include "atlas/terrain.hpp"
#include <array>
#include <functional>
namespace ua {
inline constexpr int heightResolution=32,heightSide=heightResolution+3,heightAtlasSlots=400,heightAtlasColumns=20;
struct HeightTile {
 Tile tile;
 Vec cubeCenter,axisU,axisV,origin;
 double centerRadius{},centerHeight{},centerWater{},radius{};
 bool ocean{};
 std::vector<float> waterDepths;
 std::vector<float> heights; // metre offsets relative to the center height, one-texel border
};
struct TerrainGrid {
 std::vector<float> vertices; // centered grid coordinates, z = skirt flag
 std::vector<unsigned short> indices;
};
HeightTile buildHeightTile(const Tile& tile,double radius,unsigned seed,bool ocean,const ElevationGrid* dem=nullptr);
TerrainGrid sharedTerrainGrid();
// Cancellation-safe reconstruction, reference for GPU float implementation.
Vec heightTilePosition(const HeightTile& t,int x,int y,bool skirt=false);
std::array<Tile,4> tileChildren(const Tile& t);
std::vector<Tile> tileHierarchy(const std::vector<Tile>& leaves);
std::vector<Tile> readyTerrainFrontier(const std::vector<Tile>& wanted,const std::function<bool(std::uint64_t)>& ready);
}
