#pragma once
#include "atlas/core.hpp"
#include <array>
namespace ua {
enum class GroundMaterial {rock,sand,dust,ice,soil,regolith};
inline constexpr int materialCount=6,materialResolution=128,materialSide=130,materialColumns=3,materialRows=2;
inline constexpr int materialWidth=materialColumns*materialSide,materialHeight=materialRows*materialSide;
struct MaterialPreset {const char* name;double periodM,roughness,reliefM,f0;};
inline constexpr std::array<MaterialPreset,materialCount> groundMaterials{{
 {"Rock",8,.79,.12,.04},{"Sand",4,.91,.025,.04},{"Dust",2,.93,.008,.035},
 {"Ice",8,.32,.035,.018},{"Soil",4,.84,.045,.04},{"Regolith",4,.88,.065,.045}
}};
struct MaterialSample {double modulation,height,dx,dy,roughness,occlusion;};
MaterialSample sampleGroundMaterial(GroundMaterial material,double u,double v);
// Two linear RGBA8 maps: RGB albedo multiplier + A height; RG signed surface
// gradients + B roughness + A micro-occlusion. One-texel periodic guard.
struct MaterialAtlas {std::vector<unsigned char> color,response;};
MaterialAtlas buildMaterialAtlas();
inline double materialPhase(double m){return std::isfinite(m)?m-64.*std::floor(m/64.):0.;}
}
