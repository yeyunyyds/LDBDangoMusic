#pragma once
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <vector>
#include <string>
#include <cwchar>
#include <cstdint>
#include "lyric_font_settings.hpp"
namespace dango::fontcatalog {
struct Choice {std::string face,file;};
inline std::string utf8(const wchar_t* p,int n){
 if(n<=0)return {};
 int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,p,n,nullptr,0,nullptr,nullptr);
 if(size<=0)return {};
 std::string out(size,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,p,n,out.data(),size,nullptr,nullptr);return out;
}
inline int CALLBACK enumerate(const LOGFONTW* font,const TEXTMETRICW*,DWORD,LPARAM data){
 auto& names=*reinterpret_cast<std::set<std::string>*>(data);
 if(font->lfFaceName[0]&&font->lfFaceName[0]!=L'@'){
  auto name=utf8(font->lfFaceName,int(std::wcslen(font->lfFaceName)));if(!name.empty())names.insert(name);
 }
 return names.size()<512;
}
inline std::vector<Choice> systemFonts(){
 std::set<std::string> names;HDC dc=CreateCompatibleDC(nullptr);
 if(dc){LOGFONTW query{};query.lfCharSet=DEFAULT_CHARSET;EnumFontFamiliesExW(dc,&query,enumerate,reinterpret_cast<LPARAM>(&names),0);DeleteDC(dc);}
 std::vector<Choice> result;for(const auto& name:names)result.push_back({name,{}});return result;
}
// Bounded SFNT/TTC name-table reader; discovery does not register fonts.
inline std::vector<std::string> fileFamilies(const std::filesystem::path& path){
 std::error_code ec;auto length=std::filesystem::file_size(path,ec);
 if(ec||length<12||length>64u*1024u*1024u)return {};
 std::ifstream in(path,std::ios::binary);if(!in)return {};
 auto read=[&](uint64_t offset,size_t n){
  std::vector<unsigned char> bytes;if(offset>length||n>length-offset||n>1024u*1024u)return bytes;
  bytes.resize(n);in.clear();in.seekg(std::streamoff(offset));if(!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(n)))bytes.clear();return bytes;
 };
 auto u16=[](const auto& b,size_t at){return unsigned(b[at])<<8|unsigned(b[at+1]);};
 auto u32=[](const auto& b,size_t at){return uint32_t(b[at])<<24|uint32_t(b[at+1])<<16|uint32_t(b[at+2])<<8|uint32_t(b[at+3]);};
 auto head=read(0,12);if(head.size()!=12)return {};
 std::vector<uint32_t> offsets{0};
 if(u32(head,0)==0x74746366u){
  auto count=u32(head,8);if(!count||count>64)return {};
  auto table=read(12,size_t(count)*4);if(table.size()!=size_t(count)*4)return {};
  offsets.clear();for(size_t i=0;i<count;++i)offsets.push_back(u32(table,i*4));
 }
 std::set<std::string> names;
 for(auto offset:offsets){
  auto header=read(offset,12);if(header.size()!=12)continue;
  auto tag=u32(header,0);if(tag!=0x00010000u&&tag!=0x4f54544fu&&tag!=0x74727565u)continue;
  auto count=u16(header,4);if(!count||count>256)continue;
  auto tables=read(uint64_t(offset)+12,size_t(count)*16);if(tables.size()!=size_t(count)*16)continue;
  for(size_t t=0;t<count;++t){
   size_t j=t*16;if(u32(tables,j)!=0x6e616d65u)continue;
   auto n=read(u32(tables,j+8),u32(tables,j+12));if(n.size()<6)break;
   size_t records=u16(n,2),start=u16(n,4);if(records>2048||6+records*12>n.size()||start>n.size()||start<6+records*12)break;
   for(size_t k=0;k<records&&names.size()<64;++k){
    size_t q=6+k*12;auto platform=u16(n,q),id=u16(n,q+6);
    size_t bytes=u16(n,q+8),pos=start+u16(n,q+10);
    if((platform!=0&&platform!=3)||id!=1||!bytes||bytes%2||bytes/2>=LF_FACESIZE||pos>n.size()||bytes>n.size()-pos)continue;
    std::wstring name;for(size_t z=0;z<bytes;z+=2)name.push_back(wchar_t(u16(n,pos+z)));
    if(name.front()==L'@'||name.find(L'\0')!=std::wstring::npos)continue;
    auto text=utf8(name.data(),int(name.size()));if(!text.empty())names.insert(text);
   }
   break;
  }
 }
 return {names.begin(),names.end()};
}
inline std::vector<Choice> privateFonts(const std::filesystem::path& dir){
 std::vector<Choice> result;std::error_code ec;
 std::filesystem::directory_iterator it(dir,ec),end;unsigned scanned=0;
 for(;!ec&&it!=end&&scanned<128&&result.size()<512;it.increment(ec),++scanned){
  auto file=it->path().filename().u8string();if(!validFontFile(file)||file.empty())continue;
  std::error_code status;if(!it->is_regular_file(status)||status)continue;
  for(auto& face:fileFamilies(it->path())){if(result.size()>=512)break;result.push_back({face,file});}
 }
 std::sort(result.begin(),result.end(),[](const Choice& a,const Choice& b){return a.file==b.file?a.face<b.face:a.file<b.file;});return result;
}
}
