#pragma once
#include "json.hpp"
#include <algorithm>
#include <string>
#include <cstdint>
namespace dango {
struct LyricFont {
 std::string face="Microsoft YaHei",file;
 int weight=400,spacing=0;
 bool italic=false;
 bool operator==(const LyricFont& other)const{return face==other.face&&file==other.file&&weight==other.weight&&spacing==other.spacing&&italic==other.italic;}
 bool operator!=(const LyricFont& other)const{return !(*this==other);}
};
inline bool validFontFile(const std::string& name){
 if(name.empty())return true;
 if(name.size()>240||name.find_first_of("\\/:*?\"<>|")!=std::string::npos||name.front()=='.'||name.back()=='.'||name.back()==' ')return false;
 for(unsigned char c:name)if(c<32||c==127)return false;
 auto dot=name.rfind('.');if(dot==std::string::npos)return false;
 auto ext=name.substr(dot);for(auto& c:ext)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
 return ext==".ttf"||ext==".otf"||ext==".ttc";
}
inline LyricFont readLyricFont(const nlohmann::json& j){
 LyricFont f;if(!j.is_object())return f;
 if(j.contains("face")&&j["face"].is_string()){
  auto face=j["face"].get<std::string>();
  if(!face.empty()&&face.size()<=124&&face.find('\0')==std::string::npos)f.face=face;
 }
 if(j.contains("file")&&j["file"].is_string()){
  auto file=j["file"].get<std::string>();if(validFontFile(file))f.file=file;
 }
 if(j.contains("weight")&&j["weight"].is_number_integer())f.weight=int(std::clamp(j["weight"].get<int64_t>(),int64_t(100),int64_t(900)));
 if(j.contains("spacing")&&j["spacing"].is_number_integer())f.spacing=int(std::clamp(j["spacing"].get<int64_t>(),int64_t(-8),int64_t(24)));
 if(j.contains("italic")&&j["italic"].is_boolean())f.italic=j["italic"].get<bool>();
 return f;
}
inline nlohmann::json lyricFontJson(const LyricFont& f){return {{"face",f.face},{"file",f.file},{"weight",f.weight},{"italic",f.italic},{"spacing",f.spacing}};}
}
