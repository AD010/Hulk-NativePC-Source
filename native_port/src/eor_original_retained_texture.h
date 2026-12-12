#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// USA 82870A68..82870BE4: r3=device, r4=slot, r5=texture.
// r5==0 branches over all six fetch writes (82870AEC..82870B68)
// and still stores zero at device+0x3100+4*slot (82870B70).
// The GPU continues to see the retained fetch, NOT the null CPU pointer.
// The prior actual owner is a candidate only; its live header, exact
// descriptor and archive or same-frame Resolve ownership must be proved.
using RetainedTextureWords=std::array<uint32_t,6>;
struct RetainedTextureSlotSnapshot {
  uint32_t object=0;
  RetainedTextureWords fetch{};
};
struct RetainedTextureBinding {
  uint32_t object=0;
  RetainedTextureWords fetch{},header{};
  bool operator==(const RetainedTextureBinding&) const noexcept=default;
};
inline constexpr uint32_t kOriginalSetTextureAddress=0x82870a68u;
inline constexpr size_t kOriginalSetTextureBytes=0x17cu;
inline constexpr uint64_t kOriginalSetTextureFingerprint=0xee015dfb39ec3dedull;
template<class Read> bool OriginalSetTextureBodyMatches(Read&& read) noexcept {
  std::array<std::byte,kOriginalSetTextureBytes> bytes{};
  if(!read(kOriginalSetTextureAddress,bytes.data(),bytes.size()))return false;
  uint64_t h=0xcbf29ce484222325ull;
  for(auto b:bytes)h=(h^std::to_integer<uint8_t>(b))*0x100000001b3ull;
  return h==kOriginalSetTextureFingerprint;
}
inline constexpr bool RetainedTextureFetchValid(const RetainedTextureWords& f) noexcept {
  return (f[0]&3u)==2u && (((f[1]|f[5])>>12u)&0x1ffffu);
}
inline constexpr uint32_t RetainedTextureWord(const std::byte* p) noexcept {
  uint32_t result=0;
  for(size_t i=0;i<4;++i)result=(result<<8u)|std::to_integer<uint8_t>(p[i]);
  return result;
}
template<class Read> std::optional<RetainedTextureWords> ReadRetainedTextureHeader(
    uint32_t object,Read&& read) noexcept {
  if(!object || (object&3u) || uint64_t(object)+52u>0x100000000ull)return {};
  std::array<std::byte,24> bytes{};
  if(!read(object+28u,bytes.data(),bytes.size()))return {};
  RetainedTextureWords words{};
  for(size_t i=0;i<words.size();++i)words[i]=RetainedTextureWord(bytes.data()+4*i);
  return words;
}
// Authenticate a currently-bound XDK texture object from the exact six fetch words
// copied into the same Draw's device shadow. This does not infer an archive hash:
// it proves only object+0x1c ownership of the descriptor we are about to decode.
template<class Read> bool OriginalTextureObjectHeaderMatchesFetch(
    uint32_t object,const RetainedTextureWords& fetch,Read&& read) noexcept {
  if(!RetainedTextureFetchValid(fetch))return false;
  const auto header=ReadRetainedTextureHeader(object,read);
  return header && *header==fetch;
}
template<class Read> std::optional<RetainedTextureSlotSnapshot> ReadRetainedTextureSlot(
    uint32_t device,uint32_t slot,Read&& read) noexcept {
  if(!device || (device&3u) || slot>=16u || uint64_t(device)+0x3140u>0x100000000ull)return {};
  std::array<std::byte,4> object{};
  std::array<std::byte,24> bytes{};
  if(!read(device+0x3100u+4u*slot,object.data(),object.size()) ||
     !read(device+0x480u+24u*slot,bytes.data(),bytes.size()))return {};
  RetainedTextureSlotSnapshot result{RetainedTextureWord(object.data())};
  for(size_t i=0;i<result.fetch.size();++i)result.fetch[i]=RetainedTextureWord(bytes.data()+4*i);
  return result;
}
// Caller serializes these short operations, never the original PPC call.
// Any overlapping setter on a slot invalidates its candidate. Device or
// address-space changes invalidate every observation. No guest writes.
class OriginalRetainedTextureHistory {
 public:
  struct Call {
    uint64_t epoch=0,serial=0;
    uint32_t device=0,slot=0;
    std::optional<RetainedTextureBinding> candidate;
  };
  void Reset() noexcept {slots_={};base_=nullptr;device_=0;if(epoch_!=UINT64_MAX)++epoch_;}
  Call Begin(const void* base,uint32_t device,uint32_t slot,uint32_t next,
      const std::optional<RetainedTextureSlotSnapshot>& before,
      const std::optional<RetainedTextureWords>& header) noexcept {
    if(!base || !device || slot>=slots_.size() || epoch_==UINT64_MAX)return {};
    if(base_!=base || device_!=device) {Reset();base_=base;device_=device;}
    auto& s=slots_[slot];
    if(s.serial==UINT64_MAX || s.active==UINT32_MAX){Reset();return {};}
    Call call{epoch_,++s.serial,device,slot,{}};
    if(s.active++) {s.conflict=true;s.retained.reset();return call;}
    s.conflict=false;
    if(!next && before && RetainedTextureFetchValid(before->fetch)) {
      if(before->object && header && (*header)[2]==before->fetch[2])
        call.candidate=RetainedTextureBinding{before->object,before->fetch,*header};
      else if(!before->object && s.retained && s.retained->fetch==before->fetch)
        call.candidate=s.retained;
    }
    s.retained.reset();
    return call;
  }
  void Finish(const void* base,const Call& call,
      const std::optional<RetainedTextureSlotSnapshot>& after) noexcept {
    if(!call.epoch || call.epoch!=epoch_ || base!=base_ || call.device!=device_ ||
       call.slot>=slots_.size())return;
    auto& s=slots_[call.slot];
    if(!s.active || !call.serial || call.serial>s.serial)return;
    --s.active;
    if(s.active || s.conflict || call.serial!=s.serial || !call.candidate ||
       !after || after->object || after->fetch!=call.candidate->fetch)return;
    s.retained=call.candidate;
  }
  std::optional<RetainedTextureBinding> Find(const void* base,uint32_t device,uint32_t slot,
      const RetainedTextureWords& fetch) const noexcept {
    if(!base || base!=base_ || device!=device_ || slot>=slots_.size())return {};
    const auto& s=slots_[slot];
    if(s.active || s.conflict || !s.retained || s.retained->fetch!=fetch)return {};
    return s.retained;
  }
 private:
  struct Slot {
    uint64_t serial=0;
    uint32_t active=0;
    bool conflict=false;
    std::optional<RetainedTextureBinding> retained;
  };
  std::array<Slot,16> slots_{};
  const void* base_=nullptr;
  uint32_t device_=0;
  uint64_t epoch_=1;
};
// A source-proven retained candidate is not itself a usable image. Keep the
// null software pointer until the existing physical-image capture and frame
// cache have actually admitted the image. Never replace a live nonzero slot.
// The caller supplies a candidate only after the exact SetTexture history,
// six fetch words and current object header have been authenticated.
template<class Capture>
auto CaptureOriginalRuntimePixelBinding(uint32_t& bound,uint16_t& retained_mask,
    uint32_t slot,uint32_t retained_object,Capture&& capture)
    -> decltype(capture(uint32_t{})) {
  if(slot>=16u)return {};
  const uint32_t object=bound?bound:retained_object;
  if(!object)return {};
  auto image=capture(object);
  if(image && !bound) {
    bound=object;
    retained_mask|=uint16_t(1u<<slot);
  }
  return image;
}
} // namespace hulk::eor::xdk
