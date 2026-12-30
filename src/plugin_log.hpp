#pragma once
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <cstdlib>
#include <cstring>
#include <cstdint>
namespace dango::plugin_log {
enum Level:int {Debug=-1,Info=0,Warning=1,Error=2};
inline bool debugEnabled() noexcept {static const bool enabled=[](){const char* v=std::getenv("DANGO_LOG_LEVEL");return v&&std::strcmp(v,"debug")==0;}();return enabled;}
inline const char* label(int level) noexcept {return level<Info?"DEBUG":level==Info?"INFO":level==Warning?"WARNING":"ERROR";}
inline bool allowed(int level,bool debug) noexcept {return level>=Info||debug;}
class Sink {
 std::mutex mutex;
public:
 static constexpr uintmax_t limit=4u*1024u*1024u;
 // Serialize worker/render writers. Keep the original path and one prior log.
 // Use binary mode so the on-disk size matches the bounded record length.
 bool write(const std::filesystem::path& directory,int level,const char* message,uintmax_t cap=limit,bool debug=debugEnabled()) noexcept {
  if(!message||!allowed(level,debug))return false;
  try {
   std::lock_guard<std::mutex> lock(mutex);
   std::error_code ec;std::filesystem::create_directories(directory,ec);if(ec)return false;
   const auto path=directory/"L4D2DangoMusic.log",previous=directory/"L4D2DangoMusic.previous.log";
   std::string line="L4D2DangoMusic 1.2.3-rc1 [";line+=label(level);line+="] ";line+=message;line+='\n';
   if(line.size()>cap)return false;
   uintmax_t bytes=0;bool exists=std::filesystem::exists(path,ec);if(ec)return false;
   if(exists){bytes=std::filesystem::file_size(path,ec);if(ec)return false;}
   if(bytes>cap-line.size()){
    std::filesystem::remove(previous,ec);if(ec)return false;
    std::filesystem::rename(path,previous,ec);if(ec)return false;
   }
   std::ofstream file(path,std::ios::binary|std::ios::app);if(!file)return false;
   file.write(line.data(),static_cast<std::streamsize>(line.size()));file.flush();return bool(file);
  }catch(...){return false;}
 }
};
}
