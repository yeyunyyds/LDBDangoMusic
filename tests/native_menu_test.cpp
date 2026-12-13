#include "native_menu_model.hpp"
#include "hud_menu_policy.hpp"
#include <iostream>
#include <stdexcept>
using namespace dango::hud;
void check(bool v){if(!v)throw std::runtime_error("Native menu regression");}
int main(){
 auto doc=document(R"kv("歌词菜单" { "翻译：关" { "callback" "0x1234" "user_data" "0x2" } "路径 \\ 和 \"引号\"" { "user_data" "0x0" } })kv");
 check(doc.title==u8"歌词菜单"&&doc.rows.size()==2&&doc.rows[0].action==2&&doc.rows[1].action==0);
 check(doc.rows[1].label==u8"路径 \\ 和 \"引号\"");
 check(document("invalid").rows.empty());check(document(R"("x" {"y" {"user_data" "0xNO"}})").rows.empty());
 // Rebuild current state, including parents on Back; no cached labels survive.
 MenuStack menu;menu.enter(20);bool translation=false;
 auto build=[&](){return document(std::string("\"Display\" {\"Translation: ")+(translation?"on":"off")+"\" {\"user_data\" \"0x2\"}}");};
 for(int i=0;i<100;++i){auto current=build();check(menu.select(current,1)==2);translation=!translation;check(build().rows[0].label==(translation?"Translation: on":"Translation: off"));check(menu.frames.size()==2);}
 menu.enter(34);menu.current().sheet=2;menu.back();check(menu.current().page==20&&build().rows[0].label=="Translation: off");
 menu.enter(27);check(menu.current().page==5060);menu.back();check(menu.current().page==20);menu.back();check(!menu.back());
 Document many;for(unsigned i=1;i<=23;++i)many.rows.push_back({std::to_string(i),i});
 menu.reset();menu.next(many.rows.size());check(menu.select(many,1)==10&&menu.select(many,9)==18);menu.next(23);menu.next(23);menu.next(23);check(menu.select(many,1)==19&&menu.select(many,6)==0);menu.clamp(2);check(menu.current().sheet==0);menu.previous();check(menu.current().sheet==0);
 // Read-only lines remain visible but never consume a digit or a page slot.
 Document annotated;for(unsigned i=1;i<=10;++i){annotated.rows.push_back({std::to_string(i),i});annotated.rows.push_back({"note",0});}
 menu.reset();check(pageRanges(annotated).size()==2);check(menu.visible(annotated).size()==18);
 for(unsigned i=1;i<=9;++i)check(menu.select(annotated,i)==i);
 menu.next(annotated);check(menu.visible(annotated).size()==2&&menu.select(annotated,1)==10&&menu.select(annotated,2)==0);
 annotated.pinned=2;menu.reset();check(menu.select(annotated,1)==1&&menu.select(annotated,9)==9);menu.next(annotated);check(menu.select(annotated,1)==1&&menu.select(annotated,2)==10);
 Document mixed;mixed.rows={{"first",1},{"explanation",0},{"disabled",0,true},{"third",3}};menu.reset();check(menu.select(mixed,1)==1&&menu.select(mixed,2)==0&&menu.select(mixed,3)==3);auto wireMixed=document(R"kv("Title" { "Disabled" { "user_data" "0" "reserved" "1" } "Note" { "user_data" "0" } "Action" { "user_data" "3" } })kv");check(wireMixed.rows.size()==3&&wireMixed.rows[0].numbered()&&!wireMixed.rows[1].numbered()&&menu.select(wireMixed,2)==3);
 Document notes;notes.rows={{"status",0},{"hint",0}};menu.reset();check(pageRanges(notes).size()==1&&menu.select(notes,1)==0);
 // The key that selected the L4N entry must be released; holding a key is one
 // operation, and focus loss also requires a fresh release before accepting keys.
 KeyGate gate;KeyGate::Keys keys{};keys[1]=true;check(!gate.update(keys,true)[1]);keys.fill(false);gate.update(keys,true);keys[1]=true;check(gate.update(keys,true)[1]);check(!gate.update(keys,true)[1]);gate.update(keys,false);check(!gate.update(keys,true)[1]);keys.fill(false);gate.update(keys,true);keys[1]=true;check(gate.update(keys,true)[1]);
 KeyGate scrollGate;KeyGate::Keys sc{};sc[15]=true;check(!scrollGate.update(sc,true)[15]);sc.fill(false);scrollGate.update(sc,true);sc[15]=true;check(scrollGate.update(sc,true)[15]);check(!scrollGate.update(sc,true)[15]);
 std::cout<<"Passed: live labels, bounded navigation, fresh Back, 1..9 lyric position pagination, disabled rows, key release/repeat/focus gating\n";
}
