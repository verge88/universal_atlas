#pragma once
#include "atlas/core.hpp"
#include <array>
#include <algorithm>
namespace ua {
enum class InfoTab {overview,physical,orbit,system,source,count};
enum class InfoOrigin {catalog,model,derived,reference,unavailable};
struct InfoRow {std::string label,value;InfoOrigin origin=InfoOrigin::catalog;int target=-1;};
struct ObjectInfo {
 std::string title,id,source,type;
 bool synthetic=false,landable=false;
 std::array<std::vector<InfoRow>,std::size_t(InfoTab::count)> pages;
 std::vector<InfoRow>& page(InfoTab t){return pages[std::size_t(t)];}
 const std::vector<InfoRow>& page(InfoTab t)const{return pages[std::size_t(t)];}
};
const char* infoOriginName(InfoOrigin o);
std::string infoNumber(double value,int precision=4);
std::string infoDistance(double pc);
std::string infoType(const Object& o);
ObjectInfo catalogObjectInfo(const Object& o,std::optional<double> observerDistancePc={});
ObjectInfo solarObjectInfo(int body,double jd,std::optional<double> observerDistancePc={});
struct InfoRect {int x{},y{},w{},h{};bool contains(double px,double py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}};
inline InfoRect inspectorRect(int width,int height,bool expanded){
 int w=std::max(1,std::min(640,width-180)),h=expanded?std::min(370,std::max(210,height*52/100)):70;
 return {12,std::max(8,height-24-h),w,h};
}
}
