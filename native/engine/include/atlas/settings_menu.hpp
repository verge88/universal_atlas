#pragma once
#include "atlas/settings.hpp"
namespace ua {
enum class MenuAction {none,apply,accept,cancel,quit};
class SettingsMenu {
 Settings draft_;
 int tab_{};
 public:
 void open(const Settings& current){draft_=current;tab_=0;}
 void tab(int t){tab_=t;}
 const Settings& draft()const{return draft_;}
 MenuAction draw(bool gaiaAvailable,double uiScale,double fontScale);
};
}
