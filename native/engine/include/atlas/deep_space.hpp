#pragma once
#include "atlas/variation.hpp"
#include <cstdint>
#include <string_view>
namespace ua {
enum class DeepKind {spiral,elliptical,irregular,cluster,nebula};
struct DeepStructure {
 int arms;
 double winding,phase;
 Vec axes; // radial, vertical and transverse scales
 Vec light; // central concentration, arm sharpness and dust strength
 Vec offset; // independent noise coordinates
};
inline DeepStructure deepStructure(std::uint32_t seed){
 auto u=[seed](unsigned i){return variation(seed,i);};
 return {2+int(4*u(0)),(u(1)<.5?-1.:1.)*(2.2+5.6*u(2)),2*pi*u(3),
         {.72+.39*u(4),.52+.92*u(5),.55+.53*u(6)},
         {.42+1.35*u(7),2.5+6.*u(8),.32+1.38*u(9)},
         {128*u(10),128*u(11),128*u(12)}};
}
// Match the varying spiral pitch in the atlas, dust and stellar samples.
inline double spiralTurn(const DeepStructure& model,double r){
 double bend=(model.axes.z-.815)*2.8;
 return model.winding*r*(1.+bend*(1.-r));
}
const char* deepName(DeepKind kind);
std::uint32_t deepSeed(std::string_view id);
std::vector<Vec> generateDeepPoints(DeepKind kind,std::uint32_t seed,std::size_t count);
}
