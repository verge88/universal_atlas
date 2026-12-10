#pragma once
#include "atlas/core.hpp"
namespace ua {
struct OrbitalAir {Vec tint;double scaleHeight,thickness,density;};
// Approximate scale heights in planetary radii; artistic optical parameters.
inline constexpr OrbitalAir airProfiles[]={
 {{},0,0,0},{{},0,0,0},
 {{1.,.79,.43},.00263,.018,3.8},
 {{.19,.43,1.},.00133,.016,2.1},
 {{.78,.53,.36},.00319,.020,.42},
 {{.67,.73,.85},.00038,.008,1.3},
 {{.92,.76,.49},.00099,.012,1.8},
 {{.32,.82,.91},.00109,.014,1.4},
 {{.27,.52,1.},.00081,.012,1.6},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0},{{},0,0,0}
};
}
