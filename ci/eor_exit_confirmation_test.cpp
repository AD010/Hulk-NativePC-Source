#include "../native_port/src/eor_exit_confirmation.h"
#include "../native_port/src/eor_frontend_exit_state.h"
#include <cassert>
using namespace hulk::eor::ui;
static void CheckFrontendExit(){
  static_assert(OriginalFrontendEvent(0xb519fdd6u)==FrontendEvent::Enter);
  static_assert(OriginalFrontendEvent(0xb138b5c5u)==FrontendEvent::Leave);
  static_assert(OriginalFrontendEvent(0x5bc5b62bu)==FrontendEvent::None); // PC-only QuitGame_z
  FrontendExitState s;
  assert(!s.Handle(FrontendEvent::Select,FrontendBoundary::None).consume);
  assert(s.Handle(FrontendEvent::Next,FrontendBoundary::Last).consume);
  assert(s.Mode()==FrontendExitMode::Selected);
  assert(s.Handle(FrontendEvent::Previous,FrontendBoundary::None).consume);
  assert(s.Mode()==FrontendExitMode::Idle);
  assert(s.Handle(FrontendEvent::Previous,FrontendBoundary::First).consume);
  assert(!s.Handle(FrontendEvent::Previous,FrontendBoundary::None).consume);
  assert(s.Mode()==FrontendExitMode::Idle);
  assert(s.Key(FrontendExitKey::Escape).consume&&!s.Yes());
  assert(!s.Key(FrontendExitKey::Select).close);
  assert(s.Mode()==FrontendExitMode::Idle);
  assert(!s.Key(FrontendExitKey::Yes).close);
  assert(s.Key(FrontendExitKey::Escape).consume);
  assert(s.Key(FrontendExitKey::Next).consume&&s.Yes());
  assert(s.Key(FrontendExitKey::Select).close);
  assert(s.Key(FrontendExitKey::Escape).consume);
  assert(s.Key(FrontendExitKey::Yes).close);
  assert(s.Key(FrontendExitKey::Escape).consume);
  assert(!s.Key(FrontendExitKey::No).close);
  assert(s.Key(FrontendExitKey::Escape).consume);
  assert(!s.Key(FrontendExitKey::Escape).close);
  assert(s.Mode()==FrontendExitMode::Idle);
  s.Key(FrontendExitKey::Escape);
  s.Handle(FrontendEvent::Leave,FrontendBoundary::None);
  assert(s.Mode()==FrontendExitMode::Idle&&!s.Key(FrontendExitKey::Yes).close);
  FrontendExitEdges e;
  assert(!e.Poll(1,true));assert(!e.Poll(0,true));
  assert(e.Poll(1,true)==1);assert(!e.Poll(1,true));
  assert(!e.Poll(1,false));assert(!e.Poll(1,true));
  assert(!e.Poll(0,true));assert(e.Poll(1,true)==1);
}
int main(){
  CheckFrontendExit();
  PcExitConfirmation c;
  assert(!c.Yes());
  assert(c.Handle(PcExitInput::Select)==PcExitResult::Cancel);
  assert(c.Handle(PcExitInput::Toggle)==PcExitResult::Stay && c.Yes());
  assert(c.Handle(PcExitInput::None)==PcExitResult::Stay && c.Yes());
  assert(c.Handle(PcExitInput::Select)==PcExitResult::Confirm);
  assert(c.Handle(PcExitInput::Back)==PcExitResult::Cancel);
  c.Reset();assert(!c.Yes());
  for(int n=0;n<10000;++n){c.Reset();for(int k=0;k<n%17;++k)c.Handle(PcExitInput::Toggle);assert(c.Yes()==bool((n%17)%2));assert(c.Handle(PcExitInput::Select)==(c.Yes()?PcExitResult::Confirm:PcExitResult::Cancel));}
}
