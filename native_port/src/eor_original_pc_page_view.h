#pragma once
// Native multi-row views reuse the seven original MenuItemTxt label slots.
// Preserve the localized original text and value-widget visibility; never
// mutate a new guest owner which happens to reuse an old object address.
#include "eor_original_widget_api.h"
#include "eor_native_menu_geometry.h"
#include "eor_pc_menu_row_text.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace hulk::eor::ui {
inline constexpr size_t kNativePcPageRows=7;
// The #411 USA frontend video shows the SFX label above Music, although
// the stock property enumeration is Music, SFX, Dialog. Map the logical
// row to the actual displayed order on this authenticated frontend only.
// Keep its value widget paired with the same stock label. The separate
// pause page is not proven to share this ordering.
inline constexpr size_t OriginalPcVisualSlot(size_t row,uint32_t definition) noexcept {
  if(definition==kFrontendSettingsDefinition) {
    if(row==3u)return 4u;
    if(row==4u)return 3u;
  }
  return row;
}
struct PcMenuVisual {
  std::string title,compact;
  std::array<std::string,kNativePcPageRows> rows{};
  size_t count=0;
  // Optional separate fields for ordinary native value text slots.
  std::array<std::string,kNativePcPageRows> labels{},values{};
};
template<class Paint>
bool PaintPcMenuVisual(Paint& paint,const PcMenuVisual& view) {
  if constexpr(requires {paint(view);})return paint(view);
  else return paint(std::string_view(view.compact));
}
template<class Paint>
bool PaintPcMenuEntry(Paint& paint,std::string_view label) {
  PcMenuVisual view;view.title=label;view.compact=label;
  return PaintPcMenuVisual(paint,view);
}
inline constexpr uint32_t kOriginalPcTextVtable=0x82078A58u;
inline constexpr uint32_t kOriginalPcTextIntVtable=0x8207A1D8u;
inline constexpr uint32_t kOriginalPcTextVariableIntVtable=0x8207A8B0u;
template<class Read>
bool VerifyOriginalPcPageTextAbi(Read& read) {
  constexpr std::array<WidgetCodePin,3> pins{{
    {0x8271AA60u,244,0x3262350a84cd4fcaull}, // original text Hidden setter
    {0x826C0480u,56,0x1caf5ac58d78cbb7ull}, // original tagged UTF-16 string reader
    {0x8271D340u,208,0x1aa6dad8d2272d14ull}, // original text setter
  }};
  std::array<uint8_t,244> bytes{};
  for(const auto& pin:pins) {
    if(!read(pin.address,bytes.data(),pin.length))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<pin.length;++i)h=(h^bytes[i])*0x100000001b3ull;
    if(h!=pin.fnv)return false;
  }
  for(auto table:{kOriginalPcTextVtable,kOriginalPcTextIntVtable,kOriginalPcTextVariableIntVtable})
    if(WidgetWord(table,184,read)!=0x825B87E8u ||
       WidgetWord(table,188,read)!=0x825B8820u ||
       WidgetWord(table,412,read)!=0x8271F8A0u)return false;
  return true;
}
struct OriginalPcTextSlot {
  OriginalWidgetIdentity id{};
  uint32_t resource=0,vtable=0;
  bool hidden=false;
  std::vector<uint16_t> text;
  bool text_readable=false;
};
inline bool IsOriginalPcTextType(uint32_t definition,uint32_t vtable) noexcept {
  return (definition==kTextTemplate && vtable==kOriginalPcTextVtable) ||
      (definition==WidgetSymbol("UIWidgetTextIntBruce") && vtable==kOriginalPcTextIntVtable) ||
      (definition==WidgetSymbol("UIWidgetTextVariableIntBruce") && vtable==kOriginalPcTextVariableIntVtable);
}
template<class Read>
std::optional<bool> ReadOriginalPcTextHidden(uint32_t object,Read& read) {
  if(!object || object>UINT32_MAX-176u)return {};
  uint8_t b=0;
  if(!read(object+176u,&b,1) || b>1u)return {};
  return b!=0;
}
template<class Read>
std::optional<std::vector<uint16_t>> ReadOriginalPcText(uint32_t object,Read& read) {
  // 8271D340 uses the string at this+496; 826C0480 proves the tag rule.
  if(WidgetWord(object,0,read)!=kOriginalPcTextVtable)return {};
  const auto tagged=WidgetWord(object,496,read);
  if(!tagged)return {};
  std::vector<uint16_t> text;
  if(!*tagged)return text;
  uint32_t p=*tagged&~1u;
  if(!(*tagged&1u)) {
    const auto ptr=WidgetWord(*tagged,0,read);
    if(!ptr || !*ptr)return {};
    p=*ptr;
  }
  if(!p || (p&1u))return {};
  for(size_t i=0;i<=255u;++i) {
    if(uint64_t(p)+2u*i>UINT32_MAX-1u)return {};
    std::array<uint8_t,2> b{};
    if(!read(p+uint32_t(2*i),b.data(),b.size()))return {};
    const auto unit=uint16_t(uint16_t(b[0])<<8|b[1]);
    if(!unit)return text;
    if(i==255u)return {};
    text.push_back(unit);
  }
  return {};
}
// Compare the actual live retail text, never a host-side cached string.
// Avoid regenerating unchanged EFont geometry on every selector step.
// All callers have already authenticated the owning row and text slot.
template<class Read,class Paint>
bool PaintOriginalPcTextIfChanged(uint32_t object,const std::vector<uint16_t>& desired,
                                 Read& read,Paint& paint) {
  const auto current=ReadOriginalPcText(object,read);
  if(current && *current==desired)return true;
  return paint(object,desired);
}
template<class Read>
std::optional<OriginalPcTextSlot> CaptureOriginalPcTextSlot(
    const OriginalWidgetIdentity& id,bool label,Read& read) {
  const auto vtable=WidgetWord(id.object,0,read),resource=WidgetWord(id.object,124,read);
  const auto hidden=ReadOriginalPcTextHidden(id.object,read);
  if(!resource || !*resource || !vtable || !hidden ||
     !IsOriginalPcTextType(id.definition,*vtable) ||
     (label && id.definition!=kTextTemplate))return {};
  OriginalPcTextSlot out{id,*resource,*vtable,*hidden,{}};
  if(label || id.definition==kTextTemplate) {
    auto text=ReadOriginalPcText(id.object,read);
    if(!text && label)return {};
    if(text) {out.text=std::move(*text);out.text_readable=true;}
  }
  return out;
}
template<class Read>
bool OriginalPcTextSlotStillOwned(const OriginalPcTextSlot& slot,Read& read) {
  const auto id=ReadOriginalWidget(slot.id.object,read);
  return id && id->parent==slot.id.parent && id->symbol==slot.id.symbol &&
      id->definition==slot.id.definition && WidgetWord(id->object,124,read)==slot.resource &&
      WidgetWord(id->object,0,read)==slot.vtable;
}
// A leaf can retain its old fields while a parent page has already been
// replaced. Pin the actual EoR ancestry as well as each text slot.
struct OriginalPcOwnerWitness {
  OriginalWidgetIdentity id{};
  uint32_t resource=0,vtable=0;
};
template<class Read>
std::optional<OriginalPcOwnerWitness> CaptureOriginalPcOwner(
    const OriginalWidgetIdentity& expected,Read& read) {
  const auto id=ReadOriginalWidget(expected.object,read);
  const auto resource=WidgetWord(expected.object,124,read);
  const auto vtable=WidgetWord(expected.object,0,read);
  if(!id || id->parent!=expected.parent || id->symbol!=expected.symbol ||
     id->definition!=expected.definition || !resource || !*resource ||
     !vtable || !*vtable)return {};
  return OriginalPcOwnerWitness{*id,*resource,*vtable};
}
template<class Read>
bool OriginalPcOwnerStillOwned(const OriginalPcOwnerWitness& witness,Read& read) {
  const auto live=CaptureOriginalPcOwner(witness.id,read);
  return live && live->resource==witness.resource && live->vtable==witness.vtable;
}
// Original text setter 8271D340 invokes vslots +452/+448/+440.
// Hidden setter 8271AA60 invokes virtual methods, then notifies the
// engine at 825B9E38. Revalidate the owner across EACH such call.
// The owning game thread prevents concurrent mutation, not synchronous
// engine callbacks replacing the tree during a setter.
template<class Owned,class Write>
bool WriteStillOwnedPcWidget(Owned&& owned,Write&& write) {
  return owned() && write() && owned();
}
class OriginalPcNativePageView {
 public:
  bool Active() const noexcept {return owner_!=0;}
  const char* LastFailure() const noexcept {return last_failure_;}
  size_t LastFailureSlot() const noexcept {return failure_slot_;}
  // When StateEnter changes roots, restore the old page through its own
  // authenticated identity, never through the newly entered page address.
  template<class Read,class Paint,class Hide>
  bool RestoreOwned(Read& read,Paint& paint,Hide& hide) {
    return Restore(owner_,read,paint,hide);
  }
  template<class Read>
  bool OwnerStillLive(Read& read) const {
    return Active() && WidgetWord(owner_,124,read)==resource_ &&
        OriginalPcOwnerStillOwned(root_,read);
  }
  // Use the exact text objects captured by the native page view.
  // Their live Hidden fields must match the visible row count before any
  // hit region is accepted; stale/transitioning layouts fail closed.
  template<class Read>
  std::optional<std::array<UiRect,kNativePcPageRows>> NativeHitRegions(
      size_t visible_rows,Read& read) const {
    if(!Active() || visible_rows==0u || visible_rows>kNativePcPageRows ||
       !OwnerStillLive(read) || !VerifyNativeUiProjectionAbi(read))return {};
    const auto camera=ReadOriginalUiCamera(owner_,read);
    if(!camera)return {};
    std::array<UiRowAnchor,kNativePcPageRows> anchors{};
    for(size_t i=0;i<kNativePcPageRows;++i) {
      if(!SlotStillOwned(i,true,read) ||
         ReadOriginalPcTextHidden(labels_[i].id.object,read)!=
             std::optional<bool>{i>=visible_rows})return {};
      const auto anchor=ReadOriginalUiRow(labels_[i].id.object,*camera,read);
      if(!anchor)return {};
      anchors[i]=*anchor;
    }
    if(!OwnerStillLive(read))return {};
    return BuildNativeUiHitRegions(anchors);
  }
  void Discard() noexcept {owner_=resource_=0;root_={};groups_={};rows_={};labels_={};values_={};value_modified_={};}
  // A removed/recreated native row has no original text left for this
  // session to restore. Only failures writing still-owned objects should
  // keep the old view active and block the next page.
  static constexpr bool RestoreSlotComplete(bool still_owned,bool write_succeeded) noexcept {
    return !still_owned || write_succeeded;
  }
  template<class Read,class Paint,class Hide>
  bool Restore(uint32_t owner,Read& read,Paint& paint,Hide& hide) {
    if(!Active())return true;
    if(!VerifyOriginalPcPageTextAbi(read))return false;
    if(owner_!=owner || WidgetWord(owner_,124,read)!=resource_ ||
       !OriginalPcOwnerStillOwned(root_,read))return false;
    bool ok=true;
    // Restore only still-owned widgets. A partially replaced page must not
    // authorize writes to the new objects.
    for(size_t i=0;i<kNativePcPageRows;++i) {
      const auto& l=labels_[i];const auto& v=values_[i];
      const auto label_owned=[&]{return SlotStillOwned(i,true,read);};
      const auto value_owned=[&]{return SlotStillOwned(i,false,read);};
      if(label_owned()) {
        const bool painted=WriteStillOwnedPcWidget(label_owned,[&]{
          return PaintOriginalPcTextIfChanged(l.id.object,l.text,read,paint);});
        const bool visibility=WriteStillOwnedPcWidget(label_owned,[&]{
          return hide(l.id.object,l.hidden);});
        if(!RestoreSlotComplete(label_owned(),painted && visibility))ok=false;
      }
      if(value_owned()) {
        const bool painted=!value_modified_[i] ||
            WriteStillOwnedPcWidget(value_owned,[&]{
              return PaintOriginalPcTextIfChanged(v.id.object,v.text,read,paint);});
        if(painted)value_modified_[i]=false;
        const bool restored=WriteStillOwnedPcWidget(value_owned,[&]{
          return hide(v.id.object,v.hidden);});
        if(!RestoreSlotComplete(value_owned(),painted && restored))ok=false;
      }
    }
    if(ok)Discard();
    return ok;
  }
  template<class Read,class Find,class Paint,class Hide>
  bool Show(uint32_t owner,const PcMenuVisual& frame,Read& read,Find& find,Paint& paint,Hide& hide) {
    last_failure_="none";failure_slot_=kNativePcPageRows;
    if(!frame.count || frame.count>kNativePcPageRows)return Fail("invalid row count");
    if(!VerifyOriginalPcPageTextAbi(read))return Fail("text ABI mismatch");
    // Retail may rebuild one row or switch roots during a display change.
    // Recover the page from the live tree rather than closing the PC menu.
    const auto slots_owned=[&](){
      if(owner_!=owner || !OwnerStillLive(read))return false;
      for(size_t i=0;i<kNativePcPageRows;++i)
        if(!SlotStillOwned(i,true,read) || !SlotStillOwned(i,false,read))return false;
      return true;
    };
    if(Active() && !slots_owned()) {
      if(!OwnerStillLive(read))Discard();
      else if(!RestoreOwned(read,paint,hide))return Fail("previous page restore failed");
    }
    if(!Active() && !Capture(owner,read,find))return false;
    if(!slots_owned())return Fail("captured page ownership changed");
    // Prepare all strings before changing any native object.
    std::array<NativePcRowText,kNativePcPageRows> text;
    for(size_t i=0;i<frame.count;++i) {
      auto prepared=PrepareNativePcRowText(frame.rows[i],frame.labels[i],frame.values[i],
          values_[i].text_readable && values_[i].id.definition==kTextTemplate &&
          values_[i].vtable==kOriginalPcTextVtable);
      if(!prepared)return Fail("invalid row text",i);
      text[i]=std::move(*prepared);
    }
    try {
      for(size_t i=0;i<kNativePcPageRows;++i) {
        const auto label_owned=[&]{return SlotStillOwned(i,true,read);};
        const auto value_owned=[&]{return SlotStillOwned(i,false,read);};
        const bool separate=i<frame.count && text[i].separate_value;
        if((separate && !WriteStillOwnedPcWidget(value_owned,[&]{
               auto write_value=[&](uint32_t object,const std::vector<uint16_t>& desired) {
                 // Record before the original setter, including a partial failure.
                 value_modified_[i]=true;return paint(object,desired);
               };
               return PaintOriginalPcTextIfChanged(values_[i].id.object,text[i].value,read,write_value);})) ||
           !WriteStillOwnedPcWidget(value_owned,[&]{return hide(values_[i].id.object,!separate);}) ||
           (i<frame.count && !WriteStillOwnedPcWidget(label_owned,[&]{
               return PaintOriginalPcTextIfChanged(labels_[i].id.object,text[i].label,read,paint);})) ||
           !WriteStillOwnedPcWidget(label_owned,[&]{return hide(labels_[i].id.object,i>=frame.count);})) {
          (void)Restore(owner,read,paint,hide);return Fail("native text or visibility setter rejected",i);
        }
      }
    } catch(...) {(void)Restore(owner,read,paint,hide);return Fail("native page setter exception");}
    if(!slots_owned()) {(void)Restore(owner,read,paint,hide);return Fail("page ownership changed during paint");}
    return true;
  }
 private:
  bool Fail(const char* reason,size_t slot=kNativePcPageRows) noexcept {
    last_failure_=reason;failure_slot_=slot;return false;
  }
  template<class Read>
  bool SlotStillOwned(size_t i,bool label,Read& read) const {
    if(i>=kNativePcPageRows || !OwnerStillLive(read) ||
       !OriginalPcOwnerStillOwned(groups_[i<3u?0u:1u],read))return false;
    return label ? OriginalPcOwnerStillOwned(rows_[i],read) &&
                       OriginalPcTextSlotStillOwned(labels_[i],read) :
                   OriginalPcTextSlotStillOwned(values_[i],read);
  }
  template<class Read,class Find>
  bool Capture(uint32_t owner,Read& read,Find& find) {
    const auto root=ReadOriginalWidget(owner,read);
    if(!root || (root->definition!=kSettingsDefinition && root->definition!=kFrontendSettingsDefinition))return Fail("settings root identity");
    const auto resource=WidgetWord(owner,124,read);
    if(!resource || !*resource)return Fail("settings root resource");
    const auto game=find(owner,WidgetSymbol("gameOptions"));
    const auto audio=find(owner,WidgetSymbol("audioOptions"));
    if(!game || game->definition!=kGameSettingsDefinition)return Fail("gameOptions identity");
    if(!audio || audio->definition!=0xDD663BE3u)return Fail("audioOptions identity");
    if(game->parent!=owner || audio->parent!=owner)return Fail("settings group ancestry");
    const auto root_witness=CaptureOriginalPcOwner(*root,read);
    const auto game_witness=CaptureOriginalPcOwner(*game,read);
    const auto audio_witness=CaptureOriginalPcOwner(*audio,read);
    if(!root_witness || !game_witness || !audio_witness)return Fail("settings group ownership");
    std::array<OriginalPcOwnerWitness,kNativePcPageRows> rows{};
    constexpr std::array<std::string_view,kNativePcPageRows> label_names{
      "InvXLookTxt","InvYLookTxt","VibrationTxt","MusicVolTxt","SFXVolTxt","DialogVolTxt","SubtitlesTxt"};
    constexpr std::array<std::string_view,kNativePcPageRows> value_names{
      "option1","option2","option3","option1","option2","option3","option4"};
    std::array<OriginalPcTextSlot,kNativePcPageRows> labels,values;
    std::array<uint32_t,2*kNativePcPageRows> objects{};
    for(size_t i=0;i<kNativePcPageRows;++i) {
      const size_t authored=OriginalPcVisualSlot(i,root->definition);
      const auto group=authored<3u?game->object:audio->object;
      const auto row=find(group,WidgetSymbol(label_names[authored]));
      const auto value=find(group,WidgetSymbol(value_names[authored]));
      if(!row || row->definition!=kMenuItemTemplate || row->parent!=group)
        return Fail("MenuItemTxt identity",i);
      if(!value || value->parent!=group)return Fail("value identity",i);
      const auto row_witness=CaptureOriginalPcOwner(*row,read);
      if(!row_witness)return Fail("MenuItemTxt ownership",i);
      rows[i]=*row_witness;
      const auto label=find(row->object,kTextChild);
      if(!label || label->parent!=row->object)return Fail("label identity",i);
      auto l=CaptureOriginalPcTextSlot(*label,true,read);
      auto v=CaptureOriginalPcTextSlot(*value,false,read);
      if(!l)return Fail("label text ABI or storage",i);
      if(!v)return Fail("value text ABI or visibility",i);
      objects[2*i]=l->id.object;objects[2*i+1]=v->id.object;
      labels[i]=std::move(*l);values[i]=std::move(*v);
    }
    std::sort(objects.begin(),objects.end());
    if(std::adjacent_find(objects.begin(),objects.end())!=objects.end())return Fail("duplicate text object");
    root_=*root_witness;groups_={*game_witness,*audio_witness};rows_=rows;
    labels_=std::move(labels);values_=std::move(values);owner_=owner;resource_=*resource;
    return true;
  }
  uint32_t owner_=0,resource_=0;
  OriginalPcOwnerWitness root_{};
  std::array<OriginalPcOwnerWitness,2> groups_{};
  std::array<OriginalPcOwnerWitness,kNativePcPageRows> rows_{};
  std::array<OriginalPcTextSlot,kNativePcPageRows> labels_{},values_{};
  std::array<bool,kNativePcPageRows> value_modified_{};
  const char* last_failure_="none";
  size_t failure_slot_=kNativePcPageRows;
};
} // namespace hulk::eor::ui
