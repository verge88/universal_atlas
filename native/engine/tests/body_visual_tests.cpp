#include "atlas/body_visual.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
int main(){try{
 auto b=bodyBounds({0,0,4},1,800,600);
 if(!b||b->x0>=400||b->x1<=400)throw std::runtime_error("centered globe");
 if(bodyBounds({0,0,-4},1,800,600))throw std::runtime_error("behind camera");
 if(!bodyBounds({3,0,4},1,800,600))throw std::runtime_error("limb intersects viewport");
 if(!bodyBounds({0,0,.5},1,800,600))throw std::runtime_error("near plane");
 if(std::abs(bodyFocusDistance(6371)*auKm*pcAu/6371-4)>1e-12)throw std::runtime_error("radius based focus");
 std::cout<<"Body visual tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
