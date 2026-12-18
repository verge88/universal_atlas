#pragma once
#include "atlas/core.hpp"
#include <cstdint>
namespace ua {
// Random-access channels keep each property stable when another is added.
inline double variation(std::uint32_t seed,std::uint32_t channel){
 auto x=seed+0x9e3779b9u*(channel+1u);
 x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
 return double(x)/4294967296.;
}
}
