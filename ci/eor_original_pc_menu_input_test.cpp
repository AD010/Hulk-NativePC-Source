#include "../native_port/src/eor_original_committed_state.h"
#include "../native_port/src/launcher/native_input_map.h"
#include "../native_port/src/eor_original_pc_menu.h"
#include "../native_port/src/eor_native_menu_geometry.h"
#include "../native_port/src/eor_frontend_pointer_navigation.h"
#include "../native_port/src/launcher/native_menu_press_latch.h"
#include "../native_port/src/launcher/native_mouse_rearm.h"
#include "../native_port/src/eor_original_frontend_exit.h"
#include "../native_port/src/eor_original_notification.h"
#include "../native_port/src/native_resize_request.h"
#include "eor_pc_menu_row_text_test.h"
#include <cstdlib>
#include <source_location>
#include <cstdio>
#include <map>
#include <limits>
using namespace hulk::eor::ui;
static void Check(bool b,
    const std::source_location where=std::source_location::current()) {
  if(!b) {
    std::fprintf(stderr,"Menu input check failed at %s:%u\n",
                 where.file_name(),where.line());
    std::abort();
  }
}

static void CheckNativeUiPointerHitTesting(){
  using namespace hulk::eor::ui;
  const std::array<std::optional<UiRowAnchor>,5> visible{{
    UiRowAnchor{0.10f,0.40f,0.20f},
    std::nullopt,
    UiRowAnchor{0.10f,0.40f,0.40f},
    UiRowAnchor{0.10f,0.40f,0.60f},
    UiRowAnchor{0.10f,0.40f,0.80f}
  }};
  const auto regions=BuildVisibleFrontendHitRegions(visible);
  Check(regions.has_value());
  Check((*regions)[1].left==0.0f && (*regions)[1].right==0.0f);
  Check(HitNativeUiRows(*regions,{0.25f,0.20f})==0u);
  Check(HitNativeUiRows(*regions,{0.25f,0.30f})==2u);
  Check(HitNativeUiRows(*regions,{0.25f,0.40f})==2u);
  Check(HitNativeUiRows(*regions,{0.25f,0.50f})==3u);
  Check(HitNativeUiRows(*regions,{0.25f,0.60f})==3u);
  Check(HitNativeUiRows(*regions,{0.25f,0.71f})==4u);
  Check(HitNativeUiRows(*regions,{0.25f,0.80f})==4u);
  Check(!HitNativeUiRows(*regions,{0.25f,0.90f}));
  Check(!HitNativeUiRows(*regions,{0.40f,0.40f}));
  Check(!HitNativeUiRows(*regions,{std::numeric_limits<float>::quiet_NaN(),0.4f}));

  const std::array<std::optional<UiRowAnchor>,5> full{{
    UiRowAnchor{0.10f,0.40f,0.16f},
    UiRowAnchor{0.10f,0.40f,0.32f},
    UiRowAnchor{0.10f,0.40f,0.48f},
    UiRowAnchor{0.10f,0.40f,0.64f},
    UiRowAnchor{0.10f,0.40f,0.80f}
  }};
  const auto all=BuildVisibleFrontendHitRegions(full);
  Check(all.has_value());
  for(size_t i=0;i<all->size();++i) {
    const auto hit=HitNativeUiRows(*all,{0.25f,full[i]->center_y});
    Check(hit && *hit==i);
  }

  const std::array<UiRowAnchor,3> overlapping{{
    {0.10f,0.60f,0.25f},
    {0.30f,0.80f,0.25f},
    {0.10f,0.60f,0.75f}
  }};
  const auto ambiguous=BuildNativeUiHitRegions(overlapping);
  Check(!ambiguous);
  const std::array<UiRowAnchor,3> inverted{{
    {0.10f,0.60f,0.60f},
    {0.10f,0.60f,0.40f},
    {0.10f,0.60f,0.80f}
  }};
  Check(!BuildNativeUiHitRegions(inverted));
  const std::array<UiRowAnchor,3> clipped{{
    {0.10f,0.60f,0.20f},
    {-0.01f,0.60f,0.50f},
    {0.10f,0.60f,0.80f}
  }};
  Check(!BuildNativeUiHitRegions(clipped));

  const auto normalized=NormalizeNativeUiPointer(150.0,225.0,100.0,200.0,200.0,100.0);
  Check(normalized && std::abs(normalized->x-0.25f)<0.00001f &&
        std::abs(normalized->y-0.25f)<0.00001f);
  Check(!NormalizeNativeUiPointer(99.0,225.0,100.0,200.0,200.0,100.0));
  Check(!NormalizeNativeUiPointer(300.0,225.0,100.0,200.0,200.0,100.0));
  Check(!NormalizeNativeUiPointer(150.0,300.0,100.0,200.0,200.0,100.0));
  Check(!NormalizeNativeUiPointer(150.0,225.0,100.0,200.0,0.0,100.0));
  Check(!NormalizeNativeUiPointer(150.0,225.0,100.0,200.0,200.0,0.0));
}
// Synthetic identity fixture only: original code pins are not bypassed.
static void CheckNativeOwnerWitness(){
  std::map<uint32_t,uint8_t> memory;
  auto put=[&](uint32_t p,uint32_t v){
    for(unsigned i=0;i<4;++i)memory[p+i]=uint8_t(v>>(24u-8u*i));
  };
  auto read=[&](uint32_t p,void* out,size_t n){
    auto* b=static_cast<uint8_t*>(out);
    for(size_t i=0;i<n;++i){
      auto it=memory.find(p+uint32_t(i));
      if(it==memory.end())return false;
      b[i]=it->second;
    }
    return true;
  };
  constexpr uint32_t object=0x1000,resource=0x2000,definition=0x3000;
  put(object,0x82070000u);put(object+12,42);put(object+116,0x4000);
  put(object+124,resource);put(resource+8,definition);
  put(definition,0x8206A4D0u);put(definition+12,kMenuItemTemplate);
  const auto id=ReadOriginalWidget(object,read);Check(id.has_value());
  const auto witness=CaptureOriginalPcOwner(*id,read);Check(witness.has_value());
  Check(OriginalPcOwnerStillOwned(*witness,read));
  put(object+116,0x5000);Check(!OriginalPcOwnerStillOwned(*witness,read));
  put(object+116,0x4000);put(object,0x82070004u);
  Check(!OriginalPcOwnerStillOwned(*witness,read));
  put(object,0x82070000u);put(object+124,0x6000);
  put(0x6000+8,definition);Check(!OriginalPcOwnerStillOwned(*witness,read));
  put(object+124,resource);Check(OriginalPcOwnerStillOwned(*witness,read));
  memory.erase(object+12);Check(!OriginalPcOwnerStillOwned(*witness,read));
}
static void CheckNativeTextUpdate(){
  // Minimal retail UTF-16 object fixture. The owning page still performs
  // full ABI/ancestry verification before it calls the update helper.
  std::map<uint32_t,uint8_t> mem;
  auto put=[&](uint32_t p,uint32_t val){
    for(unsigned i=0;i<4;++i)mem[p+i]=uint8_t(val>>(24u-8u*i));
  };
  auto read=[&](uint32_t p,void* out,size_t n){
    auto* bytes=static_cast<uint8_t*>(out);
    for(size_t i=0;i<n;++i){
      auto it=mem.find(p+uint32_t(i));
      if(it==mem.end())return false;
      bytes[i]=it->second;
    }
    return true;
  };
  constexpr uint32_t object=0x1000,buf=0x2000;
  put(object,kOriginalPcTextVtable);put(object+496,buf|1u);
  put(buf,0x00410000u);
  unsigned writes=0;
  auto paint=[&](uint32_t obj,const std::vector<uint16_t>& value){
    ++writes;Check(obj==object);Check(value==std::vector<uint16_t>{66});
    put(buf,0x00420000u);return true;
  };
  Check(PaintOriginalPcTextIfChanged(object,{65},read,paint)&&writes==0);
  Check(PaintOriginalPcTextIfChanged(object,{66},read,paint)&&writes==1);
  Check(PaintOriginalPcTextIfChanged(object,{66},read,paint)&&writes==1);
  // If retail changes text independently, the next paint must repair it.
  put(buf,0x00410000u);
  Check(PaintOriginalPcTextIfChanged(object,{66},read,paint)&&writes==2);
}
static void CheckWidgetCallbackOwnership(){
  bool live=true;
  unsigned calls=0;
  auto owned=[&]{return live;};
  auto write=[&]{++calls;return true;};
  Check(WriteStillOwnedPcWidget(owned,write) && calls==1u);
  live=false;
  Check(!WriteStillOwnedPcWidget(owned,write) && calls==1u);
  live=true;
  auto replaces_owner=[&]{++calls;live=false;return true;};
  Check(!WriteStillOwnedPcWidget(owned,replaces_owner) && calls==2u);
  Check(!WriteStillOwnedPcWidget(owned,write) && calls==2u);
  live=true;
  Check(!WriteStillOwnedPcWidget(owned,[]{return false;}));
  Check(WriteStillOwnedPcWidget(owned,write) && calls==3u);
}
static void CheckNotificationOwnershipAndResponse(){
  // Model the actual copied USA request words and root identity. No
  // code pins are fabricated; this only exercises lifecycle decisions.
  std::map<uint32_t,uint8_t> mem;
  const auto put=[&](uint32_t p,uint32_t value){
    for(unsigned i=0;i<4u;++i)mem[p+i]=uint8_t(value>>(24u-8u*i));
  };
  auto read=[&](uint32_t p,void* out,size_t n){
    auto* bytes=static_cast<uint8_t*>(out);
    for(size_t i=0;i<n;++i){
      const auto it=mem.find(p+static_cast<uint32_t>(i));
      if(it==mem.end())return false;
      bytes[i]=it->second;
    }
    return true;
  };
  constexpr uint32_t object=0x1000u,resource=0x2000u,definition=0x3000u;
  put(kNotificationActive,object);
  put(object,kNotificationVtable);put(object+12u,WidgetSymbol("Notification_Box"));
  put(object+116u,0x4000u);put(object+124u,resource);
  put(resource+8u,definition);put(definition,0x8206A4D0u);
  put(definition+12u,kNotificationDefinition);
  const auto id=ReadOriginalWidget(object,read);Check(id.has_value());
  const auto root=CaptureOriginalPcOwner(*id,read);Check(root.has_value());
  OriginalNotificationOwner notification;
  notification.root=*root;
  Check(notification.MayDestroy(read) && !notification.RequestOwned(read));
  const auto request=OriginalNotificationRequest::DesktopExit();
  for(uint32_t i=0;i<6u;++i)put(object+kNotificationRequestOffset+i*4u,request.words[i]);
  notification.initialized=true;
  Check(notification.MayDestroy(read) && notification.RequestOwned(read));
  for(uint32_t i=0;i<6u;++i) {
    const auto address=object+kNotificationRequestOffset+i*4u;
    put(address,request.words[i]^1u);
    Check(notification.RootOwned(read) && !notification.MayDestroy(read));
    put(address,request.words[i]);
    Check(notification.MayDestroy(read));
    mem.erase(address);
    Check(!notification.MayDestroy(read));
    put(address,request.words[i]);
  }
  put(kNotificationActive,0u);Check(!notification.MayDestroy(read));
  put(kNotificationActive,object);Check(notification.MayDestroy(read));
  for(uint32_t result=0;result<4u;++result)
    for(unsigned flags=0;flags<8u;++flags)
      for(unsigned mode=0;mode<3u;++mode) {
        const OriginalNotificationReply reply{result,bool(flags&1u),bool(flags&2u),bool(flags&4u)};
        const auto issued=mode?std::optional<bool>{mode==1u}:std::nullopt;
        const bool ready=result<=1u && flags==1u;
        Check(OriginalNotificationResponseMatches(reply,issued)==
              (ready && (!mode || result==mode-1u)));
      }
}
int main(){
  CheckNativeUiPointerHitTesting();
  {
    FrontendPointerNavigation title;
    title.Request(3u,true,100u);
    Check(title.Poll(0u,100u).pulse==PointerPulse::Next);
    FrontendPointerNavigation settings;
    settings.Request(6u,7u,true,100u);
    auto poll=settings.Poll(0u,100u);
    Check(poll.owns && poll.pulse==PointerPulse::Next);
    poll=settings.Poll(6u,130u);
    Check(poll.owns && poll.pulse==PointerPulse::None);
    poll=settings.Poll(6u,260u);
    Check(poll.owns && poll.pulse==PointerPulse::Select);
    poll=settings.Poll(6u,270u);
    Check(poll.owns && poll.pulse==PointerPulse::None);
    settings.Request(4u,5u,false,400u);
    poll=settings.Poll(4u,400u);
    Check(!poll.owns && poll.pulse==PointerPulse::None);
    FrontendPointerNavigation one_row;
    one_row.Request(0u,1u,true,500u);
    poll=one_row.Poll(0u,500u);
    Check(poll.owns && poll.pulse==PointerPulse::Select);
  }
  {
    FrontendExitEdges mouse_edges;
    Check(mouse_edges.PollMenu(0u,true,hulk::input::MouseLeft)==hulk::input::MouseLeft);
    Check(mouse_edges.PollMenu(0u,true,0u)==0u);
  }
  {
    // Physical pointer clicks use the host UI queue independently of the
    // configurable primary-attack binding.
    hulk::input::MenuInputQueue pointer_clicks;
    pointer_clicks.Queue(hulk::input::MouseLeft,0u,false);
    const auto click=pointer_clicks.Take();
    Check(click.actions==hulk::input::MouseLeft && click.frontend==0u && !click.pause);
    Check(pointer_clicks.Take().actions==0u);
  }
  {
    // UI-owned left click is blocked from gameplay until the physical
    // release rearms the same button; pointer ownership rejects raw look.
    hulk::input::MouseRearm rearm;
    Check(!rearm.Accept(hulk::input::MouseLeft,true,false));
    Check(!rearm.Accept(hulk::input::MouseLeft,true,true));
    Check(!hulk::input::QueueGameplayPointerMotion(true,false,true));
    Check(hulk::input::QueueGameplayPointerMotion(true,false,false));
    Check(!rearm.Accept(hulk::input::MouseLeft,false,true));
    Check(rearm.Accept(hulk::input::MouseLeft,true,true));
  }
  TestNativePcRowText();
  CheckNotificationOwnershipAndResponse();
  {
    const std::array<uint16_t,4> exit_label{'E','x','i','t'};
    const std::array<uint16_t,6> selected_label{'>',' ','E','x','i','t'};
    const std::array<uint16_t,4> other{'B','a','c','k'};
    Check(OriginalExitTitleReusable(true,{}));
    Check(OriginalExitTitleReusable(false,exit_label));
    Check(OriginalExitTitleReusable(false,selected_label));
    Check(!OriginalExitTitleReusable(false,other));
    Check(!OriginalExitTitleReusable(false,{}));
    Check(!OriginalExitTitleReusable(false,std::span<const uint16_t>(exit_label).first(3)));
  }
  {
    using namespace hulk::eor::source_fields;
    for(unsigned i=0;i<65536;++i) {
      const auto state=kOriginalSinglePlayerFrontendState^i;
      Check(OriginalFrontendExitStateAllowed(state)==(i==0));
      Check(OriginalSettingsRecoveryStateAllowed(0xc6d19eaeu,state)==(state==0xc6d19eaeu));
      Check(OriginalSettingsRecoveryStateAllowed(std::nullopt,state));
    }
    Check(!OriginalFrontendExitStateAllowed(std::nullopt));
    Check(!OriginalFrontendExitStateAllowed(0x20792e8eu));
    Check(!OriginalFrontendExitStateAllowed(0xd21c2964u));
    Check(!OriginalSettingsRecoveryStateAllowed(0xc6d19eaeu,std::nullopt));
    Check(OriginalSettingsRecoveryStateAllowed(0xc6d19eaeu,0xc6d19eaeu));
    Check(OriginalSettingsRecoveryStateAllowed(std::nullopt,std::nullopt));
    // Pre-call state_r observations cannot replace a genuine StateEnter
    // or continually extend the same live speculative request.
    constexpr uint32_t state=0xc6d19eaeu;
    Check(OriginalSettingsRequestMayBeQueued(true,state,false,false,{}));
    Check(!OriginalSettingsRequestMayBeQueued(false,state,false,false,{}));
    Check(!OriginalSettingsRequestMayBeQueued(true,{},false,false,{}));
    Check(!OriginalSettingsRequestMayBeQueued(true,0u,false,false,{}));
    Check(!OriginalSettingsRequestMayBeQueued(true,state,true,false,{}));
    Check(!OriginalSettingsRequestMayBeQueued(true,state,false,true,{}));
    Check(!OriginalSettingsRequestMayBeQueued(true,state,false,true,state));
    Check(OriginalSettingsRequestMayBeQueued(true,state,false,true,state^1u));
    Check(OriginalSettingsRequestMayBeQueued(true,state,false,false,state));

  }
  {
    OriginalPcStorageMenu entry;
    unsigned paints=0;
    bool owned=true;
    auto stable=[&]{return owned;};
    auto paint=[&](const PcMenuVisual& v){++paints;Check(v.title==kPcEntryText);return true;};
    Check(entry.EnterOwned(1,2,paint,stable)&&entry.Owns(1,2)&&paints==1);
    auto page_paint=[](const PcMenuVisual&){return true;};
    Check(entry.VisibleRowCount()==0u);
    Check(entry.Handle(1,2,PcEvent::Select,true,page_paint,
      [](std::string_view){return std::string{"false"};},
      [](std::string_view,std::string_view){return hulk::options::PcMenuCommitResult{true,true};}));
    Check(entry.VisibleRowCount()==kPcSettingsCategories.size());
    Check(entry.VisibleCursor()==0u);
    Check(entry.Handle(1,2,PcEvent::Down,true,page_paint,
      [](std::string_view){return std::string{"false"};},
      [](std::string_view,std::string_view){return hulk::options::PcMenuCommitResult{true,true};}));
    Check(entry.VisibleCursor()==1u);
    Check(entry.Handle(1,2,PcEvent::Select,true,page_paint,
      [](std::string_view){return std::string{"false"};},
      [](std::string_view,std::string_view){return hulk::options::PcMenuCommitResult{true,true};}));
    Check(entry.VisibleRowCount()>0u && entry.VisibleRowCount()<=kNativePcPageRows);
    Check(entry.VisibleCursor()==0u);
    entry.Leave();
    owned=false;
    Check(!entry.EnterOwned(1,2,paint,stable)&&!entry.Owns(1,2)&&paints==1);
    owned=true;
    auto recycled=[&](const PcMenuVisual&){++paints;owned=false;return true;};
    Check(!entry.EnterOwned(1,2,recycled,stable)&&!entry.Owns(1,2)&&paints==2);
    owned=true;
    Check(entry.EnterOwned(1,2,paint,stable)&&entry.Owns(1,2)&&paints==3);
    Check(!entry.EnterOwned(1,2,[](const PcMenuVisual&){return false;},stable));
    Check(!entry.Owns(1,2));
  }
  CheckWidgetCallbackOwnership();
  CheckNativeOwnerWitness();
  CheckNativeTextUpdate();
  Check(ClassifyPcSettingsFocus(false,false)==PcSettingsFocus::Owned);
  Check(ClassifyPcSettingsFocus(true,false)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(std::nullopt,true)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(false,std::nullopt)==PcSettingsFocus::Unknown);
  Check(ClassifyPcSettingsFocus(std::nullopt,false)==PcSettingsFocus::Unknown);
  Check(ClassifyPcSettingsFocus(std::nullopt,std::nullopt)==PcSettingsFocus::Unknown);
  // An authenticated StorageOption has an optional row Hidden property.
  // Its exact Selector still has to be visible; never steal retail ESC
  // from an explicitly hidden row or an unreadable selector.
  Check(ClassifyPcSettingsFocus(std::nullopt,false,true)==PcSettingsFocus::Owned);
  Check(ClassifyPcSettingsFocus(false,false,true)==PcSettingsFocus::Owned);
  Check(ClassifyPcSettingsFocus(true,false,true)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(std::nullopt,true,true)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(false,true,true)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(true,true,true)==PcSettingsFocus::Lost);
  Check(ClassifyPcSettingsFocus(false,std::nullopt,true)==PcSettingsFocus::Unknown);
  Check(ClassifyPcSettingsFocus(std::nullopt,std::nullopt,true)==PcSettingsFocus::Unknown);
  Check(ClassifyPcSettingsFocus(true,std::nullopt,true)==PcSettingsFocus::Lost);
  // Actual #411 sequence: async held confirm can precede queued Win32
  // action. It must be neutral to the old storage menu until the message
  // arrives. Neither the unowned row nor a hidden selector is captured.
  for(bool expanded:{false,true})for(bool queued:{false,true})for(bool held:{false,true}) {
    Check(PcSettingsNeedsKeyInspection(expanded,queued,held)==(expanded||queued||held));
    for(auto focus:{PcSettingsFocus::Owned,PcSettingsFocus::Lost,PcSettingsFocus::Unknown})
      Check(PcSettingsConsumeIdleKeys(expanded,held,focus)==
            (focus==PcSettingsFocus::Owned && (expanded||held)));
  }
  for(size_t i=0;i<kNativePcPageRows;++i) {
    Check(OriginalPcVisualSlot(i,kSettingsDefinition)==i);
    Check(OriginalPcVisualSlot(OriginalPcVisualSlot(i,kFrontendSettingsDefinition),kFrontendSettingsDefinition)==i);
  }
  Check(OriginalPcVisualSlot(3,kFrontendSettingsDefinition)==4);
  Check(OriginalPcVisualSlot(4,kFrontendSettingsDefinition)==3);
  PcSettingsEscapeEdges escape;
  Check(!escape.Poll(true,true,false,false).consume);
  auto edge=escape.Poll(true,true,true,true);
  Check(edge.back && edge.consume);
  edge=escape.Poll(true,true,true,false);
  Check(!edge.back && edge.consume);
  Check(!escape.Poll(true,true,false,false).consume);
  edge=escape.Poll(true,true,false,true); // short tap between game polls
  Check(edge.back && edge.consume);
  Check(!escape.Poll(true,false,true,false).consume);
  edge=escape.Poll(true,true,true,false); // held during Alt+Tab
  Check(!edge.back && edge.consume);
  Check(!escape.Poll(true,true,false,false).consume);
  Check(escape.Poll(true,true,true,false).back);
  edge=escape.Poll(false,true,true,false); // closed last page, still held
  Check(!edge.back && edge.consume);
  Check(!escape.Poll(false,true,false,false).consume);
  // A neutral focused retail entry must arm the next PC page: the
  // user can press and release Escape before the first active poll.
  Check(!escape.Poll(false,true,false,false).consume);
  edge=escape.Poll(true,true,false,true);
  Check(edge.back && edge.consume);
  // Holding Escape before opening a page is not a new Back action.
  Check(!escape.Poll(false,true,true,false).consume);
  edge=escape.Poll(true,true,true,false);
  Check(!edge.back && edge.consume);
  Check(!escape.Poll(true,true,false,false).consume);
  Check(escape.Poll(true,true,false,true).back);
  // Two physical keydowns may be separated by a release that the guest
  // never sampled. The queued edge remains authoritative in either state.
  escape.Reset();
  edge=escape.Poll(true,true,false,true);
  Check(edge.back && edge.consume);
  Check(escape.Poll(true,true,true,true).back);
  Check(escape.Poll(true,true,true,true).back);
  Check(!escape.Poll(true,true,true,false).back);
  Check(escape.Poll(false,true,true,false).consume);
  Check(!escape.Poll(false,true,false,false).consume);
  using hulk::eor::ui::FrontendTitleSelect;
  using hulk::eor::ui::RouteFrontendTitleSelect;
  using hulk::eor::ui::FrontendExitMode;
  for(uint32_t held=0;held<128u;++held)for(uint32_t edges=0;edges<128u;++edges) {
    for(auto mode:{FrontendExitMode::Idle,FrontendExitMode::Selected,FrontendExitMode::Confirm}) {
      auto expected=FrontendTitleSelect::Unhandled;
      if(mode!=FrontendExitMode::Confirm && (held&8u) && !(edges&1u)) {
        expected=FrontendTitleSelect::Neutral;
        if(edges&8u)expected=mode==FrontendExitMode::Idle?
            FrontendTitleSelect::RetailSelect:FrontendTitleSelect::NativeExitSelect;
      }
      Check(RouteFrontendTitleSelect(mode,held,edges)==expected);
    }
  }
  hulk::eor::ui::FrontendExitEdges title_edges;
  Check(title_edges.Poll(0,true,true)==1u);
  Check(title_edges.Poll(1,true,true)==1u);
  Check(title_edges.Poll(1,true,false)==0u);
  Check(title_edges.Poll(1,false,false)==0u);
  Check(title_edges.Poll(1,true,false)==0u);
  // A complete physical menu tap between polls is not lost when the
  // original notification has disabled its title parent.
  title_edges.Reset();
  Check(title_edges.PollQueued(0,true,8u)==8u);
  Check(title_edges.PollQueued(0,true,4u)==4u);
  Check(title_edges.PollQueued(8u,true,0u)==8u);
  Check(title_edges.PollQueued(8u,true,0u)==0u);
  Check(title_edges.PollQueued(0,false,8u)==0u);
  Check(title_edges.PollQueued(8u,true,0u)==0u);
  // A replaced row is no longer ours to mutate. A failed write to a
  // surviving row must still keep restoration pending.
  static_assert(OriginalPcNativePageView::RestoreSlotComplete(false,false));
  static_assert(OriginalPcNativePageView::RestoreSlotComplete(false,true));
  static_assert(!OriginalPcNativePageView::RestoreSlotComplete(true,false));
  static_assert(OriginalPcNativePageView::RestoreSlotComplete(true,true));
  // Empty view has no live owner and requires no guest calls to restore.
  OriginalPcNativePageView empty_view;
  auto no_read=[](uint32_t,void*,size_t)->bool{std::abort();};
  auto no_paint=[](uint32_t,const std::vector<uint16_t>&)->bool{std::abort();};
  auto no_hide=[](uint32_t,bool)->bool{std::abort();};
  Check(!empty_view.OwnerStillLive(no_read));
  Check(empty_view.RestoreOwned(no_read,no_paint,no_hide));
  constexpr uint32_t owner=1,row=2;
  OriginalPcStorageMenu menu;
  bool reject=false,save_ok=false;
  unsigned saves=0,restores=0;
  auto paint=[&](const PcMenuVisual& v){
    if(!v.count){++restores;return true;}
    return !reject;
  };
  auto read=[](std::string_view key){return std::string(key=="display_mode"?"Windowed":"false");};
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
      std::string_view(r.key).starts_with("native_x_renderer_") ||
      std::string_view(r.key)=="fullscreen" || std::string_view(r.key)=="fullscreen_exclusive";
    Check(count==(hidden?0u:1u));
  }
  PcMenuVisual frame;
  auto capture=[&](const PcMenuVisual& v){frame=v;return true;};
  std::string written_key;
  unsigned writes=0;
  auto save=[&](std::string_view key,std::string_view){
    written_key=key;++writes;return PcMenuCommitResult{true,false};
  };
  auto event=[&](PcEvent e){
    return menu.Handle(owner,row,e,true,capture,read,save);
  };
  Check(menu.Enter(owner,row,capture));
  Check(event(PcEvent::Select)&&frame.count==5&&frame.rows[0]=="> Display");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Display ")&&writes==0);
  Check(frame.rows[0].find("Display Mode")!=std::string::npos);
  Check(frame.labels[0]=="> Display Mode" && frame.values[0]=="Windowed");
  Check(event(PcEvent::Increase)&&written_key=="display_mode"&&writes==1);
  Check(frame.rows[0].find("(restart)")!=std::string::npos);
  Check(menu.HasOpenPage());
  Check(menu.Escape(owner,row,capture) &&
        frame.rows[0]=="> Display" && writes==1);
  Check(event(PcEvent::Down)&&frame.rows[1]=="> Graphics");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Graphics ")&&writes==1);
  Check(event(PcEvent::Back));
  Check(event(PcEvent::Down)&&frame.rows[2]=="> Controls");
  Check(event(PcEvent::Down)&&frame.rows[3]=="> Audio");
  Check(event(PcEvent::Down)&&frame.rows[4]=="> Enhancements");
  Check(event(PcEvent::Select)&&frame.title.starts_with("Enhancements ")&&writes==1);
  Check(event(PcEvent::Back));
  Check(event(PcEvent::Down)&&frame.count==5&&frame.rows[0]=="> Display");
  Check(event(PcEvent::Up)&&frame.rows[4]=="> Enhancements");
  Check(menu.Escape(owner,row,capture)&&!menu.HasOpenPage()&&menu.Owns(owner,row));
  Check(writes==1);

  // A deferred setting can be applied by the retail engine while the
  // page is closed. Reconcile actual values on reopening, without
  // writing again or losing pending values on other pages.
  Check(menu.Enter(owner,row,capture));
  auto observed_fullscreen=[&](PcEvent e) {
    return menu.Handle(owner,row,e,true,capture,[](std::string_view key){
      return std::string(key=="display_mode"?"Borderless":"false");
    },save);
  };
  Check(observed_fullscreen(PcEvent::Select)&&observed_fullscreen(PcEvent::Select));
  Check(frame.rows[0].find("Display Mode = Borderless")!=std::string::npos &&
        frame.rows[0].find("(restart)")==std::string::npos && writes==1);
  // Edit a mixed mouse/keyboard action through the original Controls
  // page. Both alternates must survive forward/backward navigation.
  Check(menu.Enter(owner,row,capture));
  std::string attack="MouseLeft, F, Return";
  unsigned binding_writes=0;
  auto edit=[&](PcEvent e) {
    return menu.Handle(owner,row,e,true,capture,[&](std::string_view key) {
      return key=="hulk_bind_primary"?attack:std::string{};
    },[&](std::string_view key,std::string_view value) {
      Check(key=="hulk_bind_primary");
      ++binding_writes;attack=value;
      return hulk::options::PcMenuCommitResult{true,true};
    });
  };
  Check(edit(PcEvent::Select)&&edit(PcEvent::Down)&&edit(PcEvent::Down)&&edit(PcEvent::Select));
  for(const auto& option:hulk::options::kPcMenuRows) {
    if(!PcStorageRowOption(option,PcSettingsSection::Controls))continue;
    if(std::string_view(option.key)=="hulk_bind_primary")break;
    Check(edit(PcEvent::Down));
  }
  Check(binding_writes==0 && edit(PcEvent::Increase) && attack=="MouseRight,F,Enter");
  Check(edit(PcEvent::Decrease) && attack=="MouseLeft,F,Enter" && binding_writes==2);
  Check(hulk::options::ReplacePrimaryBinding("MouseLeft,F","F")=="F,MouseLeft");
  Check(hulk::options::ReplacePrimaryBinding("mouseleft,Unknown","MouseRight").empty());
  // The connected Windows display provider, including its failure, is
  // authoritative. Never fall back to guessed presets in that case.
  Check(menu.Enter(owner,row,capture));
  std::string applied_display="0x0";
  auto read_display=[&](std::string_view key){return key=="window_size"?applied_display:std::string("false");};
  std::string mode_written;unsigned mode_writes=0;
  hulk::display::NativeResizeRequest resize;
  hulk::display::NativeResizeRequest::Ticket ticket{};
  auto save_mode=[&](std::string_view key,std::string_view value){
    Check(key=="window_size");mode_written=value;++mode_writes;
    const auto size=hulk::display::ParseHostSize(value);
    Check(size.has_value());
    ticket=resize.Begin(size->width,size->height);
    return PcMenuCommitResult{true,false};
  };
  auto display_event=[&](PcEvent e,const std::function<std::string(std::string_view,bool)>& modes){
    return menu.Handle(owner,row,e,true,capture,read_display,save_mode,modes,
      [&](std::string_view value){
        const auto size=hulk::display::ParseHostSize(value);
        return size && resize.PendingSize(size->width,size->height);
      });
  };
  auto unavailable=[](std::string_view,bool){return std::string{};};
  Check(display_event(PcEvent::Select,unavailable));
  Check(display_event(PcEvent::Select,unavailable));
  Check(display_event(PcEvent::Down,unavailable));
  Check(display_event(PcEvent::Increase,unavailable)&&mode_writes==0);
  auto actual_mode=[](std::string_view,bool){return std::string("2560x1600");};
  Check(display_event(PcEvent::Increase,actual_mode)&&mode_writes==1&&mode_written=="2560x1600");
  Check(frame.rows[1].find("2560x1600 (applying)")!=std::string::npos);
  // A stale completion, including the same physical dimensions, cannot
  // acknowledge a newer window request.
  const auto old=ticket;
  ticket=resize.Begin(2560,1600);
  resize.Finish(old);
  Check(resize.Pending(ticket));
  resize.Finish(ticket);
  Check(display_event(PcEvent::Increase,unavailable)&&mode_writes==1);
  Check(frame.rows[1].find("2560x1600 (restart)")!=std::string::npos);
  const auto automatic=resize.Begin(0,0);
  Check(resize.Pending(automatic)&&resize.PendingSize(0,0));
  resize.Reset();
  Check(!resize.Pending(automatic)&&!resize.PendingSize(0,0));
  applied_display="2560x1600";
  Check(display_event(PcEvent::Down,unavailable)&&mode_writes==1);
  Check(frame.rows[1].find("2560x1600")!=std::string::npos &&
        frame.rows[1].find("(restart)")==std::string::npos);

  // No exit callback: no inaccessible sixth category or unsafe dispatch.
  Check(menu.Enter(owner,row,capture));
  auto no_exit=[&](PcEvent e){return menu.Handle(owner,row,e,true,capture,read,save);};
  Check(no_exit(PcEvent::Select)&&frame.count==5);
  Check(no_exit(PcEvent::Up)&&frame.rows[4]=="> Enhancements");
  Check(no_exit(PcEvent::Down)&&frame.rows[0]=="> Display");

  const auto* sensitivity=FindPcMenuRow("hulk_mouse_sensitivity");
  Check(sensitivity && PcStorageRowOption(*sensitivity,PcSettingsSection::Controls));
  Check(PcStorageNextValue(*sensitivity,"4.0",true)=="5.0");
  Check(PcStorageNextValue(*sensitivity,"4.5",false)=="4.0");
  Check(PcStorageNextValue(*sensitivity,"15.0",true)=="20.0");
  // Original audio settings can be changed to an arbitrary valid percent
  // by the retail menu, rather than only the NativePC 10-percent presets.
  for(auto key:{"hulk_original_music_volume","hulk_original_sfx_volume",
                "hulk_original_dialog_volume"}) {
    const auto* volume=FindPcMenuRow(key);
    Check(volume && PcStorageNextValue(*volume,"55",true)=="60");
    Check(PcStorageNextValue(*volume,"55",false)=="50");
    Check(PcStorageNextValue(*volume,"99",true)=="100");
    Check(PcStorageNextValue(*volume,"1",false)=="0");
    Check(PcStorageNextValue(*volume,"-1",true)=="0");
  }
  const auto* queue=FindPcMenuRow("audio_maxqframes");
  Check(queue && PcStorageNextValue(*queue,"20",true)=="32");
  Check(PcStorageNextValue(*queue,"20",false)=="16");
  const auto* fps=FindPcMenuRow("hulk_guest_swap_fps_cap");
  Check(fps && PcStorageNextValue(*fps,"50",true)=="60");
  Check(PcStorageNextValue(*fps,"50",false)=="30");
  Check(PcStorageNextValue(*fps,"240",true)=="0");
  Check(PcStorageNextValue(*FindPcMenuRow("fullscreen"),"1",true)=="false");
  const auto* subtitles=FindPcMenuRow("hulk_original_subtitles");
  Check(subtitles && PcStorageRowOption(*subtitles,PcSettingsSection::Display));
  Check(PcStorageDisplayValue(*subtitles,"-1")=="Game default");
  Check(PcStorageDisplayValue(*subtitles,"0")=="Off");
  Check(PcStorageDisplayValue(*subtitles,"1")=="On");
  const auto* fullscreen_mode=FindPcMenuRow("fullscreen_exclusive");
  Check(fullscreen_mode && !PcStorageRowOption(*fullscreen_mode,PcSettingsSection::Display));
  const auto* mode=FindPcMenuRow("display_mode");
  Check(mode && PcStorageRowOption(*mode,PcSettingsSection::Display));
  Check(PcStorageNextValue(*mode,"Windowed",true)=="Borderless");
  Check(PcStorageNextValue(*mode,"Borderless",true)=="Exclusive");
  Check(PcStorageNextValue(*mode,"Exclusive",true)=="Windowed");
  Check(PcStorageDisplayValue(*fullscreen_mode,"true")=="Exclusive");
  Check(PcStorageDisplayValue(*fullscreen_mode,"false")=="Borderless");
  Check(PcStorageDisplayValue(*FindPcMenuRow("fullscreen"),"true")=="On");
  Check(PcStorageDisplayValue(*FindPcMenuRow("vsync"),"false")=="Off");
  Check(PcStorageDisplayValue(*FindPcMenuRow("window_size"),"0x0")=="Desktop (automatic)");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_guest_swap_fps_cap"),"0")=="Unlimited");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_original_music_volume"),"-1")=="Game default");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_bind_primary"),"MouseLeft, F")=="LMB / F");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_city_far_plane"),"10000.000000")=="10000");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_city_lod_multiplier"),"5.000000")=="5");
  Check(PcStorageDisplayValue(*FindPcMenuRow("hulk_mouse_sensitivity"),"0.250000")=="0.25");
  Check(CompactPcDecimal("-0.0001000")=="-0.0001");
  Check(CompactPcDecimal("1.00001")=="1.00001");
  for(auto text:{"",".","-.0","1.","1.0.0","1.0e0","1x.000","nan","inf","2560x1600"})
    Check(CompactPcDecimal(text)==text);

  // Actual selector loss during the shortcut poll restores the
  // native entry but leaves a new Escape tap for retail input.
  Check(menu.Enter(owner,row,capture));
  Check(no_exit(PcEvent::Select)&&menu.HasOpenPage());
  const auto writes_before_focus_loss=writes;
  Check(!menu.ReleaseFocus(owner,row,capture));
  Check(menu.Owns(owner,row)&&!menu.HasOpenPage()&&frame.count==0&&
        frame.title=="PC Settings"&&writes==writes_before_focus_loss);
  Check(!menu.ReleaseFocus(owner,row,capture));
  // Failed restoration on focus loss must not invoke a retail action.
  Check(menu.Enter(owner,row,capture));
  Check(no_exit(PcEvent::Select));
  auto fail_restore=[](const PcMenuVisual&){return false;};
  Check(menu.Handle(owner,row,PcEvent::Down,false,fail_restore,read,save));
  Check(!menu.Owns(owner,row));

  // Host callback exceptions are consumed and invalidate the page.
  Check(menu.Enter(owner,row,capture));
  Check(no_exit(PcEvent::Select));
  auto bad_read=[](std::string_view)->std::string{throw 1;};
  Check(menu.Handle(owner,row,PcEvent::Select,true,capture,bad_read,save));
  Check(!menu.Owns(owner,row));

  // Every cycle through Settings categories is closed over the five
  // settings pages. Escape returns to the native entry, never to a quit
  // dialog, including after repeated page re-entry.
  Check(menu.Enter(owner,row,capture));
  Check(no_exit(PcEvent::Select));
  const auto before_navigation=writes;
  for(size_t i=0;i<100u;++i) {
    Check(no_exit(PcEvent::Down));
    Check(frame.count==kPcSettingsCategories.size());
    for(size_t j=0;j<frame.count;++j)
      Check(frame.rows[j].find("Exit")==std::string::npos);
  }
  Check(writes==before_navigation);
  Check(menu.Escape(owner,row,capture)&&!menu.HasOpenPage());
  Check(menu.Owns(owner,row));
}
