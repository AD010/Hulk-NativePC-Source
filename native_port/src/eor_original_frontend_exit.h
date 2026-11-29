#pragma once
#include "eor_original_pc_menu.h"
#include "eor_frontend_exit_state.h"

namespace hulk::eor::ui {
inline constexpr uint32_t kFrontendMenuDefinition=WidgetSymbol("UIWidget_FrontendMenu");
inline constexpr uint32_t kFrontendChoiceDefinition=WidgetSymbol("UIWidget_Frontend_ChoiceBox");
static_assert(kFrontendMenuDefinition==0x4fb38334u);
template<class Read>
bool IsOriginalFrontendMenu(uint32_t root,Read& read,bool require_enabled=true) {
  const auto id=ReadOriginalWidget(root,read);
  if(!id || id->definition!=kFrontendMenuDefinition)return false;
  const auto flags=WidgetWord(root,16,read);
  if(!flags || (require_enabled && (*flags&0x20000000u)))return false;
  const auto resource=WidgetWord(root,124,read);
  const auto def=resource?WidgetWord(*resource,8,read):std::nullopt;
  const auto tag=def?WidgetWord(*def,4,read):std::nullopt;
  if(!tag || !*tag)return false;
  uint32_t name=*tag;
  if(!(name&2u)) {
    if(name&1u)name&=~1u;
    else {const auto ptr=WidgetWord(name,0,read);if(!ptr)return false;name=*ptr;}
  }
  constexpr std::string_view expected="uiwidget_frontendmenu";
  std::array<uint8_t,expected.size()+1> bytes{};
  if(!name || uint64_t(name)+expected.size()>UINT32_MAX ||
     !read(name,bytes.data(),bytes.size()) || bytes.back())return false;
  for(size_t i=0;i<expected.size();++i) {
    auto c=bytes[i];if(c>='A' && c<='Z')c=uint8_t(c+32u);
    if(c!=uint8_t(expected[i]))return false;
  }
  return true;
}
template<class Read>
FrontendEvent CaptureOriginalFrontendEvent(uint32_t root,uint32_t context,Read& read) {
  const auto symbol=WidgetWord(context,0,read);
  if(!symbol || !WidgetWord(context,20,read))return FrontendEvent::None;
  const auto event=OriginalFrontendEvent(*symbol);
  if(event==FrontendEvent::None ||
     !IsOriginalFrontendMenu(root,read,event!=FrontendEvent::Leave) ||
     !VerifySettingsEventAbi(read))return FrontendEvent::None;
  return event;
}
// Use the actual authored EoR text widgets and restore them on state exit.
// No host overlay, guessed rectangles, or new guest widget allocation.
class OriginalFrontendExitView {
 public:
  uint32_t Owner() const noexcept {return root_.id.object;}
  void Discard() noexcept {root_={};back_={};accept_={};}
  template<class Read>
  bool Owned(Read& read,bool enabled=true) const {
    return Owner() && IsOriginalFrontendMenu(Owner(),read,enabled) &&
      OriginalPcOwnerStillOwned(root_,read) &&
      OriginalPcTextSlotStillOwned(back_,read) && OriginalPcTextSlotStillOwned(accept_,read);
  }
  template<class Read,class Find>
  bool Capture(uint32_t root,Read& read,Find& find) {
    if(Owner() || !IsOriginalFrontendMenu(root,read) || !VerifyOriginalPcPageTextAbi(read))return false;
    const auto id=ReadOriginalWidget(root,read);
    const auto owner=id?CaptureOriginalPcOwner(*id,read):std::nullopt;
    const auto back=find(root,WidgetSymbol("BackText"));
    const auto accept=find(root,WidgetSymbol("AcceptText"));
    if(!owner || !back || !accept || back->parent!=root || accept->parent!=root ||
       back->object==accept->object)return false;
    const auto b=CaptureOriginalPcTextSlot(*back,true,read);
    const auto a=CaptureOriginalPcTextSlot(*accept,true,read);
    if(!b || !a)return false;
    root_=*owner;back_=*b;accept_=*a;return true;
  }
  template<class Read,class Paint,class Hide>
  bool Restore(Read& read,Paint& paint,Hide& hide) {
    if(!Owner())return true;
    if(!Owned(read,false) || !VerifyOriginalPcPageTextAbi(read))return false;
    bool ok=true;
    for(const auto* slot:{&back_,&accept_}) {
      if(!PaintOriginalPcTextIfChanged(slot->id.object,slot->text,read,paint))ok=false;
      if(!hide(slot->id.object,slot->hidden))ok=false;
    }
    if(ok)Discard();
    return ok;
  }
  template<class Read,class Paint,class Hide>
  bool Show(const FrontendExitState& state,Read& read,Paint& paint,Hide& hide) {
    if(!Owned(read) || !VerifyOriginalPcPageTextAbi(read))return false;
    const auto wide=[](std::string_view s){return std::vector<uint16_t>(s.begin(),s.end());};
    const auto mode=state.Mode();
    const auto b=wide(mode==FrontendExitMode::Confirm?"Exit to Windows?":
      mode==FrontendExitMode::Selected?"> Exit to Windows (Esc)":"Exit to Windows (Esc)");
    auto a=accept_.text;bool hidden=accept_.hidden;
    if(mode==FrontendExitMode::Selected){a=wide("Select to confirm");hidden=false;}
    if(mode==FrontendExitMode::Confirm) {
      a=wide(state.Yes()?"No / > Yes  (Y / N / Esc)":"> No / Yes  (Y / N / Esc)");
      hidden=false;
    }
    return PaintOriginalPcTextIfChanged(back_.id.object,b,read,paint) &&
      hide(back_.id.object,false) &&
      PaintOriginalPcTextIfChanged(accept_.id.object,a,read,paint) &&
      hide(accept_.id.object,hidden);
  }
 private:
  OriginalPcOwnerWitness root_{};
  OriginalPcTextSlot back_{},accept_{};
};
template<class Find,class Hidden>
FrontendBoundary OriginalFrontendBoundary(uint32_t root,Find& find,Hidden& hidden) {
  constexpr std::array<std::string_view,4> choices{"AnimTextTitle","OnlineChoice","ExtrasChoice","SettingsChoice"};
  size_t active=choices.size(),count=0;
  for(size_t i=0;i<choices.size();++i) {
    const auto choice=find(root,WidgetSymbol(choices[i]));
    if(!choice || choice->parent!=root || choice->definition!=kFrontendChoiceDefinition)return FrontendBoundary::None;
    const auto selector=find(choice->object,WidgetSymbol("WidgetSelector"));
    if(!selector || selector->parent!=choice->object)return FrontendBoundary::None;
    const auto visibility=hidden(selector->object);
    if(!visibility)return FrontendBoundary::None;
    if(!*visibility){active=i;++count;}
  }
  if(count!=1)return FrontendBoundary::None;
  return active==0?FrontendBoundary::First:
         active==choices.size()-1?FrontendBoundary::Last:FrontendBoundary::None;
}
} // namespace hulk::eor::ui
