#include "eor_xdk_draw_capture.h"
#include "eor_snapshot_budget.h"
#include "eor_engine_index_allocation.h"
#include <bit>
#include <stdexcept>
#include <algorithm>
#include <utility>
#include <new>

namespace hulk::eor::xdk {
namespace {
uint32_t SourceWord(const std::byte* b) noexcept {
  uint32_t v=0;
  for(unsigned i=0;i<4;++i)v=(v<<8)|std::to_integer<uint8_t>(b[i]);
  return v;
}
}
std::optional<UsaIndexBufferBinding> ReadUsaIndexBufferBinding(
    uint32_t object,ReadGuestBytes read,void* state) noexcept {
  if(!object || !read || uint64_t(object)+32>(uint64_t{1}<<32))return {};
  std::array<std::byte,32> header{};
  if(!read(state,object,header.data(),header.size()))return {};
  // USA DrawIndexedVertices: r22 = device+12436; 8288E5CC..E654 uses
  // flag bit 31 for startIndex*2 or *4, and bits 29..30 for VGT_DMA_SIZE.
  const auto allocation=native::DecodeEngineIndexAllocation(object,
      SourceWord(header.data()),SourceWord(header.data()+24),SourceWord(header.data()+28));
  if(!allocation)return {};
  return UsaIndexBufferBinding{allocation->object,allocation->address,allocation->bytes,
                               allocation->element_bytes,allocation->endian};
}
std::optional<uint32_t> UsaIndexBufferBinding::Read(
    std::span<const std::byte> raw,uint32_t index) const noexcept {
  return native::ReadEngineIndex({object,address,bytes,element_bytes,endian},raw,index);
}
std::optional<UsaVertexDeclaration> ReadUsaVertexDeclaration(
    uint32_t object,ReadGuestBytes read,void* state) noexcept {
  if(!read)return {};
  return native::ReadEngineVertexDeclaration(object,
      [&](uint32_t address,std::byte* data,size_t size){return read(state,address,data,size);});
}
std::optional<UsaVertexStreamBinding> ReadUsaVertexStreamBinding(
    uint32_t device,uint32_t slot,uint32_t object,ReadGuestBytes read,void* state) noexcept {
  if(!device || !object || slot>=16 || !read || uint64_t(object)+32>(uint64_t{1}<<32) ||
     uint64_t(device)+12544>(uint64_t{1}<<32))return {};
  std::array<std::byte,8> resource{},bound{};
  std::byte stride{};
  // SetStreamSource 8287E674..E6B0 adds the byte offset to the tagged
  // address and subtracts it from the encoded length. GetStreamSource
  // 8287E7A4..E7E8 reads the same reverse-numbered slot and stride / 4.
  if(!read(state,object+24,resource.data(),8) ||
     !read(state,device+(239-slot)*8,bound.data(),8) ||
     !read(state,device+12528+slot,&stride,1))return {};
  const uint32_t tagged=SourceWord(resource.data()),source_size=SourceWord(resource.data()+4);
  const uint32_t physical=SourceWord(bound.data()),bound_size=SourceWord(bound.data()+4);
  constexpr uint32_t length_mask=0x03fffffcu; // 24-bit size in DWORDs at bits 2..25
  const uint32_t address=tagged&~3u,bytes=source_size&length_mask,length=bound_size&length_mask;
  if((tagged&3u)!=3 || !address || length>bytes || !length || !std::to_integer<uint8_t>(stride) ||
     (source_size&~length_mask)!=(bound_size&~length_mask) ||
     uint64_t(address)+bytes>(uint64_t{1}<<32))return {};
  const auto offset=bytes-length;
  const auto effective=tagged+offset;
  // PPC srwi/addi/rlwinm (mask bit 19)/clrlwi at 8287E688..E6A8.
  const uint32_t expected=(effective&0x1fffffffu)+(((effective>>20)+512u)&0x1000u);
  if(physical!=expected)return {};
  return UsaVertexStreamBinding{object,address,bytes,offset,length,
                                uint32_t(std::to_integer<uint8_t>(stride))*4u};
}
void OriginalGuestBufferSnapshots::ReclaimExpiredVersions() noexcept {
  auto end=std::remove_if(retired_.begin(),retired_.end(),[this](const auto& entry){
    if(!entry.first.expired())return false;
    retained_bytes_-=entry.second;
    return true;
  });
  retired_.erase(end,retired_.end());
}
std::shared_ptr<const OriginalGuestBufferBytes>
OriginalGuestBufferSnapshots::Capture(
    uint32_t object,uint32_t address,uint32_t bytes,
    ReadGuestBytes reader,void* reader_state) {
  if(!object || !address || !reader || bytes<6 || bytes>(8u<<20) ||
     bytes>budget_ || uint64_t(address)+bytes>uint64_t(UINT32_MAX)+1u)
    return {};
  stats_.max_request_bytes=std::max(stats_.max_request_bytes,bytes);
  const auto key=std::make_tuple(object,address,bytes);
  const auto prior=latest_.find(key);
  // A brand new allocation cannot reuse any retained version. Do not
  // allocate scratch or read megabytes from guest memory when there
  // is no budget left to retain this new allocation.
  if(prior==latest_.end() && bytes>budget_-retained_bytes_) {
    ReclaimExpiredVersions();
    if(!ReclaimUnusedSnapshotEntries(latest_,prior,retained_bytes_,budget_,bytes))return {};
  }
  // Recover the previous Present's immutable version only after a full
  // live byte comparison. Node transfer allocates and copies no payload.
  // Budget admission above is identical to any new current-frame owner.
  if(prior==latest_.end() && compare_) {
    const auto old=previous_.find(key);
    if(old!=previous_.end()) {
      ++stats_.compare_requests;stats_.compare_bytes+=bytes;
      const auto equal=compare_(reader_state,address,old->second->bytes.data(),bytes);
      if(!equal) {previous_.erase(old);return {};}
      if(*equal) {
        auto inserted=latest_.insert(previous_.extract(old));
        retained_bytes_+=bytes;
        ++stats_.reuse_hits;
        return inserted.position->second;
      }
      previous_.erase(old);
    }
  }
  // Compare committed guest pages directly to the immutable prior
  // revision. A failed comparison must never accept an older snapshot.
  if(prior!=latest_.end() && compare_) {
    ++stats_.compare_requests;stats_.compare_bytes+=bytes;
    const auto equal=compare_(reader_state,address,prior->second->bytes.data(),bytes);
    if(!equal)return {};
    if(*equal){++stats_.reuse_hits;return prior->second;}
  }
  scratch_.resize(bytes);
  // Failed/partial reads cannot fall back to an older cached revision.
  ++stats_.read_requests;stats_.read_bytes+=bytes;
  if(!reader(reader_state,address,scratch_.data(),bytes))return {};
  if(prior!=latest_.end() && prior->second->bytes==scratch_) {
    ++stats_.reuse_hits;return prior->second;
  }
  // Charge only LIVE immutable versions. A dynamic Xbox vertex/index
  // allocation can be rewritten hundreds of times during one Present.
  // Once its preceding version is no longer referenced by ANY captured
  // Draw (the cache is its only owner), replacing that version must reclaim
  // its budget. Otherwise after only 64 MiB of cumulative rewrites every
  // later genuine Draw loses its original buffer bytes, despite memory
  // actually having been released on insert_or_assign.
  //
  // A version held by an earlier Draw is NEVER reclaimed: both generations
  // must remain alive and count toward the fixed per-Present memory budget.
  const size_t recyclable =
      prior!=latest_.end() && prior->second.use_count()==1
          ? prior->second->bytes.size() : 0u;
  if(recyclable>retained_bytes_)return {};
  if(bytes>budget_-(retained_bytes_-recyclable)) {
    ReclaimExpiredVersions();
    if(!ReclaimUnusedSnapshotEntries(latest_,prior,retained_bytes_,budget_,bytes,recyclable))return {};
  }
  // Complete the new snapshot before replacing a cached version. Allocation
  // failure must preserve the previous valid revision and budget unchanged.
  auto next=std::make_shared<OriginalGuestBufferBytes>();
  next->guest_object=object;
  next->guest_address=address;
  next->guest_size=bytes;
  // Transfer the completed byte-exact read rather than copy the entire
  // original allocation a second time. Repeated unchanged reads still
  // reuse scratch; a failed read never publishes or mutates a revision.
  next->bytes.swap(scratch_);
  if(prior!=latest_.end()) {
    if(!recyclable)retired_.emplace_back(prior->second,prior->second->bytes.size());
    prior->second=next;
  } else latest_.emplace(key,next);
  retained_bytes_=retained_bytes_-recyclable+bytes;
  ++stats_.published_versions;
  return next;
}
void OriginalGuestBufferSnapshots::BeginFrame() noexcept {
  stats_={};
  // Cache only one prior epoch, and retain at most 16 MiB extra on
  // low-memory systems. Earlier queued Draws own their own revisions.
  previous_.clear();
  if(compare_) {
    previous_.swap(latest_);
    size_t remaining=std::min<size_t>(budget_,16u<<20);
    for(auto it=previous_.begin();it!=previous_.end();) {
      const auto bytes=it->second->bytes.size();
      if(bytes>remaining)it=previous_.erase(it);
      else {remaining-=bytes;++it;}
    }
  }
  latest_.clear();
  retired_.clear();
  retained_bytes_=0;
  scratch_.clear();
}
void OriginalGuestBufferSnapshots::Reset() noexcept {
  stats_={};
  previous_.clear();
  latest_.clear();
  retired_.clear();
  retained_bytes_=0;
  scratch_.clear();
}

std::optional<OriginalXdkClearF> CaptureOriginalXdkClearF(
    const std::array<uint32_t,8>& gpr,double f1,
    ReadGuestBytes reader,void* guest_base) noexcept {
  // Hulk USA XDK ClearF is not the outer Clear (which calls ClearF):
  // r3=device, r4=flags RT0..3/DEPTH/STENCIL, r5=RECT*,
  // r6=float4* color, f1=Z, r8=stencil.
  if(!reader || !guest_base || !gpr[0] ||
     (gpr[1] & 0x3fu)==0 || (gpr[1] & ~0x3fu)!=0)
    return std::nullopt;
  OriginalXdkClearF out{};
  out.flags=gpr[1];
  out.stencil=static_cast<uint8_t>(gpr[5]);
  if((out.flags & 0x10u) && (!std::isfinite(f1) || f1<0.0 || f1>1.0))
    return std::nullopt;
  if(std::isfinite(f1))out.depth=static_cast<float>(f1);
  const auto be32=[](const std::byte* raw) noexcept -> uint32_t {
    return (uint32_t(std::to_integer<uint8_t>(raw[0]))<<24)|
           (uint32_t(std::to_integer<uint8_t>(raw[1]))<<16)|
           (uint32_t(std::to_integer<uint8_t>(raw[2]))<<8)|
            uint32_t(std::to_integer<uint8_t>(raw[3]));
  };
  if(gpr[2]) {
    if(gpr[2]&3u || uint64_t(gpr[2])+16>uint64_t(UINT32_MAX)+1)
      return std::nullopt;
    std::array<std::byte,16> raw{};
    if(!reader(guest_base,gpr[2],raw.data(),raw.size()))
      return std::nullopt;
    out.has_rect=true;
    for(size_t i=0;i<4;++i)
      out.rect[i]=std::bit_cast<int32_t>(be32(raw.data()+4*i));
    if(out.rect[2]<=out.rect[0] || out.rect[3]<=out.rect[1])
      return std::nullopt;
  }
  // The color pointer is not an input to a depth/stencil-only clear.
  // Never reject that operation based on an unused r6 value.
  if((out.flags&0x0fu) && gpr[3]) {
    if(gpr[3]&3u || uint64_t(gpr[3])+16>uint64_t(UINT32_MAX)+1)
      return std::nullopt;
    std::array<std::byte,16> raw{};
    if(!reader(guest_base,gpr[3],raw.data(),raw.size()))
      return std::nullopt;
    out.has_color=true;
    for(size_t i=0;i<4;++i) {
      const float f=std::bit_cast<float>(be32(raw.data()+i*4));
      if(!std::isfinite(f))return std::nullopt;
      out.color[i]=f;
    }
  }
  // Any active original color target needs an actual 4-float clear color.
  if((out.flags & 0x0fu) && !out.has_color)return std::nullopt;
  return out;
}
// Verified USA Resolve 0x828897F8: original AOT host 0x141D58D33..0x141D58D78
// reads two BE signed destination POINT words at r7; host
// 0x141D594B4..0x141D59575 reads four BE RECT words at r5.
// Snapshot the arguments before the guest call can mutate their storage.
std::optional<OriginalResolveRegion> CaptureOriginalColorResolveRegion(
    const std::array<uint32_t,8>& gpr,ReadGuestBytes read,void* state) noexcept {
  // Selector 4 uses the same verified RECT/POINT ABI as color.
  // #284: USA 8263BA08 -> 828897F8 passes BOTH pointers for depth.
  if(!read || gpr[1]>4u || !gpr[3] || gpr[5] || gpr[6])return {};
  OriginalResolveRegion region{};
  auto read_words=[&](uint32_t address,auto& words) {
    if(!address)return true;
    if(address&3u || uint64_t(address)+words.size()*4u>(uint64_t{1}<<32))return false;
    std::array<std::byte,16> raw{};
    if(!read(state,address,raw.data(),words.size()*4u))return false;
    for(size_t i=0;i<words.size();++i)words[i]=std::bit_cast<int32_t>(SourceWord(raw.data()+i*4));
    return true;
  };
  if(!read_words(gpr[2],region.source) || !read_words(gpr[4],region.destination))return {};
  return region;
}
std::optional<IndexedXdkCall> DecodeOriginalIndexedXdkCall(const RawDraw& call) {
  // Method 0x8288E318 is the exact SHA-pinned USA XDK DrawIndexedVertices
  // implementation; the other r8-r10 fields are caller-volatiles, NOT
  // additional method parameters. Do not treat raw r3 as a Vulkan handle.
  if(call.kind!=Kind::DrawIndexedVertices || call.function!=0x8288E318u ||
     !call.gpr[0] || !call.gpr[1] || !call.gpr[4] ||
     call.lr<0x82000000u || call.lr>=0x84000000u || (call.lr&3u) ||
     uint64_t(call.gpr[3])+call.gpr[4]>UINT32_MAX)
    return std::nullopt;
  // Source engine ownership supplies the actual count on the recovered
  // 82667648 path. Keep the XDK arguments only as a transitional cross-check.
  if(const auto& e=call.original_geometry_wrapper;e && e->element_count) {
    if(e->screen_quad || e->point_list || !e->index ||
       call.lr!=0x826676A8u || e->device!=call.gpr[0] ||
       call.gpr[1]!=4u || call.gpr[2] || call.gpr[3] ||
       e->element_count!=call.gpr[4])return {};
    return IndexedXdkCall{call.function,call.lr,e->device,4u,0u,e->element_count,0};
  }
  return IndexedXdkCall{call.function,call.lr,call.gpr[0],call.gpr[1],
                        call.gpr[3],call.gpr[4],
                        std::bit_cast<int32_t>(call.gpr[2])};
}
std::optional<VerticesXdkCall> DecodeOriginalVerticesXdkCall(const RawDraw& call) {
  if(call.kind!=Kind::DrawVertices || call.function!=0x8288DF30u ||
     !call.gpr[0] || !call.gpr[1] || !call.gpr[3] ||
     call.lr<0x82000000u || call.lr>=0x84000000u || (call.lr&3u) ||
     uint64_t(call.gpr[2])+call.gpr[3]>UINT32_MAX)
    return std::nullopt;
  if(const auto& e=call.original_geometry_wrapper;e && e->element_count) {
    if(e->screen_quad==e->point_list || e->index ||
       call.lr!=(e->screen_quad?0x8268BFE4u:0x82667718u) ||
       e->device!=call.gpr[0] || call.gpr[1]!=(e->screen_quad?6u:1u) ||
       call.gpr[2] || e->element_count!=call.gpr[3])return {};
    return VerticesXdkCall{call.function,call.lr,e->device,
                           e->screen_quad?6u:1u,0u,e->element_count};
  }
  return VerticesXdkCall{call.function,call.lr,call.gpr[0],call.gpr[1],
                         call.gpr[2],call.gpr[3]};
}
std::optional<uint32_t> ReadUsaInlineFontOwner(
    const RawDraw& call,uint32_t wrapper,uint32_t sp,uint32_t wrapper_entry_lr,
    ReadGuestBytes read,void* state,bool observed_wrapper_entry) {
  if(!read || !wrapper || call.kind!=Kind::EndVertices ||
     call.function!=0x8288D8F8u || call.lr!=0x82676344u ||
     !call.observed_vs_matrices || !call.gpr[0])return {};
  const auto& live=*call.observed_vs_matrices;
  if(live.original_guest_device!=call.gpr[0] ||
     !live.original_vertex_declaration_guest_object)return {};
  const auto word=[&](uint32_t object,uint32_t offset)->std::optional<uint32_t>{
    std::array<std::byte,4> bytes{};
    if(!object || uint64_t(object)+offset+4u>(uint64_t{1}<<32) ||
       !read(state,object+offset,bytes.data(),bytes.size()))return {};
    return SourceWord(bytes.data());
  };
  const auto ref=word(wrapper,12u),count=word(wrapper,32u);
  const auto dwords=word(call.gpr[0],13456u),payload=word(call.gpr[0],13448u);
  if(!ref || *ref<=200u || !count || !*count || *count>65535u ||
     *count%4u || !dwords || *dwords!=*count*6u || !payload || !*payload ||
     word(wrapper,0u)!=call.gpr[0] || word(wrapper,28u)!=13u ||
     word(wrapper,36u)!=24u ||
     word(*ref,0u)!=live.original_vertex_declaration_guest_object)return {};
  const uint32_t instance=*ref-200u;
  if(word(instance,0u)!=0x8206ED6Cu ||
     !ProvenUsaEorShaderMethodVtablePair(0x8266A0C0u,0x8206ED6Cu))return {};
  const auto decl=ReadUsaVertexDeclaration(live.original_vertex_declaration_guest_object,read,state);
  if(!decl || !decl->font_main_elements)return {};
  const bool stack_header=sp && sp<=UINT32_MAX-96u &&
      word(sp,0u)==sp+96u && word(sp,88u)==0x8266A0B8u;
  const auto stack_count=stack_header?word(sp,176u):std::nullopt;
  if(stack_count && *stack_count!=*count/4u)return {};
  // A real entry hook provides the wrapper argument even when AOT did
  // not materialize the outer LR. In that case independently verify the
  // original inner call instruction, in addition to the device, count,
  // allocation, vtable and live declaration checked above. A raw r31
  // candidate cannot use this route. A conflicting readable stack count
  // has already been rejected.
  constexpr uint32_t caller=0x82676340u,target=0x8288D8F8u;
  constexpr uint32_t bl=0x48000001u|((target-caller)&0x03fffffcu);
  const bool entry_with_exact_call=observed_wrapper_entry && word(caller,0u)==bl;
  if(wrapper_entry_lr!=0x8266A0B8u &&
     (!stack_count || *stack_count!=*count/4u) && !entry_with_exact_call)return {};
  return instance;
}
std::optional<UsaInlineFontWitness> RecoverUsaInlineFontScopeWitness(
    const RawDraw& draw,uint32_t live_stack,ReadGuestBytes read,void* state,
    bool reauthenticate_live_pass) {
  if(!read || !HasCurrentUsaInlineFontMethodScope(draw))return {};
  const auto& owner=*draw.original_engine_shader_method;
  const auto& live=*draw.observed_vs_matrices;
  // A host-local wrapper can hide its owner before the pass snapshot is
  // complete. Recover the actual method instance first. A missing stage
  // observation is not a conflicting observation: reject known mismatches
  // and let RecoverOriginalFontWrapperScope re-read the exact live pass.
  // The immediate source-pass repair path may recover geometry ownership
  // from the independently verified method even when its cached pass is
  // stale. It must then re-read the live material and authenticate BOTH
  // currently bound stages before authorizing any Draw.
  if(!reauthenticate_live_pass &&
     ((owner.original_pass_vs_xdk_guest_object &&
       owner.original_pass_vs_xdk_guest_object!=live.original_vs_guest_object) ||
      (owner.original_pass_ps_xdk_guest_object &&
       owner.original_pass_ps_xdk_guest_object!=live.original_ps_guest_object)))return {};
  const auto word=[&](uint64_t at)->std::optional<uint32_t> {
    std::array<std::byte,4> bytes{};
    if(at>UINT32_MAX-3u || !read(state,static_cast<uint32_t>(at),bytes.data(),bytes.size()))return {};
    return SourceWord(bytes.data());
  };
  const uint32_t instance=owner.original_shader_instance_guest;
  const auto declaration=live.original_vertex_declaration_guest_object;
  if(!declaration || word(instance)!=0x8206ED6Cu ||
     word(uint64_t(instance)+200u)!=declaration)return {};
  const auto layout=ReadUsaVertexDeclaration(declaration,read,state);
  if(!layout || !layout->font_main_elements)return {};
  const auto dwords=word(uint64_t(draw.gpr[0])+13456u);
  const auto payload=word(uint64_t(draw.gpr[0])+13448u);
  if(!dwords || !*dwords || *dwords%24u || *dwords/24u>65535u/4u ||
     !payload || !*payload)return {};
  const bool stack_header=live_stack && live_stack<=UINT32_MAX-176u &&
      word(live_stack)==live_stack+96u &&
      word(uint64_t(live_stack)+88u)==0x8266A0B8u;
  const auto count=stack_header?word(uint64_t(live_stack)+176u):std::nullopt;
  if(count && *count!=*dwords/24u)return {};
  constexpr uint32_t caller=0x82676340u,target=0x8288D8F8u;
  constexpr uint32_t bl=0x48000001u|((target-caller)&0x03fffffcu);
  if(!count && word(caller)!=bl)return {};
  // No wrapper pointer is invented. The existing material-pass recovery
  // re-reads the live instance context and verifies the bound VS/PS.
  return UsaInlineFontWitness{instance,0u,stack_header?live_stack:0u,0u};
}
std::optional<UsaInlineFontAncestorWitness> RecoverUsaInlineFontAncestorWitness(
    const RawDraw& draw,uint32_t live_stack,
    std::span<const OriginalEorShaderMethodAtDraw> active_scopes,
    ReadGuestBytes read,void* state) {
  if(active_scopes.empty() || active_scopes.size()>16u || !draw.observed_vs_matrices)return {};
  RawDraw probe{};
  probe.kind=draw.kind;probe.function=draw.function;probe.lr=draw.lr;
  probe.gpr=draw.gpr;probe.observed_vs_matrices=draw.observed_vs_matrices;
  std::optional<UsaInlineFontAncestorWitness> result;
  for(auto it=active_scopes.rbegin();it!=active_scopes.rend();++it) {
    if(it->original_shader_method_guest!=0x8266A0C0u ||
       it->original_shader_vtable_guest!=0x8206ED6Cu)continue;
    probe.original_engine_shader_method=*it;
    const auto witness=RecoverUsaInlineFontScopeWitness(probe,live_stack,read,state,true);
    if(!witness)continue;
    // Two independently live font instances can use the same declaration.
    // Without the actual wrapper there is no unique allocation owner.
    if(result && result->geometry.instance!=witness->instance)return {};
    if(!result)result=UsaInlineFontAncestorWitness{*witness,*it};
  }
  return result;
}
std::optional<UsaInlineFontAncestorWitness> RecoverUsaInlineFontAncestorWithoutEntry(
    const RawDraw& draw,uint32_t live_stack,uint32_t entry_wrapper,uint32_t entry_lr,
    std::span<const OriginalEorShaderMethodAtDraw> active_scopes,
    ReadGuestBytes read,void* state) {
  if(!read || !draw.gpr[0])return {};
  if(entry_wrapper && entry_lr==0x8266A0B8u) {
    std::array<std::byte,4> bytes{};
    // An observed real wrapper with unreadable or contradictory ownership
    // must not be replaced by another scope. Only an independently
    // authenticated current device can use the ancestor route below.
    if(entry_wrapper>UINT32_MAX-3u ||
       !read(state,entry_wrapper,bytes.data(),bytes.size()) ||
       SourceWord(bytes.data())==draw.gpr[0])return {};
  }
  return RecoverUsaInlineFontAncestorWitness(draw,live_stack,active_scopes,read,state);
}

std::optional<OriginalInlineGlyphBatch> CaptureUsaInlineGlyphs(
    const RawDraw& call,uint32_t wrapper,uint32_t sp,ReadGuestBytes read,
    void* state,OriginalGuestBufferSnapshots& buffers,const char** failure,
    uint32_t observed_wrapper_entry_lr) {
  if(failure)*failure=nullptr;
  const auto reject=[&](const char* reason)->std::optional<OriginalInlineGlyphBatch> {
    if(failure)*failure=reason;
    return {};
  };
  const auto& parent=call.original_engine_shader_method;
  const auto& gpu=call.observed_vs_matrices;
  if (!read || call.kind!=Kind::EndVertices || call.function!=0x8288D8F8u ||
      call.lr!=0x82676344u) return reject("font EndVertices callsite");
  if(!gpu || !call.gpr[0] || gpu->original_guest_device!=call.gpr[0])
    return reject("font live device identity");
  if(!parent)return reject("font shader owner absent");
  if(!parent->original_shader_method_vtable_verified || !parent->nesting_depth ||
      parent->original_shader_method_guest!=0x8266A0C0u ||
      parent->original_shader_vtable_guest!=0x8206ED6Cu ||
      !parent->original_shader_instance_guest) return reject("font shader owner mismatch");
  const auto read_word=[&](uint64_t at)->std::optional<uint32_t> {
    std::array<std::byte,4> raw{};
    if (at>UINT32_MAX-3u || !read(state,uint32_t(at),raw.data(),4)) return {};
    return SourceWord(raw.data());
  };
  const auto word=[&](uint64_t at)->uint32_t {
    return read_word(at).value_or(0);
  };
  const uint64_t engine=wrapper, device=call.gpr[0], stack=sp;
  const uint64_t decl_ref=uint64_t(parent->original_shader_instance_guest)+200u;
  // In USA BeginVertices, the real transient allocation pointer and its
  // dword count are stored on the live device until EndVertices commits.
  // Font_Main uses 24 dwords per quad (4 vertices, 24 bytes per vertex).
  const uint32_t payload=word(device+13448u);
  const uint32_t dwords=word(device+13456u);
  if(!payload)return reject("device inline allocation pointer");
  if(!dwords || dwords%24u || dwords/24u>65535u/4u)return reject("device inline dword count");
  const uint32_t glyphs=dwords/24u,vertices=glyphs*4u;
  const uint32_t decl=gpu->original_vertex_declaration_guest_object;
  if(!decl || word(decl_ref)!=decl)return reject("font instance declaration ownership");
  const auto declaration=ReadUsaVertexDeclaration(decl,read,state);
  if(!declaration || !declaration->font_main_elements)return reject("font packed vertex declaration");
  constexpr uint32_t caller=0x82676340u,target=0x8288D8F8u;
  constexpr uint32_t original_bl=0x48000001u|((target-caller)&0x03fffffcu);
  const bool exact_call=word(caller)==original_bl;
  const bool stack_header_proven=sp && word(stack)==stack+96u &&
      word(stack+88u)==0x8266A0B8u;
  const auto stack_count=stack_header_proven?read_word(stack+176u):std::nullopt;
  // AOT can materialize the wrapper header but omit the caller's glyph
  // spill. Missing evidence is not an observed zero or contradiction.
  // Only a readable matching count can authorize the stack-only route.
  const bool stack_proven=stack_count && *stack_count==glyphs;
  // The original wrapper and stack are independent count witnesses
  // when materialized. Never ignore a contradiction from a real owner.
  const bool wrapper_owned=wrapper && word(engine)==device;
  if(wrapper_owned &&
     (word(engine+12u)!=decl_ref || word(engine+28u)!=13u ||
      word(engine+36u)!=24u || word(engine+32u)!=vertices))return reject("wrapper vertex count or layout");
  if(stack_count && *stack_count!=glyphs)return reject("stack glyph count");
  // The generated AOT wrapper hook directly observes the original caller LR.
  // It is a third call witness only with a live, count-checked wrapper and
  // the exact bound Font_Main stage pair; never accept an arbitrary LR.
  const bool entry_proven=observed_wrapper_entry_lr==0x8266A0B8u &&
      wrapper_owned && HasUsaFontStage(call);
  if(!stack_proven && !exact_call && !entry_proven)
    return reject("original BL, stack or wrapper entry provenance");
  if(!wrapper_owned) {
    // AOT can keep the wrapper's nonvolatile register host-local. Admit
    // only the exact Font_Main shader/pass and actual live source bindings
    // in that case; an unrelated EndVertices cannot claim these bytes.
    // The live source allocation, exact BL, font declaration and actual
    // bound VS/PS prove the geometry independently of the atlas. Capture
    // its bytes even if an optional material state observation was absent.
    // ResolveUsaInlineFontLayout and native material admission still
    // require the real s0 atlas, sampler state and matching original pair.
    // The authenticated stack has already established the original
    // EFont caller and its exact glyph count. It is a second independent
    // call witness even if the AOT image no longer exposes the BL word.
    // The preceding gate requires at least one call witness; the live
    // shader/pass and declaration remain mandatory without a wrapper.
    if(!HasUsaFontStage(call))return reject("host-local wrapper font stage provenance");
  }
  // Key the transient allocation by its actual owner. Copy real bytes
  // before EndVertices commits; the cache retains each distinct revision.
  auto bytes=buffers.Capture(wrapper_owned?wrapper:call.gpr[0],payload,glyphs*96u,read,state);
  if (!bytes) return reject("inline payload read or snapshot budget");
  return OriginalInlineGlyphBatch{uint32_t(decl),glyphs*4u,std::move(bytes)};
}

std::optional<std::array<uint32_t,6>> CaptureUsaFontFetch(
    uint32_t device,ReadGuestBytes read,void* state) {
  // USA EoR 82675EA0 writes clamp bits in device+(slot+48)*24;
  // 82675E00 writes the mip filter in word 3 of that same descriptor.
  constexpr uint32_t offset=48u*24u;
  std::array<std::byte,24> bytes{};
  if(!device || !read || uint64_t(device)+offset+bytes.size()>uint64_t(UINT32_MAX)+1 ||
     !read(state,device+offset,bytes.data(),bytes.size()))return {};
  std::array<uint32_t,6> words{};
  for(size_t i=0;i<bytes.size();++i)
    words[i/4]=(words[i/4]<<8)|std::to_integer<uint8_t>(bytes[i]);
  if((words[0]&3u)!=2u || !(words[1]>>12))return {};
  return words;
}

std::optional<VerticesXdkCall> DecodeOriginalFontVertices(const RawDraw& call) {
  if (call.kind!=Kind::EndVertices) return DecodeOriginalVerticesXdkCall(call);
  const auto& batch=call.inline_glyphs;
  if (call.function!=0x8288D8F8u || call.lr!=0x82676344u || !call.gpr[0] ||
      !batch || !batch->payload || !batch->declaration ||
      batch->vertex_count<4 || batch->vertex_count>65535 || batch->vertex_count%4 ||
      batch->payload->guest_size!=24u*batch->vertex_count ||
      batch->payload->bytes.size()!=batch->payload->guest_size) return {};
  return VerticesXdkCall{call.function,call.lr,call.gpr[0],13u,0,batch->vertex_count};
}

std::optional<OriginalInlineVertexBatch> CaptureUsaInlineRuntimeVertices(
    const RawDraw& call,uint32_t observed_entry_wrapper,
    ReadGuestBytes read,void* state,OriginalGuestBufferSnapshots& buffers,
    uint32_t observed_entry_lr,
    std::optional<OriginalInlineTopologyWitness>* topology_witness) {
  if(topology_witness)topology_witness->reset();
  // Only the actual entry hook for 82676328 may supply this wrapper.
  // The nested call must be its independently pinned EndVertices BL site.
  if(!read || !observed_entry_wrapper || call.kind!=Kind::EndVertices ||
     ProvenUsaXdkDirectBlCaller(call.function,call.lr)!=0x82676328u ||
     !call.observed_vs_matrices || !call.gpr[0] ||
     call.observed_vs_matrices->original_guest_device!=call.gpr[0])return {};
  const auto word=[&](uint64_t address)->std::optional<uint32_t> {
    std::array<std::byte,4> bytes{};
    if(address>UINT32_MAX-3u || !read(state,static_cast<uint32_t>(address),bytes.data(),4))return {};
    return SourceWord(bytes.data());
  };
  const uint64_t wrapper=observed_entry_wrapper,device=call.gpr[0];
  const auto ref=word(wrapper+12u),primitive=word(wrapper+28u),
      count=word(wrapper+32u),stride=word(wrapper+36u);
  const auto dwords=word(device+13456u),payload=word(device+13448u);
  const auto live_decl=call.observed_vs_matrices->original_vertex_declaration_guest_object;
  if(word(wrapper)!=call.gpr[0] || !ref || !*ref || !live_decl ||
     word(*ref)!=live_decl || !primitive || !count || !*count || *count>65535u ||
     !stride || !*stride || *stride>192u || *stride%4u ||
     !dwords || uint64_t(*count)* *stride!=uint64_t(*dwords)*4u ||
     !payload || !*payload || (*payload&3u))return {};
  // Keep the verified device/declaration and allocation extent
  // observation even if the following topology admission fails. Without
  // this, EndVertices GPRs cannot identify the actual BeginVertices mode.
  if(topology_witness)*topology_witness=OriginalInlineTopologyWitness{
      *primitive,*stride,*count,observed_entry_lr};
  // ELensFlareShader method 82665288 emits exactly one 48-byte
  // point via the genuine EoR immediate wrapper. No other point
  // EndVertices route is admitted without its own source proof.
  uint32_t point_entry_lr=0,line_entry_lr=0,rect_entry_lr=0;
  if(*primitive==1u) {
    if(!IsUsaLensFlarePointLayout(*primitive,*stride,*count,observed_entry_lr) ||
       word(0x82665364u)!=0x38c00030u ||
       word(0x8266536cu)!=0x38a00001u ||
       word(0x82665374u)!=0x38800001u ||
       word(0x826653b8u)!=0x48010f31u ||
       word(0x826653c0u)!=0x38a00030u ||
       word(0x826653ccu)!=0x48010f5du)return {};
    point_entry_lr=observed_entry_lr;
  } else if(*primitive==kOriginalLineList || *primitive==kOriginalLineStrip) {
    if(!IsUsaDebugLineLayout(*primitive,*stride,*count,observed_entry_lr) ||
       word(0x82651934u)!=0x38c0000cu ||
       word(0x82651938u)!=0x7fc5f378u ||
       word(0x8265193cu)!=0x7fa4eb78u ||
       word(0x8265194cu)!=0x4802499du ||
       word(0x82651960u)!=0x480249c9u)return {};
    line_entry_lr=observed_entry_lr;
  } else if(*primitive==kOriginalRectList) {
    if(!topology_witness || !IsUsaImmediateRectLayout(*primitive,*stride,*count,observed_entry_lr))return {};
    rect_entry_lr=observed_entry_lr;
  } else if(!VerifiedRuntimeTriangleListCount(*primitive,*count))return {};
  auto decl=ReadUsaVertexDeclaration(live_decl,read,state);
  if(!decl || decl->streams!=1u || decl->elements.empty() ||
     std::any_of(decl->elements.begin(),decl->elements.end(),[&](const auto& e){
       return e.stream!=0u || e.byte_offset>=*stride;
     }))return {};
  auto bytes=buffers.Capture(observed_entry_wrapper,*payload,*count* *stride,read,state);
  if(!bytes)return {};
  return OriginalInlineVertexBatch{std::move(*decl),*primitive,*stride,*count,
      std::move(bytes),point_entry_lr,line_entry_lr,rect_entry_lr};
}
std::optional<VerticesXdkCall> DecodeOriginalRuntimeInlineVertices(const RawDraw& call) noexcept {
  const auto& batch=call.inline_vertices;
  if(call.kind!=Kind::EndVertices ||
     ProvenUsaXdkDirectBlCaller(call.function,call.lr)!=0x82676328u ||
     !call.gpr[0] || !call.observed_vs_matrices ||
     call.observed_vs_matrices->original_guest_device!=call.gpr[0] ||
     !batch || call.inline_glyphs || !batch->declaration.object ||
     batch->declaration.object!=call.observed_vs_matrices->original_vertex_declaration_guest_object ||
     batch->declaration.streams!=1u || batch->declaration.elements.empty() ||
     !batch->stride || batch->stride>192u || batch->stride%4u ||
     !batch->vertex_count || batch->vertex_count>65535u ||
     (batch->primitive==kOriginalRectList ?
         (batch->original_point_entry_lr!=0u || batch->original_line_entry_lr!=0u ||
          !IsUsaImmediateRectLayout(batch->primitive,batch->stride,batch->vertex_count,batch->original_rect_entry_lr) ||
          !call.inline_topology_witness ||
          call.inline_topology_witness->primitive!=batch->primitive ||
          call.inline_topology_witness->stride!=batch->stride ||
          call.inline_topology_witness->vertex_count!=batch->vertex_count ||
          call.inline_topology_witness->entry_lr!=batch->original_rect_entry_lr) :
      batch->original_rect_entry_lr!=0u ? true :
      batch->primitive==1u ?
         (batch->original_line_entry_lr!=0u ||
          !IsUsaLensFlarePointLayout(batch->primitive,batch->stride,batch->vertex_count,
                                    batch->original_point_entry_lr)) :
      (batch->primitive==kOriginalLineList || batch->primitive==kOriginalLineStrip) ?
         (batch->original_point_entry_lr!=0u ||
          !IsUsaDebugLineLayout(batch->primitive,batch->stride,batch->vertex_count,
                                batch->original_line_entry_lr)) :
         (batch->original_point_entry_lr!=0u || batch->original_line_entry_lr!=0u ||
          !VerifiedRuntimeTriangleListCount(batch->primitive,batch->vertex_count))) ||
     !batch->payload || !batch->payload->guest_object || !batch->payload->guest_address ||
     (batch->payload->guest_address&3u) ||
     batch->payload->guest_size!=batch->vertex_count*batch->stride ||
     batch->payload->bytes.size()!=batch->payload->guest_size ||
     std::any_of(batch->declaration.elements.begin(),batch->declaration.elements.end(),[&](const auto& e){
       return e.stream!=0u || e.byte_offset>=batch->stride;
     }))return {};
  return VerticesXdkCall{call.function,call.lr,call.gpr[0],batch->primitive,0u,batch->vertex_count};
}
void CompletedFrameMailbox::Publish(Frame frame) {
  if(!frame.sequence)
    throw std::invalid_argument("Original XDK frame sequence missing at native handoff");
  // Allocate first: OOM must not drop the previous frame or corrupt loss
  // accounting. A read-only preview remains alive if a newer frame arrives.
  auto next=std::make_shared<Frame>(std::move(frame));
  if(pending_) {
    AbandonPendingWriteback();
    ++total_overwritten_;
    ++missed_since_take_;
  }
  // Source eligibility checks can inspect this snapshot outside g_mutex.
  pending_=std::move(next);
}
std::optional<DeliveredFrame> CompletedFrameMailbox::Take() {
  // A live preview is immutable: never move its storage during validation.
  if(!pending_ || pending_.use_count()!=1)return std::nullopt;
  DeliveredFrame result{std::move(*pending_),missed_since_take_};
  pending_.reset();
  missed_since_take_=0;
  return result;
}
std::optional<DeliveredFrame> CompletedFrameMailbox::TakeIfSequence(
    uint64_t source_sequence) {
  if(!source_sequence || !pending_ ||
     pending_->sequence!=source_sequence)return std::nullopt;
  return Take();
}
std::shared_ptr<const Frame> CompletedFrameMailbox::ClaimCleanIfSequence(
    uint64_t source_sequence) noexcept {
  if(!source_sequence || !pending_ || pending_->sequence!=source_sequence ||
     missed_since_take_)return {};
  std::shared_ptr<const Frame> claimed=std::move(pending_);
  missed_since_take_=0;
  return claimed;
}
std::shared_ptr<const Frame>
CompletedFrameMailbox::ClaimLatestIndependentIfSequence(
    uint64_t source_sequence) noexcept {
  if(!source_sequence || !pending_ || pending_->sequence!=source_sequence ||
     pending_->dropped || pending_->dropped_commands)return {};
  std::shared_ptr<const Frame> claimed=std::move(pending_);
  missed_since_take_=0;
  return claimed;
}
std::shared_ptr<const Frame> CompletedFrameMailbox::ClaimRejectedIfSequence(
    uint64_t source_sequence) noexcept {
  if(!source_sequence || !pending_ || pending_->sequence!=source_sequence ||
     (!pending_->dropped && !pending_->dropped_commands))return {};
  AbandonPendingWriteback();
  std::shared_ptr<const Frame> rejected=std::move(pending_);
  missed_since_take_=0;
  return rejected;
}
bool CompletedFrameMailbox::DiscardIfSequence(
    uint64_t source_sequence) noexcept {
  if(!source_sequence || !pending_ ||
     pending_->sequence!=source_sequence)return false;
  // Preview owners keep the immutable snapshot alive; clearing ONLY the
  // mailbox permits a new source Present to recover after an overwritten
  // frame without ever admitting a stale frame for Vulkan submission.
  AbandonPendingWriteback();
  pending_.reset();
  missed_since_take_=0;
  return true;
}
void CompletedFrameMailbox::Reset() noexcept {
  AbandonPendingWriteback();
  pending_.reset();
  missed_since_take_=0;
  total_overwritten_=0;
}
namespace {
bool DrawKind(CommandKind kind) noexcept {
  return kind==CommandKind::DrawVertices ||
         kind==CommandKind::DrawIndexedVertices ||
         kind==CommandKind::DrawVerticesUP ||
         kind==CommandKind::DrawIndexedVerticesUP ||
         kind==CommandKind::EndVertices;
}
std::optional<CommandKind> ConvertDraw(Kind kind) noexcept {
  switch(kind) {
    case Kind::DrawVertices:return CommandKind::DrawVertices;
    case Kind::DrawIndexedVertices:return CommandKind::DrawIndexedVertices;
    case Kind::EndVertices:return CommandKind::EndVertices;
    case Kind::DrawVerticesUP:return CommandKind::DrawVerticesUP;
    case Kind::DrawIndexedVerticesUP:return CommandKind::DrawIndexedVerticesUP;
  }
  return std::nullopt;
}
uint32_t KnownUsaCommandAddress(CommandKind kind) noexcept {
  switch(kind) {
    case CommandKind::SetRenderTarget:return 0x8287F2C0u;
    case CommandKind::SetDepthStencilSurface:return 0x8287F628u;
    case CommandKind::ClearF:return 0x82888C40u;
    case CommandKind::Resolve:return 0x828897F8u;
    case CommandKind::BeginTiling:return 0x8288A900u;
    case CommandKind::EndTiling:return 0x8288AD98u;
    case CommandKind::Present:return 0x82880778u;
    default:return 0u;
  }
}
}
void FrameCapture::Record(RawDraw call) {
  if(!call.function)throw std::invalid_argument("Missing verified XDK address");
  if(calls_.size()>=kMaxDraws || commands_.size()>=kMaxCommands) {
    ++dropped_;
    ++dropped_commands_;
    return;
  }
  const auto kind=ConvertDraw(call.kind);
  if(!kind)throw std::invalid_argument("Unknown original XDK Draw kind");
  RawCommand command{*kind,call.function,call.lr,
                      call.gpr,static_cast<uint32_t>(calls_.size())};
  command.source_r11=call.source_r11;
  try {
    calls_.push_back(std::move(call));
    try {
      commands_.push_back(command);
    } catch (...) {
      calls_.pop_back(); // never manufacture an unmatched Draw
      throw;
    }
  } catch(const std::bad_alloc&) {
    // Optional host snapshots must not crash the original game on
    // memory pressure. A lost Draw disqualifies this entire source epoch.
    ++dropped_;
    ++dropped_commands_;
  }
}
void FrameCapture::RecordCommand(const RawCommand& command) {
  if(DrawKind(command.kind) ||
     !KnownUsaCommandAddress(command.kind) ||
     command.function!=KnownUsaCommandAddress(command.kind) ||
     command.draw_ordinal!=UINT32_MAX)
    throw std::invalid_argument("Original XDK non-Draw command ABI unverified");
  if(commands_.size()>=kMaxCommands) {
    ++dropped_commands_;
    return;
  }
  try {commands_.push_back(command);}
  catch(const std::bad_alloc&) {++dropped_commands_;}
}
namespace {
bool ValidateOriginalTimelineImpl(const Frame& frame,bool open) noexcept {
  if(!frame.sequence || frame.dropped || frame.dropped_commands ||
     frame.commands.empty())
    return false;
  size_t next_draw=0;
  bool presented=false,has_color_clear=false,has_front_resolve=false;
  for(size_t i=0;i<frame.commands.size();++i) {
    const auto& event=frame.commands[i];
    if(!event.function || presented)return false;
    if(event.kind==CommandKind::ClearF && event.captured_clear &&
       event.captured_clear_targets &&
       (event.captured_clear_fixed || ReadLogicalClearImages(*event.captured_clear_targets,event.captured_clear->flags)) &&
       (event.captured_clear->flags&15u))has_color_clear=true;
    if(event.kind==CommandKind::Resolve && event.gpr[3] &&
       event.gpr[3]==frame.commands.back().gpr[1])has_front_resolve=true;
    if(event.kind==CommandKind::Present) {
      if(open || event.function!=KnownUsaCommandAddress(event.kind) ||
         event.draw_ordinal!=UINT32_MAX ||
         i+1!=frame.commands.size())return false;
      presented=true;
    } else if(DrawKind(event.kind)) {
      if(next_draw>=frame.calls.size() ||
         event.draw_ordinal!=next_draw)return false;
      const auto& original=frame.calls[next_draw++];
      const auto kind=ConvertDraw(original.kind);
      if(!kind || event.kind!=*kind ||
         event.function!=original.function ||
         event.lr!=original.lr || event.gpr!=original.gpr ||
         event.source_r11!=original.source_r11)
        return false;
      // Original engine ShaderClass -> XDK Draw identity is retained
      // only if the exact source method/vtable pair, original guest this
      // and nesting depth are internally valid. A copied unverified
      // engine attribution must not enter Vulkan's source timeline.
      if(!ValidOriginalEorSourceRenderItem(original) ||
         !ValidOriginalDecalGeometryBinding(original) ||
         !ValidOriginalDecalItemMaterialBinding(original) ||
         !ValidOriginalShaderPassStageBinding(original) ||
         !ValidOriginalShaderPassSamplerStateAtDraw(original))
        return false;
      if(const auto& shader=original.original_engine_shader_method;shader) {
        if(!shader->original_shader_method_vtable_verified ||
           !shader->original_shader_instance_guest ||
           !shader->original_shader_vtable_guest ||
           !ProvenUsaEorShaderMethodVtablePair(
               shader->original_shader_method_guest,
               shader->original_shader_vtable_guest) ||
           !shader->nesting_depth ||
           shader->nesting_depth>16)
          return false;
      }
      // Agreement between two observer copies is not XDK provenance.
      // Validate the verified USA 6534 function, PPC caller LR, device,
      // count and bounds for the SAME original Draw. UP has no proven
      // engine-level geometry/vertex pointer ownership and stays observe-only.
      if((original.kind==Kind::DrawIndexedVertices &&
          !DecodeOriginalIndexedXdkCall(original)) ||
         (original.kind==Kind::DrawVertices &&
          !DecodeOriginalVerticesXdkCall(original)) ||
         (original.kind==Kind::EndVertices && !DecodeOriginalFontVertices(original) &&
          !DecodeOriginalRuntimeInlineVertices(original)) ||
         (original.kind==Kind::DrawVerticesUP ||
          original.kind==Kind::DrawIndexedVerticesUP))
        return false;
    } else if(event.function!=KnownUsaCommandAddress(event.kind) ||
              event.draw_ordinal!=UINT32_MAX ||
              (event.kind==CommandKind::ClearF &&
               (!event.captured_clear ||
                event.captured_clear->flags!=event.gpr[1]))) {
      // An unobserved ClearF color/depth/rect is not a replayable original
      // Vulkan clear. The observer can still collect the malformed frame.
      return false;
    }
  }
  // Real loading/fade epochs can contain only captured ClearF and
  // Resolve. Structural admission does not establish pixel contents:
  // the independent graph must still prove every owner and full clear.
  return next_draw==frame.calls.size() &&
      (open ? !presented : presented &&
          (!frame.calls.empty() || (has_color_clear && has_front_resolve)));
}
} // namespace
bool ValidateOriginalCommandTimeline(const Frame& frame) noexcept {
  return ValidateOriginalTimelineImpl(frame,false);
}
bool ValidateOriginalOpenCommandTimeline(const Frame& frame) noexcept {
  // An open cumulative prefix has the same authentic Draw and ClearF
  // requirements, but must not contain a terminal Present. No final
  // Resolve or drawable screen content is inferred from acceptance.
  return ValidateOriginalTimelineImpl(frame,true);
}
bool ValidateCapturedNativePrefix(const gpu::NativePrefixRange& range,
    const CapturedNativePrefix& prefix) noexcept {
  if(!range.frame || !range.command_count ||
     prefix.calls.size()!=range.draw_count || prefix.commands.size()!=range.command_count ||
     uint64_t(range.draw_begin)+range.draw_count>FrameCapture::kMaxDraws ||
     uint64_t(range.command_begin)+range.command_count>FrameCapture::kMaxCommands)return false;
  size_t draw=0;
  bool terminal=false;
  for(const auto& cmd:prefix.commands) {
    if(terminal)return false;
    terminal=cmd.kind==CommandKind::Present;
    if(DrawKind(cmd.kind)) {
      if(draw>=prefix.calls.size() || cmd.draw_ordinal!=range.draw_begin+draw)return false;
      const auto& call=prefix.calls[draw++];
      const auto kind=ConvertDraw(call.kind);
      if(!kind || *kind!=cmd.kind || !call.function ||
         cmd.function!=call.function || cmd.lr!=call.lr || cmd.gpr!=call.gpr ||
         cmd.source_r11!=call.source_r11)return false;
    } else if(cmd.draw_ordinal!=UINT32_MAX ||
              !KnownUsaCommandAddress(cmd.kind) ||
              cmd.function!=KnownUsaCommandAddress(cmd.kind))return false;
  }
  return draw==prefix.calls.size();
}
bool FrameCapture::NativePrefixReady(uint32_t first,bool force) const noexcept {
  if(!HasCompletePrefix() || first>=commands_.size())return false;
  if(force || commands_.size()-first>=64u)return true;
  // Publish the initial real Clear immediately, so independent attachment
  // planning need not wait for a later Resolve or 64-command batch.
  // Subsequent short clears stay coalesced to avoid flooding the FIFO.
  return std::any_of(commands_.begin()+first,commands_.end(),[first](const RawCommand& c) {
    return (first==0u && c.kind==CommandKind::ClearF) ||
        c.kind==CommandKind::Resolve || c.kind==CommandKind::Present;
  });
}
std::optional<CapturedNativePrefix> FrameCapture::SnapshotNativePrefix(
    gpu::NativePrefixPosition begin) const {
  if(!HasCompletePrefix() || begin.command>=commands_.size() || begin.draw>calls_.size() ||
     (begin.command && commands_[begin.command-1].kind==CommandKind::Present))return {};
  CapturedNativePrefix out;
  if(!native_prefix_epoch_)native_prefix_epoch_=std::make_shared<const uint8_t>(uint8_t{0});
  out.native_prefix_epoch=native_prefix_epoch_;
  out.calls.assign(calls_.begin()+begin.draw,calls_.end());
  out.commands.assign(commands_.begin()+begin.command,commands_.end());
  const gpu::NativePrefixRange range{NextFrameSequence(),begin.command,begin.draw,
      static_cast<uint32_t>(out.commands.size()),static_cast<uint32_t>(out.calls.size())};
  if(!ValidateCapturedNativePrefix(range,out))return {};
  return out;
}
void FrameCapture::RecordNativeSegmentBoundary(uint64_t frame,gpu::NativeSegmentBoundary mark) noexcept {
  if(native_segments_invalid_ || frame!=NextFrameSequence())return;
  // Use the same full-frame chronology as the FIFO and native GPU
  // ledger. In particular adjacent valid modular deltas can accumulate
  // beyond the half range, and malformed writeback identities must never
  // receive a successful producer-side acknowledgement.
  const auto invalidate=[&]() noexcept {
    native_segment_boundaries_.clear();native_segments_invalid_=true;
  };
  auto chronology=native_segment_chronology_;
  if(!HasCompletePrefix() || mark.prefix!=NextCommandPrefix() ||
     native_segment_boundaries_.size()>=gpu::NativeSegmentCompletion::Capacity ||
     !chronology.Append(mark,NextCommandPrefix(),mark.device)) {
    invalidate();return;
  }
  try {
    native_segment_boundaries_.push_back(mark);
    native_segment_chronology_=chronology;
  } catch(...) {invalidate();}
}
Frame FrameCapture::Finish() {
  Frame out;
  out.sequence=++seq_;
  out.dropped=dropped_;
  out.dropped_commands=dropped_commands_;
  out.calls.swap(calls_);
  out.commands.swap(commands_);
  out.native_segment_boundaries.swap(native_segment_boundaries_);
  out.native_prefix_epoch=std::move(native_prefix_epoch_);
  native_segment_chronology_=gpu::NativeSegmentChronology{};
  native_segments_invalid_=false;
  dropped_=0;
  dropped_commands_=0;
  // Prime the next collector with the actual completed frame size, not
  // the maximum budget. Avoid geometric relocations of large RawDraws
  // every Present; the published frame keeps its own immutable storage.
  try {
    calls_.reserve(out.calls.size());
    commands_.reserve(out.commands.size());
  } catch(const std::bad_alloc&) {
    // Reserving is optional: preserve the completed frame and let the
    // next Record grow normally if memory pressure prevented the hint.
  }
  return out;
}
void FrameCapture::Reset() {
  calls_.clear();
  commands_.clear();
  native_segment_boundaries_.clear();native_segments_invalid_=false;
  native_segment_chronology_=gpu::NativeSegmentChronology{};
  native_prefix_epoch_.reset();
  dropped_=0;
  dropped_commands_=0;
}

void XdkCallsiteEvidence::Observe(const Frame& frame) {
  if(!frame.sequence || frame.sequence<=last_sequence_)
    throw std::invalid_argument("Out-of-order original XDK provenance frame");
  last_sequence_=frame.sequence;
  dropped_draws_+=frame.dropped;
  for(const auto& call:frame.calls) {
    if(!call.function)throw std::invalid_argument("Unidentified original XDK draw");
    const auto key=std::make_tuple(call.kind,call.function,call.lr);
    auto it=records_.find(key);
    if(it==records_.end()) {
      if(records_.size()>=kMaxCallsites) {++untracked_calls_;continue;}
      CallsiteEvidenceRecord init{};
      init.kind=call.kind;
      init.xdk_function=call.function;
      init.caller_lr=call.lr;
      init.first_gpr=call.gpr;
      init.first_frame=frame.sequence;
      it=records_.emplace(key,init).first;
    }
    auto& row=it->second;
    if(row.last_frame!=frame.sequence)++row.frames_seen;
    ++row.recorded_draws;
    row.last_frame=frame.sequence;
    for(unsigned i=0;i<8;++i) {
      if(call.gpr[i]!=row.first_gpr[i])row.varying_gpr_mask|=1u<<i;
      if(call.gpr[i])row.nonzero_gpr_mask|=1u<<i;
    }
  }
}
std::vector<CallsiteEvidenceRecord> XdkCallsiteEvidence::HotCallsites(
    std::size_t limit) const {
  if(limit>kMaxCallsites)throw std::invalid_argument("Unbounded original PPC caller report");
  std::vector<CallsiteEvidenceRecord> out;
  out.reserve(records_.size());
  for(const auto& [key,row]:records_)out.push_back(row);
  std::sort(out.begin(),out.end(),[](const auto& a,const auto& b) {
    if(a.recorded_draws!=b.recorded_draws)
      return a.recorded_draws>b.recorded_draws;
    if(a.frames_seen!=b.frames_seen)return a.frames_seen>b.frames_seen;
    if(a.xdk_function!=b.xdk_function)return a.xdk_function<b.xdk_function;
    if(a.caller_lr!=b.caller_lr)return a.caller_lr<b.caller_lr;
    return a.kind<b.kind;
  });
  if(out.size()>limit)out.resize(limit);
  return out;
}
void XdkCallsiteEvidence::Reset() noexcept {
  records_.clear();
  last_sequence_=0;
  dropped_draws_=0;
  untracked_calls_=0;
}
}  // namespace hulk::eor::xdk
