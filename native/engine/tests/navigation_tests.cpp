#include "atlas/navigation.hpp"
#include <iostream>
#include <stdexcept>
using namespace ua;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){try{Camera c;c.position={0,0,4e-13};Vec center{};auto p=c.position;
 check(focusCamera(c,center)&&(c.position-p).length()==0&&c.forward().dot((center-p).unit())>.999999,"focus does not move");
 check(orbitCamera(c,center,120,40,0,1e-13)&&std::abs(c.position.length()-p.length())<1e-25,"orbit preserves distance");
 check(c.forward().dot((center-c.position).unit())>.999999,"orbit tracks target");
 orbitCamera(c,center,0,100000,1000,1e-13);check(c.position.length()>=.999999e-13&&std::abs(c.position.unit().y)<1.,"zoom floor and pole clamp");
 ClickDrag drag;drag.press(true);check(!drag.move(1,1)&&drag.release(),"click selects");drag.press(true);check(drag.move(8,0)&&!drag.release(),"drag does not select");drag.press(false);check(!drag.move(10,0)&&!drag.release(),"UI exclusion");
 std::cout<<"Navigation tests passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
