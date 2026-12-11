#pragma once
#include "eor_xdk_guest_constants.h"
#include "eor_engine_material_pass.h"
#include "eor_engine_material_textures.h"
#include "eor_engine_texture_identity.h"
#include "eor_particle_texture_assets.h"
#include <algorithm>
#include <map>
#include <vector>

namespace hulk::eor::xdk {
using OriginalPixelTextureKeys = std::array<uint32_t,16>;
using OriginalRawTextureWrappers = std::array<uint32_t,16>;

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
  if(!read && count)return {};
  return native::ReadEngineSamplerWrites(table,first,count,
      [&](uint32_t address,std::byte* data,size_t size){return read(base,address,data,size);});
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
      Entry entry{state,*tables};
      // Read the render-state records at the actual setter invocation,
      // not once per Draw. Later Draws only match this bounded witness
      // against the current pass/stages and the real fixed-state snapshot.
      if(state && state<=512u) {
        const uint64_t start=uint64_t((*tables)[0])+uint64_t(state-1u)*92u;
        DepthWitness depth{};
        if(start+depth.record.size()<=0x100000000ull &&
           read(base,uint32_t(start),depth.record.data(),depth.record.size()) &&
           depth.record[88]!=std::byte{}) {
          const auto reader=[&](uint32_t address,std::byte* data,size_t size) {
            return read(base,address,data,size);
          };
          const auto device=native::ReadOriginalEorRenderDevice(reader);
          if(device) {
            const auto dsv=native::ReadNativeDepthSourceWord(uint64_t(*device)+0x30a8u,reader);
            if(dsv) {
              const auto writes=native::ReadEngineDepthWrites(context,depth.record,*device,*dsv!=0u,reader);
              if(writes && writes->fields) {
                depth.device=*device;depth.writes=*writes;
                entry.depth=depth;
              }
            }
          }
        }
      }
      try {entries_.emplace(context,std::move(entry));}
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
  std::optional<native::NativeDepthWrites> FindDepthWrites(void* base,uint32_t context,
      uint32_t state,uint32_t device,const std::array<std::byte,92>& record,
      uint32_t vertex_entry,uint32_t pixel_entry) const noexcept {
    if(!base || base_!=base || !context || !device)return {};
    const auto found=entries_.find(context);
    if(found==entries_.end())return {};
    const auto& entry=found->second;
    if(entry.state!=state || !entry.depth || entry.depth->device!=device ||
       entry.depth->record!=record ||
       uint64_t(entry.tables[1])+8u*std::to_integer<uint32_t>(record[84])!=vertex_entry ||
       uint64_t(entry.tables[2])+8u*std::to_integer<uint32_t>(record[85])!=pixel_entry)return {};
    return entry.depth->writes;
  }
 private:
  using Tables=std::array<uint32_t,3>;
  struct DepthWitness {
    uint32_t device=0;
    std::array<std::byte,92> record{};
    native::NativeDepthWrites writes{};
  };
  struct Entry {uint32_t state=0;Tables tables{};std::optional<DepthWitness> depth{};};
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
inline bool MatchesOriginalRawTextureWrapper(
    uint32_t wrapper,uint32_t bound,ReadGuestBytes read,void* user) noexcept {
  if(!wrapper || !bound || (wrapper&3u) ||
     uint64_t(wrapper)+28u>(uint64_t{1}<<32) || !read)return false;
  std::array<std::byte,4> word{};
  if(!read(user,wrapper+24u,word.data(),word.size()))return false;
  return MaterialWord(word.data())==bound;
}
inline std::optional<OriginalTextureOwner> ReadOriginalTextureOwner(
    uint32_t asset,uint32_t bound,ReadGuestBytes read,void* user) noexcept {
  if(!read || !bound)return {};
  const auto current=native::ObserveEngineTexture(asset,
      [&](uint32_t address,std::byte* data,size_t size){return read(user,address,data,size);});
  const auto& identity=current.identity;
  if(current.status!=native::EngineTextureStatus::Active ||
     identity.resource!=bound || !identity.hash)return {};
  return OriginalTextureOwner{identity.asset,identity.wrapper,identity.resource,identity.hash};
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
    const native::EngineTextureIdentity identity{owner.asset,owner.wrapper,owner.xdk,owner.hash};
    if(std::find(live.begin(),live.end(),identity)!=live.end())return;
    if(live.size()>=8u) {entry.saturated=true;return;}
    // Record the reverse link before publishing a new observation. A
    // failed allocation must not leave an untracked live owner.
    try {
      auto& bounds=assets_[owner.asset];
      if(std::find(bounds.begin(),bounds.end(),owner.xdk)==bounds.end())
        bounds.push_back(owner.xdk);
      live.push_back(identity);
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
      std::erase_if(entry.live,[asset](const native::EngineTextureIdentity& old){return old.asset==asset;});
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
    const auto found=native::FindObservedEngineTexture(bound,it->second.live,
        [&](uint32_t address,std::byte* data,size_t size){return read(user,address,data,size);});
    if(!found)return {};
    return OriginalTextureOwner{found->asset,found->wrapper,found->resource,found->hash};
  }
 private:
  // On allocation failure or unbounded aliasing fail closed until Reset:
  // a missing owner must never make a conflicting resource appear unique.
  struct Entry {std::vector<native::EngineTextureIdentity> live;bool saturated=false;};
  void* base_=nullptr;
  std::map<uint32_t,Entry> owners_;
  std::map<uint32_t,std::vector<uint32_t>> assets_;
};
// Source lifecycle witness: observe the currently published ERTexture
// wrapper after the original load or synchronous mip transition returns.
// No inferred archive identity; Find still revalidates at the exact Draw.
inline void RememberOriginalTextureAsset(uint32_t asset,OriginalTextureOwnerCache& cache,
    ReadGuestBytes read,void* user) noexcept {
  if(!read || !user)return;
  const auto current=native::ObserveEngineTexture(asset,
      [&](uint32_t address,std::byte* data,size_t size){return read(user,address,data,size);});
  const auto& identity=current.identity;
  if(current.status==native::EngineTextureStatus::Active && identity.hash)
    cache.Remember({identity.asset,identity.wrapper,identity.resource,identity.hash},read,user);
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
  for(const auto asset:candidates)
    RememberOriginalTextureAsset(asset,cache,read,user);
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
    OriginalTextureOwners* witnesses=nullptr,
    OriginalRawTextureWrappers* raw_wrappers=nullptr) noexcept {
  OriginalPixelTextureKeys keys{};
  if(witnesses)*witnesses={};
  if(raw_wrappers)*raw_wrappers={};
  OriginalTextureOwners captured{};
  OriginalRawTextureWrappers raw{};
  if (!read || !material || !selector || !parameters) return keys;
  uint16_t requested=0;
  for(size_t slot=0;slot<bound.size();++slot)
    if(bound[slot])requested|=uint16_t(1u<<slot);
  const auto selected=native::ReadEnginePixelTextureParameters(
      material,selector,parameters,[&](uint32_t address,std::byte* data,size_t size){
        return read(user,address,data,size);
      },requested);
  if(!selected)return keys;
  for(size_t slot=0;slot<bound.size();++slot) {
    if(!bound[slot])continue;
    if(selected->asset[slot]) {
      const auto owner=ReadOriginalTextureOwner(selected->asset[slot],bound[slot],read,user);
      if(!owner)continue;
      keys[slot]=owner->hash;
      captured[slot]=*owner;
      continue;
    }
    // Raw-wrapper parameters have no ERTexture asset or archive hash.
    // Retain them only when wrapper+24 is the exact live XDK object in this
    // Draw's sampler slot. The native runtime image reader will separately
    // validate every fetch word and physical byte range.
    if(MatchesOriginalRawTextureWrapper(selected->raw_wrapper[slot],
          bound[slot],read,user))
      raw[slot]=selected->raw_wrapper[slot];
  }
  if(witnesses)*witnesses=captured;
  if(raw_wrappers)*raw_wrappers=raw;
  return keys;
}
// SetTexture(NULL) can retain an actual sampled descriptor while the
// software slot is zero. A separately authenticated retained object may
// be checked against the CURRENT material row, even if it never appeared
// in the archive owner cache. This is a single-slot lookup, not a guess
// at the material or a promotion of the remaining unbound slots.
template<class ReadMaterial>
inline std::optional<OriginalTextureOwner> ReadOriginalMaterialSlotOwner(
    uint32_t slot,uint32_t object,ReadMaterial&& read_material) noexcept {
  if(slot>=16u || !object)return {};
  std::array<uint32_t,16> bound{};
  OriginalTextureOwners owners{};
  bound[slot]=object;
  const auto keys=read_material(bound,&owners);
  const auto& owner=owners[slot];
  if(!keys[slot] || !owner.asset || !owner.wrapper ||
     owner.xdk!=object || owner.hash!=keys[slot])return {};
  return owner;
}
inline OriginalPixelTextureKeys ReadUsaItemPixelTextures(
    const UsaAppliedMaterial& applied, uint32_t pass_context, uint32_t item_descriptor,
    const std::array<uint32_t,16>& bound, ReadGuestBytes read, void* user,
    OriginalTextureOwners* witnesses=nullptr,
    OriginalRawTextureWrappers* raw_wrappers=nullptr) noexcept {
  if(witnesses)*witnesses={};
  if(raw_wrappers)*raw_wrappers={};
  if (!applied.selector || !applied.parameters || applied.context!=pass_context ||
      applied.descriptor!=item_descriptor ||
      applied!=ReadUsaAppliedMaterial(pass_context,item_descriptor,read,user)) return {};
  return ReadUsaMaterialPixelTextures(pass_context,applied.selector,applied.parameters,
      bound,read,user,witnesses,raw_wrappers);
}
} // namespace hulk::eor::xdk
