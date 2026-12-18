#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <chrono>
namespace ua {
inline bool scienceBody(std::string_view name){return name=="earth_daymap"||name=="mars"||name=="moon"||name=="mercury";}
inline bool scienceReady(const std::filesystem::path& data,std::string_view body,int width){
 if(!scienceBody(body)||(width!=32768&&width!=65536))return false;
 auto pack=data/"scientific"/(std::string(body)+"-"+std::to_string(width));
 std::error_code ec;
 return std::filesystem::is_regular_file(pack/"ready.txt",ec)&&
        std::filesystem::is_regular_file(pack/"data"/"surface-pages"/body/"index.txt",ec)&&
        std::filesystem::is_regular_file(pack/"data"/"textures"/"ultra"/(std::string(body)+".jpg"),ec);
}
inline std::filesystem::path scienceData(const std::filesystem::path& base,std::string_view body){
 for(int width:{65536,32768})if(scienceReady(base,body,width))return base/"scientific"/(std::string(body)+"-"+std::to_string(width))/"data";
 return base;
}
class ScienceInstaller {
 std::filesystem::path root_,work_;
 bool enabled_{},prompt_{},running_{};
 int choice_{};
 std::string status_="Scientific maps not configured";
 std::chrono::steady_clock::time_point pollAt_{};
 void* process_{};void* job_{};
 void closeProcess(bool stop);
 bool saveChoice(int value);
 void launch();
 public:
 ScienceInstaller(std::filesystem::path root,bool enabled);
 ~ScienceInstaller();
 ScienceInstaller(const ScienceInstaller&)=delete;
 ScienceInstaller& operator=(const ScienceInstaller&)=delete;
 bool available()const{return enabled_;}
 bool prompt()const{return prompt_;}
 bool running()const{return running_;}
 int choice()const{return choice_;}
 const std::string& status()const{return status_;}
 void choose(int width);
 void poll();
};
}
