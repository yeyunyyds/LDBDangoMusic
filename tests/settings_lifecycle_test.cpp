#include "lyrics_settings.hpp"
#include "render_lifecycle.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
void check(bool value){if(!value)throw std::runtime_error("Settings/lifecycle regression");}
int main(int argc,char**){using namespace dango;
 if(argc>1){auto list=nlohmann::json::array();for(int i=0;i<6;++i)list.push_back(encodeConfig(applyPreset(Config{},i)));std::cout<<list.dump();return 0;}
 Config c;c.port=12345;c.offset=350;c.demo=false;c.worldLyrics=true;c.translation=true;
 for(int i=0;i<6;++i){auto preset=applyPreset(c,i);check(preset.port==12345&&preset.offset==350&&preset.translation&&preset.worldLyrics&&preset.presetId==i);auto copy=decodeConfig(encodeConfig(preset));check(copy.textColor==preset.textColor&&copy.port==12345&&copy.lingerMs==1000&&copy.reanchorMs==0);}
 auto fontConfig=decodeConfig({{"lyricFont",{{"face","SimSun"},{"file","custom.OTF"},{"weight",700},{"italic",true}}}});check(fontConfig.lyricFont.face=="SimSun"&&fontConfig.lyricFont.file=="custom.OTF"&&fontConfig.lyricFont.weight==700&&fontConfig.lyricFont.italic);check(decodeConfig(encodeConfig(fontConfig)).lyricFont==fontConfig.lyricFont);check(applyPreset(fontConfig,2).lyricFont==fontConfig.lyricFont);fontConfig.lyricFont.spacing=7;check(decodeConfig(encodeConfig(fontConfig)).lyricFont==fontConfig.lyricFont);check(readLyricFont({{"spacing",999}}).spacing==24&&readLyricFont({{"spacing",-999}}).spacing==-8);check(decodeConfig(nlohmann::json::object()).lyricFont==LyricFont{});check(!validFontFile("../font.ttf")&&!validFontFile("C:\\font.ttf")&&!validFontFile("font.dll")&&validFontFile("test.TTC"));check(readLyricFont({{"weight",1000},{"file","../font.ttf"}}).weight==900&&readLyricFont({{"file","../font.ttf"}}).file.empty());
 auto defaults=decodeConfig(nlohmann::json::object());check(!defaults.cinematicKeepFreeCamera&&!defaults.cinematicEnabled&&defaults.cinematicMixedMask==31&&defaults.cinematicStyle==4&&Config{}.cinematicStyle==4&&decodeConfig({{"cinematicStyle",0}}).cinematicStyle==0);c.cinematicEnabled=true;c.cinematicMixedMask=5;auto cameraCopy=decodeConfig(encodeConfig(c));check(cameraCopy.cinematicEnabled&&cameraCopy.cinematicMixedMask==5);check(decodeConfig({{"cinematicMixedMask",-1}}).cinematicMixedMask==0);check(decodeConfig({{"cinematicMixedMask",100}}).cinematicMixedMask==31);c.cinematicKeepFreeCamera=true;check(decodeConfig(encodeConfig(c)).cinematicKeepFreeCamera);check(defaults.progressiveReveal&&defaults.reuseVisibleAnchor&&defaults.reuseDistanceFactor==3&&defaults.lineWidthScale==1&&!defaults.fallbackReveal);
 c.wallEnabled=true;c.wallAutomatic=false;c.wallLiveLyrics=false;c.wallFallback=false;c.wallSize=2;c.wallCapacity=8;c.wallLingerMs=8000;c.wallFadeMs=2000;c.wallRange=900;c.wallSpacing=220;
 auto wallCopy=decodeConfig(encodeConfig(c));check(wallCopy.wallEnabled&&!wallCopy.wallAutomatic&&!wallCopy.wallLiveLyrics&&!wallCopy.wallFallback&&wallCopy.wallSize==2&&wallCopy.wallCapacity==8&&wallCopy.wallLingerMs==8000&&wallCopy.wallFadeMs==2000&&wallCopy.wallRange==900&&wallCopy.wallSpacing==220);
 check(!defaults.wallEnabled&&defaults.wallAutomatic&&defaults.wallLiveLyrics&&defaults.wallFallback&&!defaults.wallBackdrop);
 check(!Config{}.wallBackdrop&&!decodeConfig(nlohmann::json::object()).wallBackdrop&&decodeConfig({{"wallBackdrop",true}}).wallBackdrop);
 auto boundedWall=decodeConfig({{"wallCapacity",100},{"wallRange",-1},{"wallSize",42},{"wallFadeMs",0}});check(boundedWall.wallCapacity==8&&boundedWall.wallRange==160&&boundedWall.wallSize==2&&boundedWall.wallFadeMs==0);
 c.reuseDistanceFactor=4.5f;check(decodeConfig(encodeConfig(c)).reuseDistanceFactor==4.5f&&applyPreset(c,3).reuseDistanceFactor==4.5f);check(decodeConfig({{"reuseDistanceFactor",-100}}).reuseDistanceFactor==1&&decodeConfig({{"reuseDistanceFactor",100}}).reuseDistanceFactor==10);
 c.progressiveReveal=false;c.reuseVisibleAnchor=false;c.lineWidthScale=3;c.fallbackReveal=true;auto restored=decodeConfig(encodeConfig(c));check(!restored.progressiveReveal&&!restored.reuseVisibleAnchor&&restored.lineWidthScale==3&&restored.fallbackReveal);
 check(decodeConfig({{"lineWidthScale",100}}).lineWidthScale==4);
 bool invalid=false;try{parseColor("#BADHEX");}catch(...){invalid=true;}check(invalid);check(colorText(parseColor("#12ABef"))=="#12ABEF");
 check(!needsReanchor(2.999,0,3000)&&needsReanchor(3,0,3000)&&!needsReanchor(4,0,0));

 check(adjustReanchor(0,3)==100&&adjustReanchor(100,2)==0&&adjustReanchor(299900,5)==300000);
 check(reanchorSeconds(0)=="0"&&reanchorSeconds(100)=="0.1"&&reanchorSeconds(1875)=="1.875"&&reanchorSeconds(300000)=="300");
 c.reanchorMs=123400;auto custom=decodeConfig(encodeConfig(c));check(custom.reanchorMs==123400&&decodeConfig({{"reanchorMs",999999}}).reanchorMs==300000);
 check(decodeConfig({{"transitionMs",0}}).transition==0);check(exitFrame(1000,1000,0).done);check(!exitFrame(999,1000,0).done);check(exitFrame(0,0,0).done);
 auto hold=exitFrame(999,1000,400);check(hold.alpha==1&&!hold.done);auto fade=exitFrame(1200,1000,400);check(std::abs(fade.alpha-.5f)<.001&&!fade.done);check(exitFrame(1400,1000,400).done);
 Config wallConfig;check(!wallConfig.wallReuse&&wallConfig.wallSurface==0&&!wallConfig.wallFloorFollow);
 wallConfig.wallFloorFollow=true;wallConfig.wallReuse=true;wallConfig.wallSurface=1;wallConfig.wallLayout.title.x=.2f;wallConfig.wallLayout.artist.y=.35f;wallConfig.wallLayout.lyrics.size=1.5f;wallConfig.wallLayout.lyrics.depth=2;
 auto layoutCopy=decodeConfig(encodeConfig(wallConfig));check(layoutCopy.wallFloorFollow&&layoutCopy.wallReuse&&layoutCopy.wallSurface==1&&wallLayoutJson(layoutCopy.wallLayout)==wallLayoutJson(wallConfig.wallLayout));
 check(wallLayoutJson(applyColorPreset(wallConfig,3).wallLayout)==wallLayoutJson(wallConfig.wallLayout));
 auto beforeTitle=wallPositionJson(wallConfig.wallLayout.title);adjustWallText(wallConfig.wallLayout,2,0,2);check(std::abs(wallConfig.wallLayout.lyrics.x-.51f)<.001f&&wallPositionJson(wallConfig.wallLayout.title)==beforeTitle);adjustWallText(wallConfig.wallLayout,2,0,4);check(std::abs(wallConfig.wallLayout.lyrics.x-.5f)<.001f);
 auto bounded=readWallLayout({{"lyrics",{{"x",-1},{"y",2},{"size",99},{"depth",-3}}}});check(bounded.lyrics.x==0&&bounded.lyrics.y==1&&bounded.lyrics.size==3&&bounded.lyrics.depth==.05f);
 bool badLayout=false;try{readWallLayout({{"lyrics",{{"x",std::numeric_limits<double>::infinity()}}}});}catch(...){badLayout=true;}check(badLayout);
 wall::Panel panel;check(wall::makePanel({100,0,0},{-1,0,0},120,40,1,panel));WallTextLayout defaultLayout;
 auto title=wallTextPanel(panel,defaultLayout.title);check(length(title.center-(panel.center+panel.up*(panel.height*.37f)+panel.normal*.05f))<.001f);
 auto lyrics=wallTextPanel(panel,defaultLayout.lyrics);check(length(lyrics.center-(panel.center-panel.up*(panel.height*.08f)+panel.normal*.1f))<.001f);
 std::cout<<"Passed: six presets preserve connection/sync, config roundtrip, RGB validation, one-second linger\n";
}
