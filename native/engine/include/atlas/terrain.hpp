#pragma once
#include "atlas/core.hpp"
#include "atlas/elevation.hpp"
#include <cstdint>
namespace ua {
struct Tile {
 int face{},depth{};
 double u{-1},v{-1},size{2};
 std::uint64_t id{};
};
struct SurfaceMesh {
 Vec origin;
 std::vector<float> positions,normals,texcoords;
 std::vector<unsigned char> colors;
 std::vector<unsigned short> indices;
};
Vec cubeDirection(int face,double u,double v);
std::vector<Tile> terrainTiles(Vec observerRadius,std::size_t budget=96,double threshold=.28,int maxDepth=19,unsigned seed=42,bool ocean=false,const ElevationGrid* dem=nullptr,double radiusM=6371000);
SurfaceMesh buildPatch(const Tile& tile,double radiusM,unsigned seed,int resolution=12,bool ocean=false,const ElevationGrid* dem=nullptr);
struct SurfaceCamera {
 double radiusM=6371000;
 unsigned seed=42;
 Vec position{};
 double yaw{},pitch=-pi/2+.03,roll=0;
 bool descending=false,ocean=false;
 std::optional<Vec> renderForward,renderUp;
 std::shared_ptr<const ElevationGrid> dem;
 double groundRadius()const;
 void reset(double radius,unsigned newSeed);
 double altitude()const;
 Vec radial()const;
 Vec north()const;
 Vec forward()const;
 Vec viewUp()const;
 void alignUp(Vec desired);
 void turn(double dx,double dy);
 void move(double f,double r,double vertical,double dt,bool boost);
 void zoom(double wheel);
 void update(double dt);
 void clampGround();
};
}
