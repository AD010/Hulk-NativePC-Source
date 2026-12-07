#pragma once
#include "eor_original_pc_menu.h"
#include "eor_frontend_exit_state.h"
#include "eor_native_menu_geometry.h"
#include <span>

namespace hulk::eor::ui {
inline constexpr uint32_t kFrontendMenuDefinition=WidgetSymbol("UIWidget_FrontendMenu");
inline constexpr uint32_t kFrontendChoiceDefinition=WidgetSymbol("UIWidget_TextTitle");
static_assert(kFrontendChoiceDefinition==kFrontendTitleRowDefinition);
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
  const auto flags=WidgetWord(root,16,read);
  if(!symbol || !flags || !source_fields::OriginalVmMethodCallbackAllowed(*flags) ||
     !WidgetWord(context,20,read))return FrontendEvent::None;
  const auto event=OriginalFrontendEvent(*symbol);
  if(event==FrontendEvent::None ||
     !IsOriginalFrontendMenu(root,read,event!=FrontendEvent::Leave) ||
     !VerifySettingsEventAbi(read))return FrontendEvent::None;
  return event;
}
// A title created by this adapter may survive a retail state transition
// without its original StateExit callback. Only its exact prior labels
// can be reattached while visible; an unrelated visible label is refused.
inline bool OriginalExitTitleReusable(bool hidden,std::span<const uint16_t> text) noexcept {
  if(hidden)return true;
  constexpr std::array<uint16_t,4> idle{'E','x','i','t'};
  constexpr std::array<uint16_t,6> selected{'>',' ','E','x','i','t'};
  return std::equal(text.begin(),text.end(),idle.begin(),idle.end()) ||
         std::equal(text.begin(),text.end(),selected.begin(),selected.end());
}
// Use the actual authored EoR text widgets and restore them on state exit.
// The independent title row uses the original authenticated EoR constructor.
class OriginalFrontendExitView {
 public:
  uint32_t Owner() const noexcept {return root_.id.object;}
  bool HasTitleRow() const noexcept {return title_row_.id.object!=0;}
  uint32_t TitleText() const noexcept {return title_text_.id.object;}
  uint32_t BackText() const noexcept {return back_.id.object;}
  uint32_t AcceptText() const noexcept {return accept_.id.object;}
  void Discard() noexcept {root_={};back_={};accept_={};title_row_={};title_text_={};}
  template<class Read>
  bool TitleStillOwned(Read& read) const {
    return HasTitleRow() && OriginalPcOwnerStillOwned(title_row_,read) &&
      title_row_.id.parent==Owner() && OriginalPcTextSlotStillOwned(title_text_,read) &&
      title_text_.id.parent==title_row_.id.object;
  }
  template<class Read,class Find,class Hidden>
  bool AttachTitle(const OriginalWidgetIdentity& row,Read& read,Find& find,Hidden& hidden) {
    if(row.parent!=Owner() || row.definition!=kFrontendTitleRowDefinition ||
       row.symbol!=WidgetSymbol("NativePC_ExitChoice") || !Owned(read))return false;
    const auto title=find(row.object,WidgetSymbol("MenuTextTitle"));
    const auto selector=find(row.object,WidgetSymbol("WidgetSelector"));
    const auto value=find(row.object,WidgetSymbol("ValueOption"));
    if(!title || !selector || !value || title->parent!=row.object ||
       selector->parent!=row.object || value->parent!=row.object ||
       hidden(selector->object)!=std::optional<bool>{true} ||
       hidden(value->object)!=std::optional<bool>{true})return false;
    const auto owner=CaptureOriginalPcOwner(row,read);
    const auto text=CaptureOriginalPcTextSlot(*title,true,read);
    // New title template is authored with every child initially hidden.
    if(!owner || !text || !OriginalExitTitleReusable(text->hidden,text->text))return false;
    title_row_=*owner;title_text_=*text;return true;
  }
  template<class Read>
  bool RootStillOwned(Read& read,bool enabled=true) const {
    return Owner() && IsOriginalFrontendMenu(Owner(),read,enabled) &&
      OriginalPcOwnerStillOwned(root_,read);
  }
  template<class Read>
  bool Owned(Read& read,bool enabled=true) const {
    return RootStillOwned(read,enabled) &&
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
  // Do not restore the authored footer when the resource already committed
  // to another state. Retire just the adapter's independently owned child.
  template<class Read,class Hide>
  bool RetireTitle(Read& read,Hide& hide) {
    const auto owned=[&]{return RootStillOwned(read,false) && TitleStillOwned(read);};
    if(!owned())return true;
    if(!VerifyOriginalPcPageTextAbi(read))return false;
    const auto hidden=ReadOriginalPcTextHidden(TitleText(),read);
    if(hidden==std::optional<bool>{true})return true;
    return WriteStillOwnedPcWidget(owned,[&]{return hide(TitleText(),true);});
  }
  template<class Read,class Paint,class Hide>
  bool Restore(Read& read,Paint& paint,Hide& hide) {
    if(!Owner())return true;
    if(!RootStillOwned(read,false)){Discard();return true;}
    if(!VerifyOriginalPcPageTextAbi(read))return false;
    bool ok=true;
    // Original setters invoke engine callbacks synchronously. The same
    // owner thread can replace a sibling, title row or entire root while
    // restoring another slot. Revalidate both before and after each write.
    const auto restore=[&](const OriginalPcTextSlot& slot,bool hidden,auto&& owned) {
      if(!owned())return;
      const bool painted=WriteStillOwnedPcWidget(owned,[&]{
        return PaintOriginalPcTextIfChanged(slot.id.object,slot.text,read,paint);});
      const bool visibility=WriteStillOwnedPcWidget(owned,[&]{
        return hide(slot.id.object,hidden);});
      if(!OriginalPcNativePageView::RestoreSlotComplete(owned(),painted && visibility))ok=false;
    };
    if(HasTitleRow()) {
      const auto owned=[&]{return RootStillOwned(read,false) && TitleStillOwned(read);};
      restore(title_text_,true,owned);
    }
    for(const auto* slot:{&back_,&accept_}) {
      const auto owned=[&]{return RootStillOwned(read,false) && OriginalPcTextSlotStillOwned(*slot,read);};
      restore(*slot,slot->hidden,owned);
    }
    if(ok || !RootStillOwned(read,false)){Discard();return true;}
    return false;
  }
  template<class Read,class Paint,class Hide>
  bool Show(const FrontendExitState& state,Read& read,Paint& paint,Hide& hide) {
    if(!Owned(read) || !VerifyOriginalPcPageTextAbi(read))return false;
    const auto wide=[](std::string_view s){return std::vector<uint16_t>(s.begin(),s.end());};
    const auto mode=state.Mode();
    const auto owned=[&]{return Owned(read) && (!HasTitleRow() || TitleStillOwned(read));};
    const auto set_text=[&](uint32_t object,const std::vector<uint16_t>& text) {
      return WriteStillOwnedPcWidget(owned,[&]{
        return PaintOriginalPcTextIfChanged(object,text,read,paint);});
    };
    const auto set_hidden=[&](uint32_t object,bool hidden) {
      return WriteStillOwnedPcWidget(owned,[&]{return hide(object,hidden);});
    };
    if(HasTitleRow()) {
      if(!TitleStillOwned(read))return false;
      // Confirmation belongs exclusively to the original
      // EIUINotification. The authored title and footer remain intact.
      const auto text=wide(mode==FrontendExitMode::Selected?"> Exit":"Exit");
      if(!set_text(title_text_.id.object,text) ||
         !set_hidden(title_text_.id.object,false))return false;
      // A standalone title row must not replace the authored footer.
      return set_text(back_.id.object,back_.text) &&
        set_hidden(back_.id.object,back_.hidden) &&
        set_text(accept_.id.object,accept_.text) &&
        set_hidden(accept_.id.object,accept_.hidden);
    }
    // Do not fall back to painting an Exit choice in the footer.
    return false;
  }
 private:
  OriginalPcOwnerWitness root_{},title_row_{};
  OriginalPcTextSlot back_{},accept_{},title_text_{};
};
inline constexpr std::array<std::string_view,4> kOriginalFrontendChoices{"AnimTextTitle","OnlineChoice","ExtrasChoice","SettingsChoice"};
template<class Find,class Hidden>
std::optional<size_t> OriginalFrontendSelection(uint32_t root,Find& find,Hidden& hidden) {
  const auto& choices=kOriginalFrontendChoices;
  size_t active=choices.size(),count=0;
  for(size_t i=0;i<choices.size();++i) {
    const auto choice=find(root,WidgetSymbol(choices[i]));
    if(!choice || choice->parent!=root || choice->definition!=kFrontendChoiceDefinition)return {};
    const auto selector=find(choice->object,WidgetSymbol("WidgetSelector"));
    const auto label=find(choice->object,WidgetSymbol("MenuTextTitle"));
    if(!selector || selector->parent!=choice->object || !label ||
       label->parent!=choice->object || label->definition!=kTextTemplate)return {};
    const auto label_hidden=hidden(label->object);
    if(!label_hidden)return {};
    // Offline title menus explicitly hide OnlineChoice. A retained
    // selector inside that invisible row is not an active menu choice.
    if(*label_hidden) {
      if(i==1u)continue;
      return {};
    }
    const auto visibility=hidden(selector->object);
    if(!visibility)return {};
    if(!*visibility){active=i;++count;}
  }
  if(count!=1)return {};
  return active;
}
template<class Find,class Hidden>
FrontendBoundary OriginalFrontendBoundary(uint32_t root,Find& find,Hidden& hidden) {
  const auto selected=OriginalFrontendSelection(root,find,hidden);
  if(!selected)return FrontendBoundary::None;
  return *selected==0?FrontendBoundary::First:
    *selected==kOriginalFrontendChoices.size()-1?FrontendBoundary::Last:FrontendBoundary::None;
}
template<class Read,class Find>
std::optional<std::array<UiRect,5>> OriginalFrontendHitRegions(
    const OriginalFrontendExitView& view,Read& read,Find& find) {
  if(!view.Owned(read) || !view.TitleStillOwned(read) ||
     !VerifyNativeUiProjectionAbi(read))return {};
  const auto camera=ReadOriginalUiCamera(view.Owner(),read);
  if(!camera)return {};
  std::array<std::optional<UiRowAnchor>,5> rows{};
  for(size_t i=0;i<kOriginalFrontendChoices.size();++i) {
    const auto choice=find(view.Owner(),WidgetSymbol(kOriginalFrontendChoices[i]));
    if(!choice || choice->parent!=view.Owner() ||
       choice->definition!=kFrontendTitleRowDefinition)return {};
    const auto label=find(choice->object,WidgetSymbol("MenuTextTitle"));
    if(!label || label->parent!=choice->object || label->definition!=kTextTemplate)return {};
    const auto hidden=ReadOriginalPcTextHidden(label->object,read);
    if(!hidden)return {};
    if(*hidden) {
      if(i==1u)continue;
      return {};
    }
    const auto anchor=ReadOriginalUiRow(label->object,*camera,read);
    if(!anchor)return {};
    rows[i]=*anchor;
  }
  const auto exit=ReadOriginalUiRow(view.TitleText(),*camera,read);
  if(!exit || ReadOriginalPcTextHidden(view.TitleText(),read)!=std::optional<bool>{false})return {};
  rows.back()=*exit;
  return BuildVisibleFrontendHitRegions(rows);
}
} // namespace hulk::eor::ui
