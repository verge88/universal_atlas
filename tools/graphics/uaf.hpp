#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <cmath>
inline void writeUaf(const std::filesystem::path& path,std::uint32_t w,std::uint32_t h,const std::vector<float>& data){
 if(data.size()!=std::size_t(w)*h*4)throw std::runtime_error("invalid asset dimensions");
 for(float x:data)if(!std::isfinite(x))throw std::runtime_error("nonfinite graphics sample");
 if(path.has_parent_path())std::filesystem::create_directories(path.parent_path());
 std::ofstream out(path,std::ios::binary);
 out.write("UAF1",4);out.write(reinterpret_cast<const char*>(&w),4);out.write(reinterpret_cast<const char*>(&h),4);
 out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()*sizeof(float)));
 if(!out)throw std::runtime_error("asset write failed");
}
