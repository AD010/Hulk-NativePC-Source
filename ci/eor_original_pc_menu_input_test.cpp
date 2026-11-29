#include "../native_port/src/eor_original_pc_menu.h"
#include <cstdlib>
using namespace hulk::eor::ui;
static void Check(bool b){if(!b)std::abort();}
int main(){
  constexpr uint32_t owner=1,row=2;
  OriginalPcStorageMenu menu;
  bool reject=false,save_ok=false;
  unsigned saves=0,restores=0;
  auto paint=[&](const PcMenuVisual& v){
    if(!v.count){++restores;return true;}
    return !reject;
  };
  auto read=[](std::string_view){return std::string("false");};
  auto commit=[&](std::string_view,std::string_view){
    ++saves;return hulk::options::PcMenuCommitResult{save_ok,save_ok};
  };
  auto send=[&](PcEvent e,bool focused=true){return menu.Handle(owner,row,e,focused,paint,read,commit);};
  Check(menu.Enter(owner,row,paint));
  Check(!send(PcEvent::Down,false)); // unrelated original input passes through
  reject=true;
  Check(send(PcEvent::Select)&&!menu.Owns(owner,row)&&restores==2&&saves==0);
  Check(!send(PcEvent::Select)); // stale session cannot consume next input
  reject=false;Check(menu.Enter(owner,row,paint));
  Check(send(PcEvent::Select));Check(send(PcEvent::Select));Check(saves==0);
  reject=true;
  Check(send(PcEvent::Increase)&&saves==1&&!menu.Owns(owner,row));
  reject=false;Check(menu.Enter(owner,row,paint));
  Check(send(PcEvent::Select));Check(send(PcEvent::Select));
  save_ok=true;reject=true;
  Check(send(PcEvent::Select)&&saves==2&&!menu.Owns(owner,row));
  reject=false;Check(menu.Enter(owner,row,paint));
  Check(send(PcEvent::Select));reject=true;
  Check(send(PcEvent::Down)&&!menu.Owns(owner,row));

  // Native page separation: every previously exposed option remains
  // reachable exactly once, while compatibility/developer rows stay hidden.
  using namespace hulk::options;
  for(const auto& r:kPcMenuRows) {
    unsigned count=0;
    for(const auto& category:kPcSettingsCategories)
      if(PcStorageRowOption(r,category.section))++count;
    const bool hidden=r.section==PcMenuSection::Developer ||
      r.kind==PcMenuRowKind::Exit ||
      std::string_view(r.key).starts_with("native_x_renderer_");
    Check(count==(hidden?0u:1u));
  }
  PcMenuVisual frame;
  auto capture=[&](const PcMenuVisual& v){frame=v;return true;};
  std::string written_key;
  unsigned writes=0,exits=0;
  auto save=[&](std::string_view key,std::string_view){
    written_key=key;++writes;return PcMenuCommitResult{true,false};
  };
  auto event=[&](PcEvent e){
    return menu.Handle(owner,row,e,true,capture,read,save,[&](){++exits;return true;});
  };
  Check(menu.Enter(owner,row,capture));
  Check(event(PcEvent::Select)&&frame.count==6&&frame.rows[0]=="> Display");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Display ")&&writes==0);
  Check(frame.rows[0].find("Fullscreen")!=std::string::npos);
  Check(event(PcEvent::Increase)&&written_key=="fullscreen"&&writes==1);
  Check(frame.rows[0].find("(restart)")!=std::string::npos);
  Check(event(PcEvent::Back)&&frame.rows[0]=="> Display");
  Check(event(PcEvent::Down)&&frame.rows[1]=="> Graphics");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Graphics ")&&writes==1);
  Check(event(PcEvent::Back));
  Check(event(PcEvent::Down)&&frame.rows[2]=="> Controls");
  Check(event(PcEvent::Down)&&frame.rows[3]=="> Audio");
  Check(event(PcEvent::Down)&&frame.rows[4]=="> Enhancements");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Enhancements ")&&writes==1);
  Check(event(PcEvent::Back));
  Check(event(PcEvent::Down)&&frame.rows[5]=="> Exit to Windows");
  Check(event(PcEvent::Select)&&frame.title=="Exit to Windows?"&&exits==0);
  Check(event(PcEvent::Select)&&exits==0); // default No
  Check(event(PcEvent::Select)&&frame.title=="Exit to Windows?");
  Check(event(PcEvent::Down)&&event(PcEvent::Select)&&exits==1);
  Check(!menu.Owns(owner,row));

  // No exit callback: no inaccessible sixth category or unsafe dispatch.
  Check(menu.Enter(owner,row,capture));
  auto no_exit=[&](PcEvent e){return menu.Handle(owner,row,e,true,capture,read,save);};
  Check(no_exit(PcEvent::Select)&&frame.count==5);
  Check(no_exit(PcEvent::Up)&&frame.rows[4]=="> Enhancements");
  Check(no_exit(PcEvent::Down)&&frame.rows[0]=="> Display");
}
