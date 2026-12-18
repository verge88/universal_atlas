#pragma once
#include "atlas/core.hpp"
#include <cstdint>
namespace ua {
struct SystemRegion {std::string host;Vec center{};double radiusPc{};std::vector<std::size_t> ids;};
double systemRadiusPc(const std::vector<Object>& objects,const std::vector<std::size_t>& ids);
bool retainSystem(Vec relative,double radiusPc,bool alreadyActive);
std::string nearbySystem(const std::vector<SystemRegion>& systems,Vec observer,const std::string& previous);
enum class StellarRemnant {none,whiteDwarf,neutronStar,blackHole};
struct ModelOrbit {double aAu{},ecc{},periodDays{},phase{},inclination{};};
struct ModelCompanion {Object star;double massSolar{};StellarRemnant remnant{};ModelOrbit orbit;};
struct ModelMoon {std::string id;double radiusKm{},massEarth{};ModelOrbit orbit;};
struct ModelPlanetDetail {
 std::string id;double massEarth{},rotationDays{},tiltDeg{};
 bool locked=false;double ringInnerKm{},ringOuterKm{};
 std::vector<ModelMoon> moons;
};
struct SystemModel {
 double ageGyr{},metallicity{},primaryMass{};
 std::vector<ModelCompanion> companions;
 std::vector<ModelPlanetDetail> planets;
 double beltInnerAu{},beltOuterAu{},cometInnerAu{},cometOuterAu{};
};
std::vector<Object> materializeSystem(const Object& primary,const std::vector<Object>& planets);
struct SystemLight {double primaryVisibility=1.,secondaryFlux=0.;Vec secondaryDirection{};};
SystemLight systemLight(const std::vector<Object>& objects,const std::vector<std::size_t>& ids,const Object& target,double jd);
double eclipseVisibility(Vec observer,Vec light,double lightRadius,Vec blocker,double blockerRadius);
SystemModel modelSystem(const Object& primary,const std::vector<Object>& planets);
Vec modelOrbitPosition(const ModelOrbit& orbit,double jd,Vec hostDirection);
}
