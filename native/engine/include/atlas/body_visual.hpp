#pragma once
#include "atlas/core.hpp"
namespace ua {
// Radius is expressed in the camera's world units, never marker pixels.
struct BodyBounds {double x0,y0,x1,y1;};
std::optional<BodyBounds> bodyBounds(Vec center,double radius,double w,double h);
double bodyFocusDistance(double radiusKm);
}
