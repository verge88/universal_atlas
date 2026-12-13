#include "atlas/minor.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
using namespace ua;
int main(){
 MinorOrbit o{"id","fixture",Kind::asteroid,j2000,2,.25,0,0,0,0,1};
 if(std::abs(minorPosition(o,j2000).length()*pcAu-1.5)>1e-10)return 1;
 o.mean=180;if(std::abs(minorPosition(o,j2000).length()*pcAu-2.5)>1e-10)return 2;
 o.e=.999;o.mean=.01;if(!std::isfinite(minorPosition(o,j2000).length()))return 3;
 Object body;body.kind=Kind::dwarf;body.name="136108 Haumea";auto h=minorVisual(body);
 if(!h.observedAxes||h.axes.x/h.axes.y<2.2||std::abs(h.axes.x*h.axes.y*h.axes.z-1.)>1e-9)return 4;
 body.kind=Kind::asteroid;body.name="25143 Itokawa";auto it=minorVisual(body);
 if(it.form!=2||minorBound(it)<it.axes.x)return 5;
 body.name="unknown";body.id="fixture";if(minorVisual(body).observedAxes||minorVisual(body).irregular<=0.)return 6;
 const std::array<std::pair<unsigned,double>,5> expected{{
  {1,469.7},{134340,1188.3},{136108,798.0},{136199,1163.0},{136472,715.0}
 }};
 for(const auto& [designation,radius]:expected){
  MinorOrbit dwarf{"JPL "+std::to_string(20000000u+designation),
                   "unlabelled dwarf",Kind::dwarf,j2000,40,.2,10,20,30,40,0.};
  auto resolved=minorObject(dwarf,j2000);
  if(minorDesignation(resolved)!=designation||std::abs(resolved.radiusKm-radius)>1e-9)return 7;
  if(resolved.note.find("mean radius fallback")==std::string::npos)return 8;
 }
 MinorOrbit measured{"JPL 20134340","134340 Pluto",Kind::dwarf,j2000,40,.2,10,20,30,40,1200.};
 if(std::abs(minorObject(measured,j2000).radiusKm-1200.)>1e-9)return 9;
 std::cout<<"Minor orbit and dwarf-radius tests passed\n";
}
