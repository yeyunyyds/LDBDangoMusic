#include "wall_panel.hpp"
#include "plugin_log.hpp"
#include <cassert>
#include <chrono>
#include <iterator>
using namespace dango;
int main(){
 GameCameraFrame f;f.active=1;f.epoch=3;f.width=1920;f.height=1200;f.tick=10;
 f.worldToView={0,-1,0,0,0,0,1,0,1,0,0,0,0,0,0,1};
 f.worldToClip={0,-.74f,0,0,0,0,1.18f,0,1.00001f,0,0,-7,1,0,0,0};
 CameraPose pose;assert(usableCamera(f,10,pose)&&cameraFrameFresh(f,10)&&!cameraFrameFresh(f,511));
 wall::Panel panel{{250,0,0},{-1,0,0},{0,-1,0},{0,0,1},50,20,3};
 std::array<wall::Vertex,4> a{},b{};
 for(int i=0;i<100;++i){panel.center.y=float(i-50);assert(wall::projectPanel(panel,f,1920,1200,a));assert(wall::projectPanel(panel,f,pose,1920,1200,b));for(int k=0;k<4;++k){assert(a[k].x==b[k].x&&a[k].y==b[k].y&&a[k].z==b[k].z&&a[k].rhw==b[k].rhw);}}
 panel.epoch++;assert(!wall::projectPanel(panel,f,pose,1920,1200,b));
 panel.epoch--;panel.normal={1,0,0};assert(!wall::projectPanel(panel,f,pose,1920,1200,b));
 auto dir=std::filesystem::temp_directory_path()/("dango-log-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 plugin_log::Sink sink;const auto active=dir/"L4D2DangoMusic.log",previous=dir/"L4D2DangoMusic.previous.log";
 assert(!sink.write(dir,plugin_log::Debug,"hidden",120,false));
 assert(sink.write(dir,plugin_log::Info,"first",120,false));assert(sink.write(dir,plugin_log::Warning,"second",120,false));assert(sink.write(dir,plugin_log::Error,"third",120,false));
 assert(std::filesystem::exists(previous)&&std::filesystem::file_size(active)<=120&&std::filesystem::file_size(previous)<=120);
 assert(sink.write(dir,plugin_log::Debug,"visible",120,true));
 std::ifstream in(active);std::string contents((std::istreambuf_iterator<char>(in)),{});assert(contents.find("[DEBUG] visible")!=std::string::npos);in.close();
 std::filesystem::remove_all(dir);
}
