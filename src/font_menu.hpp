#pragma once
#include <string>
#include <initializer_list>
#include <cstddef>
#include <cstdint>
namespace dango::fontmenu {
inline bool page(uintptr_t id){return id>=5070&&id<=5079;}
inline bool groupPage(uintptr_t id){return id>=5073&&id<=5079;}
inline std::string lowerAscii(std::string name){for(auto& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return name;}
inline bool common(const std::string& face){
 auto key=lowerAscii(face);
 for(const char* name:{"microsoft yahei","microsoft yahei ui","simsun","simhei","kaiti","fangsong","arial","segoe ui","times new roman","calibri","consolas","yu gothic","meiryo","ms gothic","malgun gothic","noto sans cjk sc","noto serif cjk sc",u8"微软雅黑",u8"宋体",u8"黑体",u8"楷体",u8"仿宋"})if(key==name)return true;
 return false;
}
inline bool matches(uintptr_t id,const std::string& face){
 if(id==5079)return true;
 if(id==5073)return common(face);
 if(face.empty())return false;
 unsigned char c=static_cast<unsigned char>(lowerAscii(face)[0]);
 if(id==5074)return c>='a'&&c<='f';
 if(id==5075)return c>='g'&&c<='l';
 if(id==5076)return c>='m'&&c<='r';
 if(id==5077)return c>='s'&&c<='z';
 return id==5078&&!(c>='a'&&c<='z');
}
// Keep wire documents bounded even with long filenames, preserving UTF-8.
inline std::string shortLabel(const std::string& s,size_t limit=120){
 if(s.size()<=limit)return s;
 while(limit&&(static_cast<unsigned char>(s[limit])&0xc0)==0x80)--limit;
 return s.substr(0,limit)+"...";
}
}
