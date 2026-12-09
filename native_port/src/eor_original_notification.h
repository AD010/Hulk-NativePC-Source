#pragma once
// Source-proven USA EIUINotification ABI. The original PC request is
// translated to the Xbox layout (six words + two list links, not x86's
// seven words + two links). Never call an x86 address in the PPC runtime.
#include "eor_original_pc_page_view.h"

namespace hulk::eor::ui {
inline constexpr uint32_t kNotificationActive=0x82e5a2a4u;
inline constexpr uint32_t kNotificationQueue=0x82e5a2a8u;
inline constexpr uint32_t kNotificationUiManager=0x82e5a43cu;
inline constexpr uint32_t kNotificationVtable=0x82022d00u;
inline constexpr uint32_t kNotificationDefinition=0xadc7b280u;
inline constexpr uint32_t kNotificationBrief=0xe8efd2b7u;
inline constexpr uint32_t kNotificationCreate=0x8234b108u;
inline constexpr uint32_t kNotificationInitialize=0x8234b200u;
inline constexpr uint32_t kNotificationAccept=0x8234b310u;
inline constexpr uint32_t kNotificationDecline=0x8234b350u;
inline constexpr uint32_t kNotificationCommitResponse=0x8234b048u;
inline constexpr uint32_t kNotificationUpdate=0x8234b400u;
inline constexpr uint32_t kNotificationDestroy=0x8234b2b8u;
inline constexpr uint32_t kNotificationEnqueue=0x8234b568u;
inline constexpr uint32_t kNotificationRequestOffset=0x130u;
inline constexpr uint32_t kNotificationResultOffset=0x150u;
inline constexpr uint32_t kNotificationFlagsOffset=0x154u;
static_assert(WidgetSymbol("UIWidget_Notification")==kNotificationDefinition);
static_assert(WidgetSymbol("Brief")==kNotificationBrief);
static_assert(WidgetSymbol("UIWidgetTextVariableIntBruce")==0x595598dcu);
// SHA256 346a7369...b11f0, memory image authenticated against existing
// menu function pins. Includes constructor, allocation/attach, init,
// real input callbacks, callback-before-cleanup and original queue update.
inline constexpr std::array<WidgetCodePin,9> kNotificationPins{{
  {0x8234aeb0u,132,0x0362506d0fbc40deull},
  {kNotificationCreate,248,0xa93d3c54d28498faull},
  {kNotificationInitialize,120,0xd379c193692f431eull},
  {kNotificationAccept,64,0x701f2a863a78ca08ull},
  {kNotificationDecline,60,0x7a2137874b3948eull},
  {kNotificationUpdate,280,0x53c937f5a795fecbull},
  {kNotificationDestroy,84,0xefb0eea646d600f1ull},
  {kNotificationCommitResponse,64,0x195fbf2ee6a3278full},
  {kNotificationEnqueue,224,0x494dea90b91fd690ull},
}};
template<class Read>
bool VerifyOriginalNotificationAbi(Read& read) {
  std::array<uint8_t,280> bytes{};
  for(const auto& pin:kNotificationPins) {
    if(!read(pin.address,bytes.data(),pin.length))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<pin.length;++i)h=(h^bytes[i])*0x100000001b3ull;
    if(h!=pin.fnv)return false;
  }
  return WidgetWord(0x82e1cb58u,0,read)==0x82022cd8u &&
      WidgetWord(0x82e1cb58u,4,read)==0x82125570u &&
      WidgetWord(0x82e1cb6cu,0,read)==0x82022cc4u &&
      WidgetWord(0x82e1cb6cu,4,read)==0x8216fb80u &&
      WidgetWord(kOriginalPcTextVariableIntVtable,440,read)==0x8271ea10u &&
      WidgetWord(kOriginalPcTextVariableIntVtable,448,read)==0x82726308u &&
      WidgetWord(kOriginalPcTextVariableIntVtable,452,read)==0x82726358u &&
      VerifyOriginalPcPageTextAbi(read);
}
struct OriginalNotificationRequest {
  // 0x8234b568 stores r3..r8 at +0..+20, then the list links.
  std::array<uint32_t,8> words{};
  static constexpr OriginalNotificationRequest DesktopExit() noexcept {
    // The PC-only text key F0C1B7AA is absent in the USA group. The native
    // Brief setter supplies the translated PC prompt before Initialize;
    // ID zero deliberately leaves that text unchanged in 8234AF38.
    return {{0u,1u,0u,0x6d795cc6u,0u,0u,0u,0u}};
  }
};
static_assert(sizeof(OriginalNotificationRequest)==32u);
struct OriginalNotificationReply {
  uint32_t result=0;
  bool responded=false,closing=false,callback_called=false;
};
template<class Read>
std::optional<OriginalNotificationReply> ReadOriginalNotificationReply(uint32_t object,Read& read) {
  if(!object || object>UINT32_MAX-kNotificationFlagsOffset-2u)return {};
  const auto result=WidgetWord(object,kNotificationResultOffset,read);
  std::array<uint8_t,3> flags{};
  if(!result || !read(object+kNotificationFlagsOffset,flags.data(),flags.size()) ||
     std::any_of(flags.begin(),flags.end(),[](uint8_t b){return b>1u;}))return {};
  return OriginalNotificationReply{*result,flags[0]!=0,flags[1]!=0,flags[2]!=0};
}
template<class Read>
bool OriginalNotificationRequestMatches(uint32_t object,const OriginalNotificationRequest& request,Read& read) {
  // List links do not identify the active request. The copied six
  // argument words do, including null callback and context.
  for(uint32_t i=0;i<6u;++i)
    if(WidgetWord(object,kNotificationRequestOffset+i*4u,read)!=request.words[i])return false;
  return true;
}
// The original 8234AF38 resolves Brief via native RTTI and calls
// 8271D4B0, which tail-calls 8271D340 for its UTF-16 string. The latter
// reads/writes the inherited string at +496 even on the variable-int class.
template<class Read>
std::optional<std::vector<uint16_t>> ReadOriginalNotificationBrief(uint32_t object,Read& read) {
  const auto id=ReadOriginalWidget(object,read);
  if(!id || id->symbol!=kNotificationBrief || id->definition!=0x595598dcu ||
      WidgetWord(object,0,read)!=kOriginalPcTextVariableIntVtable)return {};
  const auto tagged=WidgetWord(object,496,read);
  if(!tagged)return {};
  std::vector<uint16_t> text;
  if(!*tagged)return text;
  uint32_t ptr=*tagged&~1u;
  if(!(*tagged&1u)) {
    const auto data=WidgetWord(*tagged,0,read);
    if(!data || !*data)return {};
    ptr=*data;
  }
  if(!ptr || (ptr&1u))return {};
  for(uint32_t i=0;i<=255u;++i) {
    if(uint64_t(ptr)+2u*i>UINT32_MAX-1u)return {};
    std::array<uint8_t,2> bytes{};
    if(!read(ptr+2u*i,bytes.data(),bytes.size()))return {};
    const auto unit=uint16_t(uint16_t(bytes[0])<<8|bytes[1]);
    if(!unit)return text;
    if(i==255u)return {};
    text.push_back(unit);
  }
  return {};
}
struct OriginalNotificationOwner {
  OriginalPcOwnerWitness root{};
  OriginalPcOwnerWitness brief{};
  bool initialized=false;
  uint32_t Object() const noexcept {return root.id.object;}
  template<class Read>
  bool RootOwned(Read& read) const {
    return Object() && root.id.definition==kNotificationDefinition &&
        root.vtable==kNotificationVtable &&
        WidgetWord(kNotificationActive,0,read)==Object() &&
        OriginalPcOwnerStillOwned(root,read);
  }
  // The native manager may rebuild the Brief text child without replacing
  // the request. Only the active root and its copied request authorize a
  // response. Text mutation still requires the stricter child witness.
  template<class Read>
  bool RequestOwned(Read& read) const {
    return initialized && RootOwned(read) && OriginalNotificationRequestMatches(
        Object(),OriginalNotificationRequest::DesktopExit(),read);
  }
  // Before Initialize, only the created root is ours. After it, the
  // original manager can recycle that root for another queued request.
  // Destruction must authenticate the copied request too.
  template<class Read>
  bool MayDestroy(Read& read) const {
    return initialized?RequestOwned(read):RootOwned(read);
  }
  template<class Read>
  bool Owned(Read& read) const {
    return MayDestroy(read) && brief.id.parent==Object() &&
        brief.id.symbol==kNotificationBrief && brief.id.definition==0x595598dcu &&
        brief.vtable==kOriginalPcTextVariableIntVtable &&
        OriginalPcOwnerStillOwned(brief,read);
  }
};
// 8234B310/B350 record a result only once; 8234B048 sets the callback
// guard before invocation; 8234B400 then destroys the same active object.
// The native Win32 callback must only run for this owned explicit response.
inline constexpr bool OriginalNotificationMayDeliver(const OriginalNotificationReply& reply) noexcept {
  return reply.responded && !reply.callback_called && !reply.closing && reply.result<=1u;
}
// A native reply already recorded by UI_Notify is authoritative. A
// later host key cannot overwrite or discard it. When we issue the
// original callback ourselves, its observed result must match that key.
inline constexpr bool OriginalNotificationResponseMatches(
    const OriginalNotificationReply& reply,std::optional<bool> issued) noexcept {
  return OriginalNotificationMayDeliver(reply) &&
      (!issued || reply.result==(*issued?0u:1u));
}
inline constexpr bool OriginalNotificationCommitted(const OriginalNotificationReply& reply,uint32_t result) noexcept {
  return result<=1u && reply.result==result && reply.responded && reply.closing && reply.callback_called;
}
} // namespace hulk::eor::ui
