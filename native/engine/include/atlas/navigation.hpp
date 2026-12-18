#pragma once
#include "atlas/core.hpp"
#include <algorithm>
namespace ua {
inline bool focusCamera(Camera& c,Vec center){if((center-c.position).length()<=0)return false;c.lookAt(center);c.roll=0;return true;}
inline bool orbitCamera(Camera& c,Vec center,double dx,double dy,double wheel,double minimum){
 Vec rel=c.position-center;double r=rel.length();if(!(r>0))return false;
 double longitude=std::atan2(rel.z,rel.x)-dx*.004,latitude=std::clamp(std::asin(std::clamp(rel.y/r,-1.,1.))+dy*.004,-pi/2+.005,pi/2-.005);
 r=std::clamp(r*std::exp(-wheel*.16),std::max(1e-18,minimum),1e13);
 c.position=center+Vec{std::cos(latitude)*std::cos(longitude),std::sin(latitude),std::cos(latitude)*std::sin(longitude)}*r;
 return focusCamera(c,center);
}
struct ClickDrag {
 double distance=0;bool active=false,drag=false;
 void press(bool scene){active=scene;drag=false;distance=0;}
 bool move(double dx,double dy){if(!active)return false;distance+=std::hypot(dx,dy);if(distance>=5.)drag=true;return drag;}
 bool release(){bool click=active&&!drag;active=false;drag=false;return click;}
};
}
