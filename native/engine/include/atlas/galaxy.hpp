#pragma once
#include "atlas/deep_space.hpp"
#include <functional>
namespace ua {
struct GalaxyProfile {
 DeepKind kind=DeepKind::spiral;
 double radiusPc=15000;
 std::uint64_t population=100000000000ULL;
 double photoFovDeg=0;
};
GalaxyProfile galaxyProfile(std::string_view id);
GalaxyProfile galaxyProfile(const Object& galaxy);
// The observational image plane faces the Solar System; north maps to -Z.
// This is an inferred orientation, not a measured galaxy disk inclination.
struct GalaxyFrame {
 Vec center{},x{1,0,0},y{0,1,0},z{0,0,1};
 double radiusPc=1.;
 Vec localDirection(Vec v)const{return {v.dot(x),v.dot(y),v.dot(z)};}
 Vec worldDirection(Vec v)const{return x*v.x+y*v.y+z*v.z;}
 Vec localPosition(Vec p)const{return localDirection(p-center)/radiusPc;}
 Vec worldPosition(Vec p)const{return center+worldDirection(p)*radiusPc;}
 Camera enter(const Camera& world)const;
 Camera leave(const Camera& local)const;
};
GalaxyFrame galaxyFrame(const Object& galaxy,double radiusPc);
inline constexpr double galaxyEnterRadius=2.8,galaxyExitRadius=4.2;
bool enterGalaxyDistance(const GalaxyFrame& frame,Vec world);
bool leaveGalaxyDistance(Vec local);
// Smooth cross-fade of unresolved overview samples and physical local stars.
double galaxyLocalWeight(double normalizedDistance);
Camera galaxyExitCamera(const GalaxyFrame& frame,const Camera& local,bool forceOutside);
inline constexpr double galaxySystemEntryPc=250./pcAu;
// First segment entry into a host-centred system sphere, including a start inside.
std::optional<double> galaxySystemEntry(Vec from,Vec to,Vec host,double radiusPc=galaxySystemEntryPc);
// A bounded, reproducible illustrative planetary system. The first object
// is the primary; remaining objects reuse the regular atlas orbit model.
std::vector<Object> galaxyStarSystem(const Object& primary);
// Host-centred parsecs <-> rotating planet-centred metres. The latter is
// authoritative close to the surface, even in a distant galaxy.
Camera galaxyPlanetEnter(const Camera& host,const Object& planet,double jd);
Camera galaxyPlanetLeave(const Camera& local,const Object& planet,double jd);

// Compact implicit k-d tree of resident catalog stars in galaxy-local parsecs.
// Catalog indices remain authoritative; observed objects are not regenerated.
struct GalaxyCatalogPoint {Vec position;std::size_t index;};
class GalaxyCatalogIndex {
 std::vector<GalaxyCatalogPoint> points_;
 void partition(std::size_t first,std::size_t last,int axis);
 bool occupied(Vec observer,double radius2,std::size_t first,std::size_t last,int axis)const;
 public:
 void reset(const GalaxyFrame& frame,const std::vector<Object>& catalog,std::size_t count);
 std::size_t size()const{return points_.size();}
 bool occupied(Vec observer,double radiusPc=2.)const;
 std::vector<GalaxyCatalogPoint> nearby(Vec observer,std::size_t budget,double radiusPc)const;
 std::optional<GalaxyCatalogPoint> find(const std::vector<Object>& catalog,std::string_view id)const;
};
// Broad-phase index for free-flight arrival at external galaxies. Catalog
// indices are stable because only the streamed stellar tail is replaced.
class GalaxyGateway {
 struct Entry {Vec center;double radius;std::size_t index;};
 std::vector<Entry> entries_;
 double maxReach_=0.;
 public:
 void reset(const std::vector<Object>& catalog,std::size_t count);
 std::optional<std::size_t> nearest(Vec position)const;
};
struct GalaxyAddress {std::string galaxy;std::uint64_t index;};
std::optional<GalaxyAddress> parseGalaxyAddress(std::string_view text);
std::string formatGalaxyAddress(std::string_view galaxy,std::uint64_t index);
class GalaxyPopulation {
 struct Cell {Vec center;std::uint64_t begin,count;};
 std::vector<Cell> cells_;
 GalaxyProfile profile_{};
 std::uint32_t seed_{};
 Object makeStar(std::uint64_t id,Vec center,double half)const;
 public:
 void reset(GalaxyProfile profile,std::uint32_t seed,const std::function<double(Vec)>& imageDensity={});
 std::uint64_t size()const{return cells_.empty()?0:profile_.population;}
 Object star(std::uint64_t id)const;
 std::vector<Object> nearby(Vec observerPc,std::size_t budget)const;
};
}
