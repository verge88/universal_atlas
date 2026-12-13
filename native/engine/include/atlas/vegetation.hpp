#pragma once
#include "atlas/exo_surface.hpp"
namespace ua {
enum class ScatterKind {tree,shrub,grass,rock};
struct SurfaceInstance {
 std::uint64_t id{};
 ScatterKind kind{};
 Vec position{},color{};
 double height{},width{},angle{},range{};
};
struct ScatterSite {double bed{},water{};ExoRegion region=ExoRegion::bareRock;double riparian=0.;};
struct ScatterBatch {Vec anchor{};std::vector<SurfaceInstance> instances;};
struct ScatterGeometry {
 Vec anchor{};std::size_t count{};
 std::vector<float> positions,normals,texcoords;
 std::vector<unsigned char> colors;
};
ScatterGeometry buildScatterGeometry(const ScatterBatch& batch,int quality);
using ScatterSampler=std::function<ScatterSite(Vec)>;
// Stable cube-sphere cells, in metres; only a bounded neighbourhood is evaluated.
ScatterBatch scatterSurface(unsigned seed,double radius,Vec observer,int quality,const ScatterSampler& sample);
ScatterBatch exoScatter(const ExoSurface& model,Vec observer,int quality);
double scatterRange(ScatterKind kind);
}
