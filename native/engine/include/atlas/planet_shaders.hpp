#pragma once
#include "atlas/atmosphere.hpp"
#include "atlas/terrain.hpp"
#include "raylib.h"
namespace ua {
class PlanetShaders {
 Shader sky_{},ground_{};
 public:
 ~PlanetShaders();
 PlanetShaders()=default;
 PlanetShaders(const PlanetShaders&)=delete;
 PlanetShaders& operator=(const PlanetShaders&)=delete;
 void init();
 void update(const SurfaceCamera& camera,const PlanetEffects& effects);
 void sky();
 Shader ground()const{return ground_;}
 void patch(Vec origin,Vec observer,double radius);
};
}
