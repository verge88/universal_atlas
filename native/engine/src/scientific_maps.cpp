#include "atlas/scientific_maps.hpp"
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace ua {
ScienceInstaller::ScienceInstaller(std::filesystem::path root,bool enabled):root_(std::move(root)),work_(root_/"science-cache"){
 if(root_.filename().empty()&&root_.has_relative_path())root_=root_.parent_path();
 work_=root_/"science-cache";
#ifdef _WIN32
 std::error_code ec;
 if(!enabled){status_="Automatic downloads disabled in safe/test mode. Start UniversalAtlas.exe normally.";return;}
 const char* required[]={"install_scientific_maps.ps1","install_scientific_maps.py","import_scientific_planet.py","build_surface_pages.py","scientific-planet-sources.json"};
 for(const auto* name:required){
  if(!std::filesystem::is_regular_file(root_/"science-tools"/name,ec)){
   status_=std::string("Missing science-tools/")+name+". Extract the complete Windows ZIP next to UniversalAtlas.exe.";
   return;
  }
 }
 enabled_=true;
 std::ifstream config(work_/"choice.txt");
 if(!(config>>choice_)||(choice_!=0&&choice_!=32768&&choice_!=65536))choice_=0;
 // A saved choice must not start network activity on application launch.
 prompt_=false;
 status_="Bundled maps ready; F8 for optional scientific maps";
#else
 (void)enabled;
 status_="Automatic scientific map installation is Windows-only; manual import is supported.";
#endif
}
ScienceInstaller::~ScienceInstaller(){closeProcess(true);}
bool ScienceInstaller::saveChoice(int value){
 std::error_code ec;std::filesystem::create_directories(work_,ec);
 if(ec)return false;
 std::ofstream out(work_/"choice.txt",std::ios::trunc);out<<value<<'\n';out.close();return bool(out);
}
void ScienceInstaller::choose(int width){
 if(!enabled_||(width!=0&&width!=32768&&width!=65536))return;
 if(!saveChoice(width)){status_="Cannot save map preference: check folder permissions";return;}
 closeProcess(true);choice_=width;prompt_=false;
 if(width)launch();else status_="Scientific maps paused; F8 to resume";
}
void ScienceInstaller::closeProcess(bool stop){
#ifdef _WIN32
 if(job_){if(stop)TerminateJobObject(static_cast<HANDLE>(job_),1);CloseHandle(static_cast<HANDLE>(job_));job_=nullptr;}
 if(stop&&process_)WaitForSingleObject(static_cast<HANDLE>(process_),2000);
 if(process_){CloseHandle(static_cast<HANDLE>(process_));process_=nullptr;}
#else
 (void)stop;
#endif
 running_=false;
}
void ScienceInstaller::launch(){
 if(!enabled_||choice_==0||running_)return;
 bool all=true;
 for(auto body:{"earth_daymap","mars","moon","mercury"})all&=scienceReady(root_/"data",body,choice_)||scienceReady(root_/"data",body,65536);
 if(all){status_="Scientific maps installed";return;}
#ifdef _WIN32
 std::error_code ec;std::filesystem::create_directories(work_,ec);
 if(ec){status_="Cannot create science-cache";return;}
 std::filesystem::remove(work_/"status.txt",ec);
 // Use the system PowerShell binary, no shell interpolation or arbitrary URL.
 wchar_t system[MAX_PATH];UINT n=GetSystemDirectoryW(system,MAX_PATH);
 if(!n||n>=MAX_PATH){status_="Windows system directory unavailable";return;}
 auto exe=std::filesystem::path(system)/L"WindowsPowerShell"/L"v1.0"/L"powershell.exe";
 auto script=root_/"science-tools"/"install_scientific_maps.ps1";
 auto quote=[](const std::wstring& value){return L"\""+value+L"\"";};
 std::wstring command=quote(exe.wstring())+L" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+quote(script.wstring())+L" -Root "+quote(root_.lexically_normal().wstring())+L" -Width "+std::to_wstring(choice_);
 SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
 HANDLE log=CreateFileW((work_/"install.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 HANDLE job=CreateJobObjectW(nullptr,nullptr);
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if(log==INVALID_HANDLE_VALUE||input==INVALID_HANDLE_VALUE||!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){
  if(log!=INVALID_HANDLE_VALUE)CloseHandle(log);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);if(job)CloseHandle(job);
  status_="Cannot initialize scientific installer process";return;
 }
 STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdInput=input;startup.hStdOutput=log;startup.hStdError=log;
 PROCESS_INFORMATION pi{};
 BOOL started=CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED|BELOW_NORMAL_PRIORITY_CLASS,nullptr,root_.c_str(),&startup,&pi);
 CloseHandle(log);CloseHandle(input);
 if(!started){CloseHandle(job);status_="Cannot launch scientific installer";return;}
 if(!AssignProcessToJobObject(job,pi.hProcess)){TerminateProcess(pi.hProcess,1);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job);status_="Cannot isolate installer process";return;}
 if(ResumeThread(pi.hThread)==DWORD(-1)){TerminateJobObject(job,1);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job);status_="Cannot start installer";return;}
 CloseHandle(pi.hThread);process_=pi.hProcess;job_=job;running_=true;
 status_="Starting scientific map installer";pollAt_=std::chrono::steady_clock::now()+std::chrono::seconds(1);
#endif
}
void ScienceInstaller::poll(){
 if(!running_)return;
 auto now=std::chrono::steady_clock::now();if(now<pollAt_)return;pollAt_=now+std::chrono::seconds(1);
 std::ifstream in(work_/"status.txt");std::string message;
 if(std::getline(in,message)&&!message.empty()){status_=message.substr(0,180);}
#ifdef _WIN32
 if(WaitForSingleObject(static_cast<HANDLE>(process_),0)==WAIT_OBJECT_0){
  DWORD code=1;GetExitCodeProcess(static_cast<HANDLE>(process_),&code);closeProcess(false);
  if(code==0)status_="Scientific maps installed";else status_="Install incomplete; F8 retry. See science-cache/install.log";
 }
#endif
}
}
