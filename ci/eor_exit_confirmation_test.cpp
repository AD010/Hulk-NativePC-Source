#include "../native_port/src/eor_exit_confirmation.h"
#include "../native_port/src/launcher/native_menu_press_latch.h"
#include "../native_port/src/eor_original_input_poll.h"
#include "../native_port/src/eor_frontend_exit_state.h"
#include "../native_port/src/eor_original_notification.h"
#include "../native_port/src/eor_native_menu_geometry.h"
#include "../native_port/src/eor_frontend_pointer_navigation.h"
#include <cassert>
using namespace hulk::eor::ui;
static void CheckOriginalNotificationRequestAndReply(){
  constexpr uint32_t object=0x1000u;
  std::array<uint8_t,0x160> storage{};
  auto word=[&](uint32_t off,uint32_t value){
    for(unsigned i=0;i<4u;++i)storage[off+i]=uint8_t(value>>(24u-i*8u));
  };
  auto read=[&](uint32_t address,uint8_t* bytes,size_t size) {
    if(address<object || uint64_t(address-object)+size>storage.size())return false;
    std::copy_n(storage.data()+address-object,size,bytes);return true;
  };
  constexpr auto request=OriginalNotificationRequest::DesktopExit();
  static_assert(request.words==std::array<uint32_t,8>{0,1,0,0x6d795cc6u,0,0,0,0});
  for(uint32_t i=0;i<8;++i)word(kNotificationRequestOffset+i*4u,request.words[i]);
  assert(OriginalNotificationRequestMatches(object,request,read));
  // The native manager copies the links too, but they are not identity.
  word(kNotificationRequestOffset+24u,0x1234u);
  assert(OriginalNotificationRequestMatches(object,request,read));
  for(uint32_t i=0;i<6u;++i) {
    word(kNotificationRequestOffset+i*4u,request.words[i]^1u);
    assert(!OriginalNotificationRequestMatches(object,request,read));
    word(kNotificationRequestOffset+i*4u,request.words[i]);
  }
  for(uint32_t result=0;result<65536u;++result) {
    word(kNotificationResultOffset,result);
    for(unsigned flags=0;flags<8u;++flags) {
      storage[kNotificationFlagsOffset]=uint8_t(flags&1u);
      storage[kNotificationFlagsOffset+1]=uint8_t((flags>>1)&1u);
      storage[kNotificationFlagsOffset+2]=uint8_t((flags>>2)&1u);
      const auto reply=ReadOriginalNotificationReply(object,read);
      assert(reply && reply->result==result);
      assert(OriginalNotificationMayDeliver(*reply)==(result<=1u && flags==1u));
      assert(OriginalNotificationCommitted(*reply,0u)==(result==0u && flags==7u));
      assert(OriginalNotificationCommitted(*reply,1u)==(result==1u && flags==7u));
    }
  }
  storage[kNotificationFlagsOffset]=2u;
  assert(!ReadOriginalNotificationReply(object,read));
  assert(!ReadOriginalNotificationReply(0u,read));
  assert(!ReadOriginalNotificationReply(0xffffff00u,read));
}
static void CheckFrontendExit(){
  static_assert(static_cast<uint32_t>(OriginalPcQuitResult::Accept)==0u);
  static_assert(static_cast<uint32_t>(OriginalPcQuitResult::Cancel)==1u);
  static_assert(kOriginalPcQuitNotificationDefinition==0xadc7b280u);
  static_assert(kOriginalPcQuitTextId==0xf0c1b7aau);
  static_assert(kOriginalPcQuitTextGroup==0x6d795cc6u);
  for(uint32_t response=0;response<65536u;++response)
    assert(OriginalPcQuitCallbackRequestsExit(response)==(response==0u));
  assert(!OriginalPcQuitCallbackRequestsExit(0xffffffffu));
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
  assert(s.Key(FrontendExitKey::Previous).consume&&s.Yes());
  assert(s.Key(FrontendExitKey::Next).consume&&!s.Yes());
  assert(s.Key(FrontendExitKey::Previous).consume&&s.Yes());
  assert(s.Key(FrontendExitKey::Select).close);
  // Space / configured Confirm is direct UI_Notify Accept, not the
  // selected-row command. It succeeds even when [NO] is highlighted.
  for(uint32_t edges=0;edges<128u;++edges) {
    const auto expected=(edges&1u)?FrontendExitKey::Escape:
        (edges&4u)?FrontendExitKey::No:(edges&2u)?FrontendExitKey::Yes:
        (edges&8u)?FrontendExitKey::Select:(edges&16u)?FrontendExitKey::Previous:
        (edges&32u)?FrontendExitKey::Next:FrontendExitKey::None;
    assert(RouteFrontendNotificationKey(edges)==expected);
    for(uint32_t held=0;held<128u;++held)
      assert(FrontendReleaseBlocks(held,edges)==(held!=0u && edges==0u));
  }
  assert(s.Key(FrontendExitKey::Escape).consume&&!s.Yes());
  assert(s.Key(RouteFrontendNotificationKey(2u|8u)).close);
  assert(s.Key(FrontendExitKey::Escape).consume);
  assert(!s.Key(RouteFrontendNotificationKey(2u|4u)).close);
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
  // Fresh Win32 keydown is authoritative even on the first title poll.
  e.Reset();assert(e.Poll(0,true,true)==1u);assert(!e.Poll(0,true));
  assert(e.Poll(0,true,true)==1u);assert(!e.Poll(0,true));
  assert(e.Poll(0,true,true)==1u);assert(!e.Poll(0,true));
  // The same WM_KEYDOWN plus a held physical key is one event.
  assert(e.Poll(1,true,true)==1u);assert(!e.Poll(1,true));
  assert(!e.Poll(0,true));
  // A queued event sampled without focus is discarded; a fresh event
  // after Win32 focus restoration is not the old cleared queue entry.
  assert(!e.Poll(0,false,true));assert(!e.Poll(0,true));
  assert(e.Poll(0,true,true)==1u);assert(!e.Poll(0,true));
  assert(!e.Poll(0,false,true));assert(e.Poll(0,true,true)==1u);
  assert(!e.Poll(0,true));
  // Physical held keys alone never count as fresh focus/attachment edges.
  for(uint32_t held=1;held<128u;++held){
    e.Reset();assert(!e.Poll(held,true));assert(!e.Poll(held,true));
    assert(!e.Poll(held,false,true));assert(!e.Poll(held,true));
    assert(!e.Poll(0,true));assert(e.Poll(held,true)==held);
    assert(!e.Poll(held,true));
    e.Reset();assert(e.Poll(held,true,true)==1u);assert(!e.Poll(held,true));
    assert(e.Poll(held,true,true)==1u);assert(!e.Poll(held,true));
  }
}
static void CheckOriginalAnalogConsumerPin(){
  using hulk::eor::input_source::OriginalAnalogOnlyPoll;
  unsigned reads=0;
  const auto read=[&](uint32_t address,std::byte* out,size_t n) noexcept {
    ++reads;
    assert(address==0x82678e30u && n==0x210u);
    std::fill_n(out,n,std::byte{0});
    return true;
  };
  assert(!OriginalAnalogOnlyPoll(0x8265e3a8u,read) && !reads);
  assert(!OriginalAnalogOnlyPoll(0x826792a0u,read) && !reads);
  assert(!OriginalAnalogOnlyPoll(0x182678e58ull,read) && !reads);
  assert(!OriginalAnalogOnlyPoll(0x82678e58u,read) && reads==1u);
  hulk::input::MenuPressLatch queue;
  for(unsigned n=1;n<=128u;++n) {
    queue.Queue(n);
    // An analog-only poll leaves the pending button queue untouched.
    for(unsigned poll=0;poll<n;++poll)assert(queue.Peek()==n);
    assert(queue.Take()==n && queue.Take()==0);
  }
}
static void CheckPauseMessagePulses(){
  hulk::input::PauseKeyPulse p;
  // One actual message yields exactly one Start pulse, independent of
  // how long the physical key is held or delayed before the message.
  for(unsigned delay=0;delay<128;++delay) {
    p.Reset();
    for(unsigned tick=0;tick<delay;++tick)assert(!p.PollMessages(true,false));
    assert(p.PollMessages(true,true));
    for(unsigned tick=0;tick<delay+1;++tick)assert(!p.PollMessages(true,false));
    assert(p.PollMessages(true,true));
    assert(!p.PollMessages(true,true)); // neutral between close presses
    assert(p.PollMessages(true,false)); // queued second press
    assert(!p.PollMessages(false,true));
    assert(!p.PollMessages(true,false));
  }
}
static void CheckPcMenuMessageEdges(){
  FrontendExitEdges e;
  // Physical keyboard state is deliberately not an event source in this
  // mode: a later WM_KEYDOWN must not repeat an earlier async key sample.
  for(uint32_t bit=1u;bit<128u;bit<<=1) {
    e.Reset();
    assert(e.PollMenu(0,true,0)==0);
    assert(e.PollMenu(0,true,0)==0); // async key is already held
    assert(e.PollMenu(0,true,bit)==bit); // actual non-repeat message
    assert(e.PollMenu(0,true,0)==0);
    assert(e.PollMenu(0,true,bit)==bit); // another actual press
    assert(e.PollMenu(0,false,bit)==0);
    assert(e.PollMenu(0,true,0)==0);
    assert(e.PollMenu(bit,true,0)==bit); // mouse binding still has an edge
    assert(e.PollMenu(bit,true,0)==0);
  }
}
static void CheckNativeMenuGeometry(){
  const auto matrix=ExitTitleLocalMatrix();
  assert(AffineUiMatrix(matrix));
  assert(matrix[13]<-2.9f && matrix[13]>-3.0f);
  const UiMatrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  assert(MultiplyUiMatrices(matrix,identity)==matrix);
  const auto center=ProjectOriginalUiPoint(identity,identity,0,0);
  assert(center && center->x==0.5f && center->y==0.5f);
  auto shifted=identity;shifted[12]=0.5f;
  const auto point=ProjectOriginalUiPoint(shifted,identity,0,0);
  assert(point && point->x==0.75f);
  auto behind=identity;behind[15]=-1;
  assert(!ProjectOriginalUiPoint(identity,behind,0,0));
  const std::array<UiRowAnchor,5> rows{{
    {0.1f,0.4f,0.30f},{0.1f,0.4f,0.36f},{0.1f,0.4f,0.42f},
    {0.1f,0.4f,0.48f},{0.1f,0.4f,0.54f}
  }};
  auto regions=BuildNativeUiHitRegions(rows);
  assert(regions && HitNativeUiRows(*regions,{0.2f,0.54f})==4u);
  assert(!HitNativeUiRows(*regions,{0.7f,0.54f}));
  std::array<std::optional<UiRowAnchor>,5> visible{};
  for(size_t i=0;i<rows.size();++i)visible[i]=rows[i];
  assert(BuildVisibleFrontendHitRegions(visible).has_value());
  visible[1].reset();
  const auto offline=BuildVisibleFrontendHitRegions(visible);
  assert(offline);
  assert(!(*offline)[1].Contains({0.2f,0.36f}));
  assert(HitNativeUiRows(*offline,{0.2f,0.30f})==0u);
  assert(HitNativeUiRows(*offline,{0.2f,0.42f})==2u);
  assert(HitNativeUiRows(*offline,{0.2f,0.48f})==3u);
  assert(HitNativeUiRows(*offline,{0.2f,0.54f})==4u);
  for(size_t i:{0u,2u,3u,4u}) {
    auto missing=visible;missing[i].reset();
    assert(!BuildVisibleFrontendHitRegions(missing));
  }
  auto bad=rows;bad[3].center_y=bad[2].center_y;
  assert(!BuildNativeUiHitRegions(bad));
  const auto pointer=NormalizeNativeUiPointer(1280,800,0,80,2560,1440);
  assert(pointer && pointer->x==0.5f && pointer->y==0.5f);
  assert(!NormalizeNativeUiPointer(1280,40,0,80,2560,1440));
}
static void CheckPointerNavigation(){
  FrontendPointerNavigation n;
  n.Request(3,true,100);
  assert(n.Poll(0,100).pulse==PointerPulse::Next);
  assert(n.Poll(1,174).pulse==PointerPulse::Next);
  assert(n.Poll(1,175).pulse==PointerPulse::None);
  assert(n.Poll(1,255).pulse==PointerPulse::Next);
  assert(n.Poll(2,410).pulse==PointerPulse::Next);
  assert(n.Poll(3,565).pulse==PointerPulse::Select);
  assert(n.Poll(3,640).pulse==PointerPulse::None);
  assert(!n.Poll(3,720).owns);
  n.Request(0,false,800);
  assert(n.Poll(3,800).pulse==PointerPulse::Previous);
  assert(!n.Poll(3,1800).owns);
  n.Request(2,false,1900);
  assert(!n.Poll(2,1900).owns);
  n.Request(4,true,2000);
  assert(!n.Poll(2,2000).owns);
  // The original selector can advance within the 75 ms key pulse.
  // Acknowledge it immediately and release before sending Select.
  n.Request(2,true,2010);
  assert(n.Poll(1,2010).pulse==PointerPulse::Next);
  assert(n.Poll(2,2034).pulse==PointerPulse::None);
  assert(n.Poll(2,2060).pulse==PointerPulse::None);
  assert(n.Poll(2,2165).pulse==PointerPulse::Select);
  n.Reset();
  n.Request(1,false,2200);
  assert(n.Poll(2,2200).pulse==PointerPulse::Previous);
  assert(n.Poll(0,2224).pulse==PointerPulse::None);
  assert(n.Poll(0,2355).pulse==PointerPulse::Next);
  n.Reset();
  n.Request(2,true,2400);n.Reset();
  assert(!n.Poll(2,2401).owns);
  FrontendExitState s;
  assert(s.HoverExit(true));assert(!s.HoverExit(true));
  assert(s.HoverExit(false));
  assert(s.HoverExit(true));assert(s.Key(FrontendExitKey::Select).consume);
  assert(s.Mode()==FrontendExitMode::Confirm);
  assert(!s.HoverExit(false));assert(!s.Key(FrontendExitKey::No).close);
}
int main(){
  CheckOriginalNotificationRequestAndReply();
  CheckPointerNavigation();
  CheckFrontendExit();
  CheckPcMenuMessageEdges();
  CheckPauseMessagePulses();
  CheckOriginalAnalogConsumerPin();
  CheckNativeMenuGeometry();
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
