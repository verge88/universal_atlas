#include "atlas/minor.hpp"
#include <iostream>
using namespace ua;
int main(){MinorOrbit o{"id","fixture",Kind::asteroid,j2000,2,.25,0,0,0,0,1};if(std::abs(minorPosition(o,j2000).length()*pcAu-1.5)>1e-10)return 1;o.mean=180;if(std::abs(minorPosition(o,j2000).length()*pcAu-2.5)>1e-10)return 2;o.e=.999;o.mean=.01;if(!std::isfinite(minorPosition(o,j2000).length()))return 3;std::cout<<"Minor orbit tests passed\n";}
