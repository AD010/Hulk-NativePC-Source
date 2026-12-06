#pragma once
#include "eor_xdk_guest_constants.h"
#include "eor_particle_texture_assets.h"
#include <algorithm>
#include <map>
#include <vector>

namespace hulk::eor::xdk {
using OriginalPixelTextureKeys = std::array<uint32_t,16>;

struct UsaAppliedMaterial {
  uint32_t context=0, descriptor=0, selector=0, parameters=0;
  bool operator==(const UsaAppliedMaterial&) const = default;
};

inline uint32_t MaterialWord(const std::byte* p) noexcept {
  return uint32_t(std::to_integer<uint8_t>(p[0]))<<24 |
         uint32_t(std::to_integer<uint8_t>(p[1]))<<16 |
         uint32_t(std::to_integer<uint8_t>(p[2]))<<8 |
         uint32_t(std::to_integer<uint8_t>(p[3]));
}

// The pinned USA 825F84C0 loop executes a byte-sized COUNT of 4-byte
// sampler STATE records, not a list of unique sampled shader resources.
// Repeated state writes to the same slot are valid; the final live fetch
// registers independently supply the actual state consumed by each Draw.
inline std::optional<uint16_t> ReadUsaPassSamplerSlots(
    uint32_t table,uint32_t first,uint32_t count,ReadGuestBytes read,void* base) noexcept {
  if(count>255u || first>65535u)return {};
  if(!count)return uint16_t{0};
  const uint64_t begin=uint64_t(table)+uint64_t(first)*4u;
  if(!read || !table || begin+uint64_t(count)*4u>(uint64_t{1}<<32))return {};
  // Read consecutive records in one guarded operation. The original
  // sparse-reader fallback still checks each exact sampler record.
  std::array<std::byte,255u*4u> records;
  const bool bulk=read(base,static_cast<uint32_t>(begin),records.data(),count*4u);
  uint16_t mask=0;
  for(uint32_t i=0;i<count;++i) {
    std::array<std::byte,4> record{};
    if(!bulk && !read(base,static_cast<uint32_t>(begin+uint64_t(i)*4u),
             record.data(),record.size()))return {};
    const uint32_t slot=std::to_integer<uint8_t>(bulk?records[i*4u]:record[0])&0x7fu;
    if(slot>=16u)return {};
    mask|=uint16_t(1u)<<slot;
  }
  return mask;
}

// Read the actual live shader instance, rather than accepting the context
// stored in an outer TLS frame after another material has run.
inline std::optional<uint32_t> ReadUsaLiveShaderMaterialContext(
    uint32_t instance,uint32_t expected_vtable,ReadGuestBytes read,void* base) noexcept {
  if(!instance || !expected_vtable || !read ||
     uint64_t(instance)+52u>(uint64_t{1}<<32))return {};
  std::array<std::byte,4> word{};
  if(!read(base,instance,word.data(),word.size()) ||
     MaterialWord(word.data())!=expected_vtable ||
     !read(base,instance+48u,word.data(),word.size()))return {};
  const uint32_t context=MaterialWord(word.data());
  if(!context)return {};
  return context;
}

// A single last setter loses the active Font_Main state when another
// material is selected in a nested shader call. Retain bounded per-context
// setter evidence, not old register snapshots or inferred pass indices.
// Require the same live record/stage tables before recovering an older
// observation; a different guest allocation cannot borrow its state.
class OriginalObservedPassHistory {
 public:
  void Remember(void* base,uint32_t context,uint32_t state,
                ReadGuestBytes read) noexcept {
    if(base_!=base) { entries_.clear(); base_=base; }
    if(!base || !context)return;
    // A different material context must never overwrite this witness just
    // because its guest address hashes to the same bucket.
    entries_.erase(context);
    if(entries_.size()>=4096u)return;
    if(const auto tables=ReadTables(base,context,read)) {
      try {entries_.emplace(context,Entry{state,*tables});}
      catch(...) {} // absence is safer than reusing a stale setter
    }
  }
  std::optional<uint32_t> Find(void* base,uint32_t context,
                              ReadGuestBytes read) const noexcept {
    if(!base || base_!=base || !context)return {};
    const auto found=entries_.find(context);
    if(found==entries_.end())return {};
    const auto& entry=found->second;
    const auto tables=ReadTables(base,context,read);
    if(!tables || *tables!=entry.tables)return {};
    // Preserve a genuinely observed invalid state as well, so the caller
    // rejects it rather than falling back to an older shader-method scope.
    return entry.state;
  }
 private:
  using Tables=std::array<uint32_t,3>;
  struct Entry {uint32_t state=0;Tables tables{};};
  static std::optional<Tables> ReadTables(void* base,uint32_t context,
                                         ReadGuestBytes read) noexcept {
    std::array<std::byte,28> bytes{};
    if(!read || uint64_t(context)+140u>(uint64_t{1}<<32) ||
       !read(base,context+112u,bytes.data(),bytes.size()))return {};
    Tables result{MaterialWord(bytes.data()),MaterialWord(bytes.data()+12),
                  MaterialWord(bytes.data()+24)};
    if(!result[0] || !result[1] || !result[2])return {};
    return result;
  }
  void* base_=nullptr;
  std::map<uint32_t,Entry> entries_;
};

// An archive identity is recoverable outside the original material scope
// only by re-reading the SAME ERTexture -> wrapper -> live XDK object.
struct OriginalTextureOwner {
  uint32_t asset=0,wrapper=0,xdk=0,hash=0;
  bool operator==(const OriginalTextureOwner&) const=default;
};
using OriginalTextureOwners=std::array<OriginalTextureOwner,16>;
inline std::optional<OriginalTextureOwner> ReadOriginalTextureOwner(
    uint32_t asset,uint32_t bound,ReadGuestBytes read,void* user) noexcept {
  std::array<std::byte,24> data{};
  std::array<std::byte,4> object{};
  if(!read || !asset || !bound || uint64_t(asset)+data.size()>(uint64_t{1}<<32) ||
     !read(user,asset,data.data(),data.size()) || MaterialWord(data.data())!=0x82070CB8u)return {};
  const auto wrapper=MaterialWord(data.data()+20),hash=MaterialWord(data.data()+12);
  if(!hash || !wrapper || uint64_t(wrapper)+28u>(uint64_t{1}<<32) ||
     !read(user,wrapper+24u,object.data(),object.size()) ||
     MaterialWord(object.data())!=bound)return {};
  return OriginalTextureOwner{asset,wrapper,bound,hash};
}
// Only original lifecycle or real material observations can seed this table.
// Revalidate on lookup. Distinct live ERTexture owners for the same XDK
// object with different resource hashes are ambiguous, never select one.
class OriginalTextureOwnerCache {
 public:
  void Reset() noexcept {owners_.clear();assets_.clear();base_=nullptr;}
  void Remember(const OriginalTextureOwner& owner,ReadGuestBytes read,void* user) noexcept {
    if(!read || !user || !owner.asset || !owner.hash || !owner.xdk)return;
    const auto current=ReadOriginalTextureOwner(owner.asset,owner.xdk,read,user);
    if(!current || *current!=owner)return;
    // Guest VAs and resource hashes are not observation evidence in a
    // different mapped guest address space. Match the other source histories.
    if(base_!=user) {Reset();base_=user;}
    auto it=owners_.find(owner.xdk);
    if(it==owners_.end()) {
      if(owners_.size()>=8192u)return;
      try {it=owners_.try_emplace(owner.xdk).first;}
      catch(...) {return;}
    }
    auto& entry=it->second;
    if(entry.saturated)return;
    // Retain all independently observed live owners. An XDK address can
    // be recycled after a scene/menu transition; ambiguity is a property
    // of the current live owners, not of the address for the whole game.
    auto& live=entry.live;
    // Keep inactive witnesses too: an older owner can become live again
    // without another observed material setter. Find always revalidates.
    if(std::find(live.begin(),live.end(),owner)!=live.end())return;
    if(live.size()>=8u) {entry.saturated=true;return;}
    // Record the reverse link before publishing a new observation. A
    // failed allocation must not leave an untracked live owner.
    try {
      auto& bounds=assets_[owner.asset];
      if(std::find(bounds.begin(),bounds.end(),owner.xdk)==bounds.end())
        bounds.push_back(owner.xdk);
      live.push_back(owner);
    } catch(...) {entry.saturated=true;}
  }
  // Called only at an observed original ERTexture destruction boundary,
  // not on a temporary unload or an active-mip switch. Retire all exact
  // observations of this object, including temporarily inactive ones.
  void ForgetDestroyedAsset(uint32_t asset,void* user) noexcept {
    if(!user || base_!=user || !asset)return;
    const auto links=assets_.find(asset);
    if(links==assets_.end())return;
    for(const auto bound:links->second) {
      const auto it=owners_.find(bound);
      if(it==owners_.end())continue;
      auto& entry=it->second;
      std::erase_if(entry.live,[asset](const OriginalTextureOwner& old){return old.asset==asset;});
      // Saturation means some observations were not recorded. Destruction
      // of one known owner cannot make such an address safe to recover.
      if(entry.live.empty() && !entry.saturated)owners_.erase(it);
    }
    assets_.erase(links);
  }
  std::optional<OriginalTextureOwner> Find(uint32_t bound,ReadGuestBytes read,void* user) const noexcept {
    if(!read || !user || base_!=user)return {};
    const auto it=owners_.find(bound);
    if(it==owners_.end() || it->second.saturated)return {};
    std::optional<OriginalTextureOwner> found;
    for(const auto& old:it->second.live) {
      const auto current=ReadOriginalTextureOwner(old.asset,bound,read,user);
      if(!current)continue;
      // A still-bound asset can change its hash or wrapper in place.
      // Do not ignore an unobserved current identity and falsely make a
      // different owner unique. A newly observed exact identity can
      // supersede an older witness for this same asset.
      if(std::find(it->second.live.begin(),it->second.live.end(),*current)==
         it->second.live.end())return {};
      if(found && found->hash!=current->hash)return {};
      found=current;
    }
    return found;
  }
 private:
  // On allocation failure or unbounded aliasing fail closed until Reset:
  // a missing owner must never make a conflicting resource appear unique.
  struct Entry {std::vector<OriginalTextureOwner> live;bool saturated=false;};
  void* base_=nullptr;
  std::map<uint32_t,Entry> owners_;
  std::map<uint32_t,std::vector<uint32_t>> assets_;
};
// Source lifecycle witness: observe the currently published ERTexture
// wrapper after the original load or synchronous mip transition returns.
// No inferred archive identity; Find still revalidates at the exact Draw.
inline void RememberOriginalTextureAsset(uint32_t asset,OriginalTextureOwnerCache& cache,
    ReadGuestBytes read,void* user) noexcept {
  std::array<std::byte,24> data{};
  std::array<std::byte,4> word{};
  if(!read || !user || !asset || uint64_t(asset)+data.size()>(uint64_t{1}<<32) ||
     !read(user,asset,data.data(),data.size()) || MaterialWord(data.data())!=0x82070CB8u)return;
  const auto hash=MaterialWord(data.data()+12),wrapper=MaterialWord(data.data()+20);
  if(!hash || !wrapper || uint64_t(wrapper)+28u>(uint64_t{1}<<32) ||
     !read(user,wrapper+24u,word.data(),word.size()))return;
  const auto bound=MaterialWord(word.data());
  if(bound)cache.Remember({asset,wrapper,bound,hash},read,user);
}
// USA 82687E58: relocation callback receives a handle, not ERTexture.
// The original loads handle+4 before the callback and writes wrapper
// at asset+88, fields +32 and +24. Observe only if that wrapper is
// currently active (asset+20); no inference for inactive mip storage.
struct OriginalTextureRelocation {
  uint32_t asset=0,wrapper=0;
};
inline OriginalTextureRelocation CaptureOriginalTextureRelocation(
    uint32_t handle,ReadGuestBytes read,void* user) noexcept {
  std::array<std::byte,4> word{};
  if(!read || !user || !handle || uint64_t(handle)+8u>(uint64_t{1}<<32) ||
     !read(user,handle+4u,word.data(),word.size()))return {};
  const auto asset=MaterialWord(word.data());
  if(!asset || uint64_t(asset)+92u>(uint64_t{1}<<32) ||
     !read(user,asset,word.data(),word.size()) || MaterialWord(word.data())!=0x82070CB8u ||
     !read(user,asset+88u,word.data(),word.size()))return {};
  const auto wrapper=MaterialWord(word.data());
  if(!wrapper || uint64_t(wrapper)+36u>(uint64_t{1}<<32))return {};
  return {asset,wrapper};
}
inline void RememberOriginalTextureRelocation(OriginalTextureRelocation relocation,
    OriginalTextureOwnerCache& cache,ReadGuestBytes read,void* user) noexcept {
  std::array<std::byte,4> word{};
  if(!read || !user || !relocation.asset || !relocation.wrapper ||
     uint64_t(relocation.asset)+92u>(uint64_t{1}<<32) ||
     !read(user,relocation.asset+88u,word.data(),word.size()) ||
     MaterialWord(word.data())!=relocation.wrapper ||
     !read(user,relocation.asset+20u,word.data(),word.size()) ||
     MaterialWord(word.data())!=relocation.wrapper ||
     uint64_t(relocation.wrapper)+36u>(uint64_t{1}<<32) ||
     !read(user,relocation.wrapper+24u,word.data(),word.size()))return;
  const auto bound=MaterialWord(word.data());
  if(const auto owner=ReadOriginalTextureOwner(relocation.asset,bound,read,user);
     owner && owner->wrapper==relocation.wrapper)cache.Remember(*owner,read,user);
}
// Original particle parameter preparation uses wrappers, not the normal
// item material descriptor. Learn the actual asset -> wrapper -> XDK
// chain here; Find() still validates the current Draw's bound object.
inline void RememberOriginalParticleTextureOwners(uint32_t particle,
    OriginalTextureOwnerCache& cache,ReadGuestBytes read,void* user) noexcept {
  if(!read)return;
  const auto candidates=ReadOriginalParticleTextureAssets(particle,
      [&](uint32_t at,std::byte* bytes,size_t n){return read(user,at,bytes,n);});
  std::array<std::byte,4> word{};
  for(const auto asset:candidates) {
    if(!asset || asset>UINT32_MAX-23u ||
       !read(user,asset+20u,word.data(),word.size()))continue;
    const auto wrapper=MaterialWord(word.data());
    if(!wrapper || wrapper>UINT32_MAX-27u ||
       !read(user,wrapper+24u,word.data(),word.size()))continue;
    const auto bound=MaterialWord(word.data());
    if(const auto verified=ReadOriginalTextureOwner(asset,bound,read,user))
      cache.Remember(*verified,read,user);
  }
}
// 0x825F8A50 passes descriptor[0] and descriptor[2] to 0x825F87B0.
inline UsaAppliedMaterial ReadUsaAppliedMaterial(uint32_t context, uint32_t descriptor,
                                                  ReadGuestBytes read, void* user) noexcept {
  std::array<std::byte,12> words{};
  if (!context || !descriptor || !read || uint64_t(descriptor)+words.size()>(uint64_t{1}<<32) ||
      !read(user,descriptor,words.data(),words.size())) return {};
  return {context,descriptor,MaterialWord(words.data()),MaterialWord(words.data()+8)};
}

// Keep the actual descriptor setter associated with its material context.
// Other nested material setters cannot erase a still-live font descriptor.
// A new pass for the SAME context invalidates it; every recovered descriptor
// is re-read and the texture resolver must still match the actual XDK object.
class OriginalObservedMaterialHistory {
 public:
  void Invalidate(void* base,uint32_t context) noexcept {
    if(base_!=base) {entries_.clear();base_=base;}
    entries_.erase(context);
  }
  void Remember(void* base,uint32_t context,uint32_t descriptor,
                ReadGuestBytes read) noexcept {
    Invalidate(base,context);
    if(!base || !context)return;
    const auto applied=ReadUsaAppliedMaterial(context,descriptor,read,base);
    if(applied.context==context && applied.selector && applied.parameters &&
       entries_.size()<4096u) {
      try {entries_.emplace(context,applied);}
      catch(...) {} // the previous descriptor was already invalidated
    }
  }
  std::optional<UsaAppliedMaterial> Find(void* base,uint32_t context,
                                         ReadGuestBytes read) const noexcept {
    if(!base || base_!=base || !context)return {};
    const auto found=entries_.find(context);
    if(found==entries_.end())return {};
    const auto& entry=found->second;
    if(entry!=ReadUsaAppliedMaterial(context,entry.descriptor,read,base))return {};
    return entry;
  }
 private:
  void* base_=nullptr;
  std::map<uint32_t,UsaAppliedMaterial> entries_;
};

// USA 0x825F87B0 selects a pixel binding row. 0x825F9D48 walks its
// texture groups and 0x82675DD0 binds ERTexture -> wrapper -> XDK texture.
inline OriginalPixelTextureKeys ReadUsaMaterialPixelTextures(
    uint32_t material, uint32_t selector, uint32_t parameters,
    const std::array<uint32_t,16>& bound, ReadGuestBytes read, void* user,
    OriginalTextureOwners* witnesses=nullptr) noexcept {
  OriginalPixelTextureKeys keys{};
  if(witnesses)*witnesses={};
  OriginalTextureOwners captured{};
  if (!read || !material || !selector || !parameters) return keys;
  const auto bytes = [&](uint32_t base, uint64_t offset, auto& out) {
    if (!base || uint64_t(base)+offset+out.size()>uint64_t(UINT32_MAX)+1) return false;
    return read(user,static_cast<uint32_t>(base+offset),out.data(),out.size());
  };
  std::array<std::byte,4> selected{};
  std::array<std::byte,137> context{}; // +99 through +235
  if (!bytes(selector,0,selected) || !bytes(material,99,context)) return keys;
  const auto field = [&](size_t offset) { return MaterialWord(context.data()+offset-99); };
  const uint64_t row = uint64_t(std::to_integer<uint8_t>(context[0]))*field(232)+
                       MaterialWord(selected.data());
  if (row>=field(188)) return keys;
  std::array<std::byte,12> record{};
  if (!bytes(field(184),row*12,record)) return keys;
  const uint64_t first=uint64_t(MaterialWord(record.data()))+std::to_integer<uint8_t>(record[8]);
  const uint32_t groups=std::to_integer<uint8_t>(record[9]);
  if (first+groups>field(164)) return keys;
  for (uint32_t i=0;i<groups;++i) {
    std::array<std::byte,4> group{};
    if (!bytes(field(160),(first+i)*4,group)) return {};
    const uint32_t packed=MaterialWord(group.data());
    const uint32_t first_slot=packed&511u;
    if (first_slot>=bound.size()) continue;
    const uint32_t count=std::min<uint32_t>((packed>>9)&127u,16u-first_slot);
    for (uint32_t j=0;j<count;++j) {
      const uint32_t slot=first_slot+j;
      keys[slot]=0; // a later group overwrites this slot, even for a raw texture
      captured[slot]={};
      if (!bound[slot]) continue;
      std::array<std::byte,4> resource{};
      if(!bytes(parameters,(uint64_t(packed>>16)+j)*16,resource))continue;
      const auto owner=ReadOriginalTextureOwner(MaterialWord(resource.data()),bound[slot],read,user);
      if(!owner)continue;
      keys[slot]=owner->hash;
      captured[slot]=*owner;
    }
  }
  if(witnesses)*witnesses=captured;
  return keys;
}
inline OriginalPixelTextureKeys ReadUsaItemPixelTextures(
    const UsaAppliedMaterial& applied, uint32_t pass_context, uint32_t item_descriptor,
    const std::array<uint32_t,16>& bound, ReadGuestBytes read, void* user,
    OriginalTextureOwners* witnesses=nullptr) noexcept {
  if(witnesses)*witnesses={};
  if (!applied.selector || !applied.parameters || applied.context!=pass_context ||
      applied.descriptor!=item_descriptor ||
      applied!=ReadUsaAppliedMaterial(pass_context,item_descriptor,read,user)) return {};
  return ReadUsaMaterialPixelTextures(pass_context,applied.selector,applied.parameters,bound,read,user,witnesses);
}
} // namespace hulk::eor::xdk
