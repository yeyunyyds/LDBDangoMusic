#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "font_catalog_win.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
using namespace dango;
int main(){
 static_assert(sizeof(void*)==4,"Use the x86 compiler");
 auto choices=fontcatalog::systemFonts();
 assert(!choices.empty()&&choices.size()<=512);
 for(const auto& c:choices)assert(!c.face.empty()&&c.file.empty());
 wchar_t windows[MAX_PATH]{};assert(GetWindowsDirectoryW(windows,MAX_PATH)>0);
 auto path=std::filesystem::path(windows)/L"Fonts"/L"arial.ttf";
 auto families=fontcatalog::fileFamilies(path);
 assert(!families.empty());
 auto dir=std::filesystem::temp_directory_path()/(L"DangoFontTest-"+std::to_wstring(GetCurrentProcessId()));
 std::filesystem::create_directories(dir);
 auto copy=dir/L"fixture.ttf";std::filesystem::copy_file(path,copy,std::filesystem::copy_options::overwrite_existing);
 {std::ofstream invalid(dir/L"invalid.ttf",std::ios::binary);invalid<<"not a font";}
 assert(fontcatalog::fileFamilies(dir/L"invalid.ttf").empty());
 auto privateChoices=fontcatalog::privateFonts(dir);
 assert(!privateChoices.empty());
 for(const auto& c:privateChoices)assert(c.file=="fixture.ttf"&&!c.face.empty());
 const auto native=copy.wstring();
 constexpr DWORD flags=FR_PRIVATE|FR_NOT_ENUM;
 assert(AddFontResourceExW(native.c_str(),flags,nullptr)>0);
 auto dc=CreateCompatibleDC(nullptr);assert(dc);
 auto font=CreateFontW(-32,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
 assert(font);
 auto previous=SelectObject(dc,font);assert(previous&&previous!=HGDI_ERROR);
 wchar_t actual[LF_FACESIZE]{};assert(GetTextFaceW(dc,LF_FACESIZE,actual)>0);
 assert(CompareStringOrdinal(actual,-1,L"Arial",-1,TRUE)==CSTR_EQUAL);
 SIZE size{};assert(GetTextExtentPoint32W(dc,L"Sample",6,&size)&&size.cx>0&&size.cy>0);
 SelectObject(dc,previous);assert(DeleteObject(font));assert(DeleteDC(dc));
 assert(RemoveFontResourceExW(native.c_str(),flags,nullptr));
 std::filesystem::remove_all(dir);
 std::cout<<"Passed: x86 GDI system enumeration, real SFNT names, invalid font rejection, private font load/measure/release\n";
}
