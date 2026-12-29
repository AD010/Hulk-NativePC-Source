#pragma once
// PC-only settings in an existing genuine EoR MenuItemTxt. The original
// console storage row supplies layout, focus and native text rendering.
#include "eor_original_pc_page_view.h"
#include "eor_original_vm_context.h"
#include "eor_pc_settings_focus.h"
#include "native_pc_menu_rows.h"
#include <charconv>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace hulk::eor::ui {
enum class PcEvent : uint8_t { None, Enter, Select, Up, Down, Increase, Decrease, Back };
inline constexpr PcEvent OriginalSettingsEvent(uint32_t symbol) noexcept {
  // Exact method footer identifiers in both pinned USA settings objects.
  // StateEnter/Back use explicit event aliases, NOT the method-name CRC.
  switch(symbol) {
    case 0x655fc260u:return PcEvent::Enter;
    case 0x7b526ef1u:return PcEvent::Select;
    case 0x4f09f4afu:return PcEvent::Up;
    case 0x37340621u:return PcEvent::Down;
    case 0x37aeaa65u:return PcEvent::Increase;
    case 0x8498e384u:return PcEvent::Decrease;
    case 0xc409cb6au:return PcEvent::Back;
    default:return PcEvent::None;
  }
}
template<class Read>
bool VerifySettingsEventAbi(Read& read) {
  constexpr std::array<WidgetCodePin,4> pins{{
    {0x825BAAC8u,88u,0x25d234d049509886ull}, // original event invocation
    {0x825B9528u,176u,0x11c8c5c8f82bb5a5ull}, // exact method lookup
    {0x825B9D98u,92u,0x475c293b6a91ac08ull}, // original bool field getter
    {0x8271C218u,56u,0x1e5dbabf904362c6ull}, // Hidden field read
  }};
  std::array<uint8_t,176> bytes{};
  for(const auto& pin:pins) {
    if(!read(pin.address,bytes.data(),pin.length))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<pin.length;++i)h=(h^bytes[i])*0x100000001b3ull;
    if(h!=pin.fnv)return false;
  }
  return true;
}
template<class Read>
bool VerifyDirectSettingsMethodAbi(Read& read) {
  // 825BAC08 resolves the same original method as 825BAAC8, but returns
  // the reference-counted VM result, NOT the event-dispatch boolean.
  std::array<uint8_t,72> bytes{};
  if(!read(0x825BAC08u,bytes.data(),bytes.size()))return false;
  uint64_t h=0xcbf29ce484222325ull;
  for(uint8_t b:bytes)h=(h^b)*0x100000001b3ull;
  return h==0x6c1f3b011d2dd995ull;
}
inline constexpr bool OriginalSettingsEntrySucceeded(bool direct_method,uint32_t result) noexcept {
  return direct_method ? result!=0u : result==1u;
}
struct PcSettingsEvent { uint32_t root=0, context=0, definition=0; PcEvent event=PcEvent::None; };
template<class Read>
std::optional<PcSettingsEvent> CapturePcSettingsEvent(uint32_t root,uint32_t context,Read& read) {
  // 825BAAC8 refuses a disabled owner (PPC bit 2).
  const auto flags=WidgetWord(root,16,read);
  // 825EA140 may suppress the actual method despite a nonzero result.
  // Decline PC interception on this pre-call evidence; the original
  // wrapper still runs unchanged. This is not post-call execution proof.
  if(!flags || (*flags&0x20000000u) ||
     !source_fields::OriginalVmMethodCallbackAllowed(*flags) ||
     !WidgetWord(context,20,read))return {};
  const auto symbol=WidgetWord(context,0,read);
  if(!symbol)return {};
  const auto event=OriginalSettingsEvent(*symbol);
  if(event==PcEvent::None)return {};
  const auto id=ReadOriginalWidget(root,read);
  if(!id || (id->definition!=kSettingsDefinition && id->definition!=kFrontendSettingsDefinition))return {};
  const auto resource=WidgetWord(root,124,read);
  const auto def=resource?WidgetWord(*resource,8,read):std::nullopt;
  const auto tagged=def?WidgetWord(*def,4,read):std::nullopt;
  if(!tagged || !*tagged)return {};
  uint32_t name=*tagged;
  if(!(name&2u)) {
    if(name&1u)name&=~1u;
    else {const auto ptr=WidgetWord(name,0,read);if(!ptr)return {};name=*ptr;}
  }
  const std::string_view expected=id->definition==kSettingsDefinition?
      "uipage_pause_settings":"uiwidget_frontend_settings";
  std::array<uint8_t,32> bytes{};
  if(!name || uint64_t(name)+expected.size()>UINT32_MAX ||
     !read(name,bytes.data(),expected.size()+1u) || bytes[expected.size()])return {};
  for(size_t i=0;i<expected.size();++i) {
    auto ch=bytes[i];if(ch>='A' && ch<='Z')ch=uint8_t(ch+32u);
    if(ch!=uint8_t(expected[i]))return {};
  }
  if(!VerifySettingsEventAbi(read))return {};
  return PcSettingsEvent{root,context,id->definition,event};
}
inline constexpr std::string_view kPcEntryText="PC Settings";
// Menu-driving bindings are editable, but apply only after restart.
// Gameplay-only bindings, camera, display and graphics remain editable.
enum class PcSettingsSection { Entry, Categories, Graphics, Controls, Audio, Display, Enhancements };
// Keep names, dispatch and wraparound in one table. The stock EoR view
// has seven authenticated row slots; do not invent additional widgets.
struct PcSettingsCategory { PcSettingsSection section; std::string_view name; };
inline constexpr std::array<PcSettingsCategory,5> kPcSettingsCategories{{
  {PcSettingsSection::Display,"Display"},
  {PcSettingsSection::Graphics,"Graphics"},
  {PcSettingsSection::Controls,"Controls"},
  {PcSettingsSection::Audio,"Audio"},
  {PcSettingsSection::Enhancements,"Enhancements"}
}};
static_assert(kPcSettingsCategories.size()<=kNativePcPageRows);
inline constexpr std::string_view PcCategoryName(PcSettingsSection section) noexcept {
  for(const auto& category:kPcSettingsCategories)
    if(category.section==section)return category.name;
  return "PC Settings";
}
inline bool PcStorageRowOption(const options::PcMenuRow& row,PcSettingsSection section) noexcept {
  using S=options::PcMenuSection;using K=options::PcMenuRowKind;
  if(section==PcSettingsSection::Audio)return row.section==S::Audio && row.kind==K::Choice;
  if(section==PcSettingsSection::Controls)return row.section==S::Controls;
  // Native EoR uses physical host targets, not NativeX render scales,
  // compatibility presentation filters or compatibility post-AA.
  if(std::string_view(row.key).starts_with("native_x_renderer_"))return false;
  if(std::string_view(row.key)=="fullscreen" || std::string_view(row.key)=="fullscreen_exclusive")return false;
  const bool editable=row.kind==K::Choice || row.kind==K::Number || row.kind==K::WindowSize;
  if(!editable)return false;
  if(section==PcSettingsSection::Display)return row.section==S::Display;
  if(section==PcSettingsSection::Enhancements)return row.section==S::Enhancements;
  return section==PcSettingsSection::Graphics &&
         (row.section==S::Graphics || row.section==S::PostProcessing);
}
inline std::vector<std::string_view> PcStorageChoices(const options::PcMenuRow& row) {
  using K=options::PcMenuRowKind;
  if(row.kind==K::Binding)return {options::kBindingTokens.begin(),options::kBindingTokens.end()};
  if(row.kind==K::WindowSize) {
    std::vector<std::string_view> sizes;
    for(const auto& preset:display::kWindowPresets)sizes.push_back(preset.Dimensions());
    return sizes;
  }
  if(row.kind==K::Number) {
    if(std::string_view(row.key)=="hulk_mouse_sensitivity")
      return {"0.1","0.25","0.5","1.0","2.0","3.0","4.0","5.0","6.0","8.0","10.0","12.0","15.0","20.0"};
    if(std::string_view(row.key)=="native_x_renderer_sharpness")
      return {"0.0","0.1","0.2","0.3","0.4","0.5"};
    return {"0.25","0.5","0.75","1.0","1.25","1.5","2.0","3.0","4.0"};
  }
  std::vector<std::string_view> values;
  auto rest=row.choices;
  while(!rest.empty()) {
    const auto end=rest.find('|');values.push_back(rest.substr(0,end));
    if(end==std::string_view::npos)break;
    rest.remove_prefix(end+1);
  }
  return values;
}
inline bool PcStorageSameValue(std::string_view a,std::string_view b) noexcept {
  if(a==b || options::KeyNameEquals(a,b))return true;
  if(a.empty() || b.empty())return false;
  double x=0,y=0;
  const auto p=std::from_chars(a.data(),a.data()+a.size(),x);
  const auto q=std::from_chars(b.data(),b.data()+b.size(),y);
  return p.ec==std::errc{} && p.ptr==a.data()+a.size() &&
         q.ec==std::errc{} && q.ptr==b.data()+b.size() && x==y;
}
inline std::string_view PcStorageNextValue(const options::PcMenuRow& row,
    std::string_view current,bool forward) {
  auto values=PcStorageChoices(row);
  if(values.empty())return {};
  if(row.kind==options::PcMenuRowKind::Binding) {
    current=options::CanonicalBindingKey(current.substr(0,current.find(',')));
  }
  for(size_t i=0;i<values.size();++i)if(PcStorageSameValue(current,values[i]))
    return values[(i+(forward?1u:values.size()-1u))%values.size()];
  // The retail volume setters and host audio options may already hold
  // valid values between two listed presets (e.g. 55 percent). Numeric
  // choice rows can step to their nearest preset just like number rows.
  // Leave booleans, text choices and key bindings on their original path.
  if((row.kind==options::PcMenuRowKind::Number ||
      row.kind==options::PcMenuRowKind::Choice) && !current.empty()) {
    double number=0;
    const auto parsed=std::from_chars(current.data(),current.data()+current.size(),number);
    if(parsed.ec==std::errc{} && parsed.ptr==current.data()+current.size() && std::isfinite(number)) {
      std::string_view nearest;
      double nearest_value=0,minimum=0,maximum=0;
      std::string_view lowest,highest;
      bool all_numeric=true;
      for(const auto value:values) {
        double candidate=0;
        const auto p=std::from_chars(value.data(),value.data()+value.size(),candidate);
        if(p.ec!=std::errc{} || p.ptr!=value.data()+value.size() || !std::isfinite(candidate)) {
          all_numeric=false;break;
        }
        if(lowest.empty() || candidate<minimum){lowest=value;minimum=candidate;}
        if(highest.empty() || candidate>maximum){highest=value;maximum=candidate;}
        if(forward ? candidate<=number : candidate>=number)continue;
        if(nearest.empty() || (forward ? candidate<nearest_value : candidate>nearest_value)) {
          nearest=value;nearest_value=candidate;
        }
      }
      if(all_numeric) {
        if(!nearest.empty())return nearest;
        return forward?highest:lowest;
      }
    }
  }
  return forward?values.front():values.back();
}
// CVar reads use a fixed decimal spelling (e.g. 10000.000000).
// Remove only insignificant trailing decimal zeroes, not any digits of
// the actual value. Do not round, parse through floating point, truncate
// a binding, or change the spelling persisted to TOML.
inline std::string_view CompactPcDecimal(std::string_view value) noexcept {
  const auto dot=value.find('.');
  if(dot==std::string_view::npos || dot==0u || dot+1u==value.size())return value;
  const size_t start=value.front()=='-'?1u:0u;
  if(start==dot)return value;
  for(size_t i=start;i<value.size();++i)
    if(i!=dot && (value[i]<'0' || value[i]>'9'))return value;
  while(value.size()>dot+1u && value.back()=='0')value.remove_suffix(1u);
  if(value.size()==dot+1u)value.remove_suffix(1u);
  return value;
}
// Presentation only: keep persisted/runtime values untouched. The retail
// font accepts ASCII; do not feed its setter unsupported control bytes.
inline std::string PcStorageDisplayValue(const options::PcMenuRow& row,std::string_view value) {
  const std::string_view key=row.key;
  if(value.empty())return "Unavailable";
  if(row.kind==options::PcMenuRowKind::WindowSize && value=="0x0")return "Desktop (automatic)";
  if(key=="fullscreen_exclusive") {
    if(options::KeyNameEquals(value,"true"))return "Exclusive";
    if(options::KeyNameEquals(value,"false"))return "Borderless";
  }
  if(row.choices=="false|true") {
    if(options::KeyNameEquals(value,"true"))return "On";
    if(options::KeyNameEquals(value,"false"))return "Off";
  }
  if(key=="hulk_guest_swap_fps_cap" && value=="0")return "Unlimited";
  if(key=="hulk_original_subtitles") {
    if(value=="-1")return "Game default";
    if(value=="0")return "Off";
    if(value=="1")return "On";
  }
  if((key=="hulk_original_music_volume" || key=="hulk_original_sfx_volume" ||
      key=="hulk_original_dialog_volume") && value=="-1")return "Game default";
  if(row.kind==options::PcMenuRowKind::Binding) {
    std::string out;
    options::AnyBindingKey(value,[&](std::string_view token){
      if(!out.empty())out+=" / ";
      if(options::KeyNameEquals(token,"MouseLeft"))out+="LMB";
      else if(options::KeyNameEquals(token,"MouseRight"))out+="RMB";
      else if(options::KeyNameEquals(token,"MouseMiddle"))out+="MMB";
      else out+=token;
      return false;
    });
    if(!out.empty())return out;
  }
  if(row.kind==options::PcMenuRowKind::Choice || row.kind==options::PcMenuRowKind::Number)
    value=CompactPcDecimal(value);
  std::string out;
  for(unsigned char c:value) {
    if(out.size()>=100u)break;
    out+=char(c>=32u && c<=126u?c:'?');
  }
  return out;
}
// Native Escape is a separate menu shortcut, not the legacy Start bit.
// Arm on a neutral focused sample, retain a short Win32 key tap, and
// suppress a held key even after Back closes the last expanded page.
struct PcSettingsEscapeDecision {bool back=false,consume=false;};
class PcSettingsEscapeEdges {
 public:
  void Reset() noexcept {armed_=down_=suppress_=false;}
  PcSettingsEscapeDecision PollMessages(bool active,bool focused,bool held,bool queued) noexcept {
    auto result=Poll(active,focused,held,queued);
    result.back=result.back && queued;
    return result;
  }
  PcSettingsEscapeDecision Poll(bool active,bool focused,bool held,bool queued) noexcept {
    if(!focused){Reset();return {};}
    if(!active) {
      const bool consume=suppress_ && held;
      if(!held) {
        // A neutral focused sample on the retail entry is also a valid
        // baseline. Otherwise a quick first Escape tap immediately after
        // selecting PC Settings was consumed without ever navigating back.
        armed_=!queued;down_=false;suppress_=false;
      } else {armed_=false;down_=true;}
      return {false,consume};
    }
    // A queued WM_KEYDOWN is already a new physical edge (not repeat).
    // Even if release and next press both occurred between game polls,
    // honor it exactly once. Focus loss discards the host queue separately.
    if(!armed_) {
      if(queued || !held)armed_=true;
      down_=held;suppress_=held;
      return {queued,held||queued};
    }
    const bool back=queued || (!down_ && held);
    down_=held;suppress_=held;
    return {back,held||queued};
  }
 private:
  bool armed_=false,down_=false,suppress_=false;
};
// Session is called ONLY on the original owning game/VM thread, with
// freshly authenticated native row visibility and selector focus.
class OriginalPcStorageMenu {
 public:
  void Leave() noexcept {owner_=row_=0;section_=PcSettingsSection::Entry;cursor_=category_=0;}
  bool Owns(uint32_t owner,uint32_t row) const noexcept {
    return owner_ && row_ && owner_==owner && row_==row;
  }
  bool HasOpenPage() const noexcept {
    return owner_ && row_ && section_!=PcSettingsSection::Entry;
  }
  size_t VisibleCursor() const noexcept {
    return section_==PcSettingsSection::Categories?category_:cursor_%kNativePcPageRows;
  }
  size_t VisibleRowCount() const noexcept {
    if(section_==PcSettingsSection::Categories)return kPcSettingsCategories.size();
    if(!HasOpenPage() || section_==PcSettingsSection::Entry)return 0;
    size_t total=0;
    for(const auto& option:options::kPcMenuRows)
      if(PcStorageRowOption(option,section_))++total;
    const size_t first=(cursor_/kNativePcPageRows)*kNativePcPageRows;
    return first<total?std::min(kNativePcPageRows,total-first):0u;
  }
  template<class Paint>
  bool Escape(uint32_t owner,uint32_t row,Paint& paint) {
    if(!HasOpenPage() || !Owns(owner,row))return false;
    // Back changes only navigation, never a setting or the exit choice.
    return Handle(owner,row,PcEvent::Back,true,paint,
        [](std::string_view){return std::string{};},
        [](std::string_view,std::string_view){return options::PcMenuCommitResult{};});
  }
  // A native shortcut poll can observe an actual selector losing focus
  // before the retail VM sends its next navigation event. Restore the
  // retail page without writing settings or invoking StorageOption.
  // True means a failed repaint consumed the input, exactly as Handle.
  template<class Paint>
  bool ReleaseFocus(uint32_t owner,uint32_t row,Paint& paint) {
    if(!HasOpenPage() || !Owns(owner,row))return false;
    return Handle(owner,row,PcEvent::None,false,paint,
        [](std::string_view){return std::string{};},
        [](std::string_view,std::string_view){return options::PcMenuCommitResult{};});
  }
  template<class Paint,class Owned>
  bool EnterOwned(uint32_t owner,uint32_t row,Paint&& paint,Owned&& owned) {
    Leave();
    // The real EoR setter may synchronously destroy and recreate a row.
    // Never accept the replacement as the owner of this input session.
    if(!owner || !row || !owned() ||
       !PaintPcMenuEntry(paint,kPcEntryText) || !owned())return false;
    owner_=owner;row_=row;return true;
  }
  template<class Paint>
  bool Enter(uint32_t owner,uint32_t row,Paint&& paint) {
    return EnterOwned(owner,row,paint,[]{return true;});
  }
  template<class Paint,class ReadValue,class Commit>
  bool Handle(uint32_t owner,uint32_t row,PcEvent event,bool focused,
      Paint&& paint,ReadValue&& read_value,Commit&& commit,
      const std::function<std::string(std::string_view,bool)>& next_resolution={},
      const std::function<bool(std::string_view)>& resolution_pending={}) {
    if(!Owns(owner,row))return false;
    // Once the focused PC row consumed an input, a repaint failure must
    // never dispatch that same input to the retail StorageOption action.
    // Restore native rows/entry if possible, then invalidate the session.
    const auto failed_pc_paint=[&]() {
      try {(void)PaintPcMenuEntry(paint,kPcEntryText);}catch(...){}
      Leave();return true;
    };
    try {
    if(!focused) {
      if(section_!=PcSettingsSection::Entry) {
        // Never let a retail action run against a partially restored page.
        if(!PaintPcMenuEntry(paint,kPcEntryText))return failed_pc_paint();
        section_=PcSettingsSection::Entry;cursor_=category_=0;
      }
      return false;
    }
    const auto show_categories=[&]() {
      PcMenuVisual frame;
      frame.title="PC Settings";
      frame.count=kPcSettingsCategories.size();
      category_%=frame.count;
      frame.compact=frame.title+": "+std::string(kPcSettingsCategories[category_].name)+" (Select)";
      for(size_t i=0;i<frame.count;++i)
        frame.rows[i]=(i==category_?"> ":"  ")+std::string(kPcSettingsCategories[i].name);
      if(PaintPcMenuVisual(paint,frame))return true;
      return failed_pc_paint();
    };
    if(section_==PcSettingsSection::Entry) {
      if(event!=PcEvent::Select)return false;
      section_=PcSettingsSection::Categories;category_=0;cursor_=0;
      return show_categories();
    }
    if(event==PcEvent::Back) {
      if(section_==PcSettingsSection::Categories) {
        if(!PaintPcMenuEntry(paint,kPcEntryText))return failed_pc_paint();
        section_=PcSettingsSection::Entry;category_=cursor_=0;return true;
      }
      section_=PcSettingsSection::Categories;cursor_=0;
      return show_categories();
    }
    if(section_==PcSettingsSection::Categories) {
      const size_t count=kPcSettingsCategories.size();
      category_%=count;
      if(event==PcEvent::Up || event==PcEvent::Down) {
        category_=(category_+(event==PcEvent::Up?count-1u:1u))%count;
        return show_categories();
      }
      if(event!=PcEvent::Select)return true;
      const auto next=kPcSettingsCategories[category_].section;
      section_=next;cursor_=0;
      // Opening a page must not modify its first setting.
      event=PcEvent::None;
    } else if(event!=PcEvent::Up && event!=PcEvent::Down &&
              event!=PcEvent::Increase && event!=PcEvent::Decrease &&
              event!=PcEvent::Select)return false;
    std::vector<const options::PcMenuRow*> rows;
    for(const auto& r:options::kPcMenuRows)if(PcStorageRowOption(r,section_))rows.push_back(&r);
    if(rows.empty())return failed_pc_paint();
    // A deferred option is pending only while the actual runtime value
    // differs. The retail audio/settings callbacks may apply a persisted
    // preference independently; reopening the page must not keep showing
    // a stale restart label. Window size still uses the verified Win32
    // publication, never the mere existence of a queued resize.
    for(const auto* option:rows) {
      const auto applied=pending_.find(option->key);
      if(applied!=pending_.end() &&
         PcStorageSameValue(applied->second,read_value(option->key)))
        pending_.erase(applied);
    }
    cursor_%=rows.size();
    if(event==PcEvent::Up)cursor_=(cursor_+rows.size()-1)%rows.size();
    if(event==PcEvent::Down)cursor_=(cursor_+1)%rows.size();
    const auto& selected=*rows[cursor_];
    const auto pending=pending_.find(selected.key);
    std::string value=pending==pending_.end()?read_value(selected.key):pending->second;
    bool failed=false;
    if(event==PcEvent::Increase || event==PcEvent::Decrease || event==PcEvent::Select) {
      const bool forward=event!=PcEvent::Decrease;
      std::string next;
      // A connected Windows mode provider is authoritative. Its failure
      // must not silently switch to a guessed fixed console/preset mode.
      if(selected.kind==options::PcMenuRowKind::WindowSize && next_resolution)
        next=next_resolution(value,forward);
      else {
        const auto choice=PcStorageNextValue(selected,value,forward);
        next=selected.kind==options::PcMenuRowKind::Binding ?
            options::ReplacePrimaryBinding(value,choice) : std::string(choice);
      }
      if(!next.empty() && options::IsPcMenuChoice(selected,next) &&
         !PcStorageSameValue(value,next)) {
        const auto result=commit(selected.key,next);
        failed=!result.persisted;
        if(result.persisted) {
          value=std::string(next);
          if(result.live_applied)pending_.erase(selected.key);
          else pending_[selected.key]=value;
        }
      }
    }
    const auto pending_label=[&](std::string_view key,std::string_view value) {
      return key=="window_size" && resolution_pending && resolution_pending(value)?
          " (applying)" : " (restart)";
    };
    const std::string title=std::string(PcCategoryName(section_))+" ";
    std::string text=title;
    text+=std::to_string(cursor_+1)+"/"+std::to_string(rows.size())+": ";
    text+=selected.label;text+=" = ";text+=PcStorageDisplayValue(selected,value);
    if(failed)text+=" (save failed)";
    else if(pending_.contains(selected.key))text+=pending_label(selected.key,value);
    PcMenuVisual frame;frame.compact=text;
    const size_t start=(cursor_/kNativePcPageRows)*kNativePcPageRows;
    frame.count=std::min(kNativePcPageRows,rows.size()-start);
    frame.title=title;
    frame.title+=std::to_string(start/kNativePcPageRows+1)+"/"+
        std::to_string((rows.size()+kNativePcPageRows-1)/kNativePcPageRows);
    for(size_t i=0;i<frame.count;++i) {
      const auto& r=*rows[start+i];
      const auto p=pending_.find(r.key);
      const bool active=start+i==cursor_;
      frame.labels[i]=active?"> ":"  ";
      frame.labels[i]+=r.label;
      const std::string row_value=active?value:(p==pending_.end()?read_value(r.key):p->second);
      frame.values[i]=PcStorageDisplayValue(r,row_value);
      if(active && failed)frame.values[i]+=" (save failed)";
      else if(p!=pending_.end())frame.values[i]+=pending_label(r.key,row_value);
      frame.rows[i]=frame.labels[i]+" = "+frame.values[i];
    }
    if(PaintPcMenuVisual(paint,frame))return true;
    // The event belonged to the PC page even when no setting was saved.
    // A vanished widget ends the session before another event can apply.
    return failed_pc_paint();
    } catch(...) {
      // The original handler must never receive a PC event again after
      // a host callback failed, especially after a successful disk write.
      return failed_pc_paint();
    }
  }
 private:
  uint32_t owner_=0,row_=0;PcSettingsSection section_=PcSettingsSection::Entry;size_t cursor_=0,category_=0;
  std::map<std::string,std::string,std::less<>> pending_;
};
} // namespace hulk::eor::ui
