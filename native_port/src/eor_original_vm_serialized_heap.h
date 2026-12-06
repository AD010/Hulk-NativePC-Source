#pragma once
#include "eor_original_vm_value_heap.h"
#include "eor_original_vm_integer_value.h"
#include "eor_original_vm_vector_ops.h"
#include "eor_original_vm_resource_descriptor.h"
#include "eor_original_vm_resource_expression.h"
#include "eor_original_vm_literal_domain.h"
#include "eor_original_vm_instance_copy.h"
#include "eor_original_vm_instance_archive.h"
#include "eor_original_vm_integer_formatter.h"
#include "eor_original_vm_floating_literal.h"
#include <array>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <algorithm>
#include <utility>

namespace hulk::eor::source_fields {
// Opt-in native lock policy for a single serialized domain. Original
// +44/+72 acquisition order differs between initialization and page
// growth. Map all logical locks to one recursive mutex instead of
// reproducing that inversion with separate host mutexes. The original
// address/timeout call trace is unchanged at the Ops boundary; this
// does not implement the original independent lock ABI.
class OriginalVmSerializedHeapLocks {
  std::recursive_mutex mutex_;
 public:
  void LockVmHeap(std::uint32_t,std::uint32_t){mutex_.lock();}
  void UnlockVmHeap(std::uint32_t){mutex_.unlock();}
};
// Host policy, not a matching implementation of XDK locks. One domain
// must exclusively own the initialized, enabled manager, pool singleton,
// scratch and address-space operations for its entire lifetime. Callers
// own live value tokens; no concurrent use after destruction, no direct
// writes or reentrant external callbacks. All recovered operations execute
// under the same host mutex, including allocation, reads and reclamation.
template<class Ops> class OriginalVmSerializedHeap {
  using U=std::uint32_t;
  std::mutex mutex_;
  Ops& ops_;
  U manager_;
  OriginalVmHeapArenaBackend<Ops,true,true,true> heap_;
  OriginalVmValueHeap<Ops,decltype(heap_)> values_;
  std::optional<std::string> ReadStringToken(U token){
    if(token==kOriginalEmptyString)return std::string{};
    if(!token)return std::nullopt;
    const auto address=ResolveOriginalVmString(token,values_);
    U capacity=0u;
    if(token&2u){const auto size=values_.ReadHalf(token-2u);if(size<2u)return std::nullopt;capacity=size-2u;}
    else if(token&1u)capacity=4096u;
    else capacity=OriginalVmPayloadSize(address,values_);
    std::string result;
    for(U i=0;i<capacity;++i){const auto c=values_.ReadByte(address+i);if(!c)return result;result.push_back(static_cast<char>(c));}
    return std::nullopt;
  }
  bool DestroyValueUnlocked(U p){
    if(!p||values_.ReadWord(p+4u)!=1u||values_.ReadWord(p+8u))return false;
    const auto type=values_.ReadWord(p);
    if(type==0x820272b8u){DeleteOriginalVmStringValue(p,1u,values_);return true;}
    if(type==0x82000430u){DestroyOriginalVmFloatValue(p,values_);values_.ReleaseVmValue(p,16u,16u);return true;}
    if(type==0x82000ed8u||type==0x820735f0u){
      const bool four=type==0x820735f0u;const U size=four?32u:24u;
      DestroyOriginalVmVectorValue(p,four,values_);values_.ReleaseVmValue(p,size,size);return true;
    }
    if(type==0x82001cf8u||type==0x82072db8u){
      if(values_.ReadWord(p+16u))return false;
      // Ownerless destructor is the original no-callback branch. Keep
      // this explicit to avoid requiring an external owner ABI in Ops.
      const bool derived=type==0x82072db8u;
      if(derived){values_.WriteWord(p,type);values_.WriteWord(0x82ed3130u,values_.ReadWord(0x82ed3130u)-1u);}
      values_.WriteWord(p,0x82001cf8u);
      values_.WriteWord(0x82ed2ea0u,values_.ReadWord(0x82ed2ea0u)-1u);
      values_.WriteWord(p,0x82001288u);
      const U size=derived?24u:20u;values_.ReleaseVmValue(p,size,size);return true;
    }
    if(type==0x82072898u){
      if(values_.ReadWord(p+12u))return false;
      DeleteOriginalVmInstanceReference(p,1u,values_,[](auto,auto,auto){});return true;
    }
    if(type!=0x82000500u&&type!=0x82000498u)return false;
    DestroyOriginalVmScalarValue(p,type==0x82000500u,values_);values_.ReleaseVmValue(p,16u,16u);return true;
  }
 public:
  OriginalVmSerializedHeap(Ops& ops,U manager,U scratch)
      :ops_(ops),manager_(manager),heap_(ops,manager),values_(ops,heap_,manager,scratch){}
  OriginalVmSerializedHeap(const OriginalVmSerializedHeap&)=delete;
  OriginalVmSerializedHeap& operator=(const OriginalVmSerializedHeap&)=delete;
  // Explicit startup operation; caller supplies original readable literal
  // and writable globals. No resolved instance/owner is synthesized.
  void InitializeInstanceIdentifiers(){std::lock_guard lock(mutex_);InitializeOriginalVmThisIdentifier(values_);}
  std::optional<std::vector<U>> ReadInstancePath(U p){
    std::lock_guard lock(mutex_);if(!p||values_.ReadWord(p)!=0x82072898u||values_.ReadWord(p+12u))return std::nullopt;
    std::vector<U> result;for(auto node=values_.ReadWord(p+20u);node;node=values_.ReadWord(node+8u))result.push_back(values_.ReadWord(node));
    std::reverse(result.begin(),result.end());return result;
  }
  U ConvertInstanceReference(U p,U type){
    std::lock_guard lock(mutex_);return ConvertGuardedVmInstanceReference(p,type,values_);
  }
  // Already decoded source words, not arbitrary archive bytes. The caller
  // must keep the span immutable during import; no external owner is bound.
  U CreateInstanceFromArchiveWords(std::span<const U> words){
    std::lock_guard lock(mutex_);return CreateGuardedVmInstanceFromArchiveWords(words,values_);
  }
  U CreateByte(U value){
    std::lock_guard lock(mutex_);
    const auto p=CreateOriginalVmByteValue(values_);
    if(p)values_.WriteByte(p+12u,value);
    return p;
  }
  U CreateInteger(U value){
    std::lock_guard lock(mutex_);
    const auto p=CreateOriginalVmIntegerValue(values_);
    if(p)values_.WriteWord(p+12u,value);
    return p;
  }
  // Unobserved values only; 12 writable scratch bytes and a NUL-terminated
  // input must be valid, nonaliasing and exclusive to this domain.
  bool ParseInteger(U p,U text,U parse_scratch){
    std::lock_guard lock(mutex_);
    return p&&text&&values_.ReadWord(p)==0x82000498u&&!values_.ReadWord(p+8u)&&
      ParseOriginalVmIntegerValue(p,text,parse_scratch,ops_);
  }
  U CreateFloatBits(U bits){
    std::lock_guard lock(mutex_);
    const auto p=CreateOriginalVmFloatValue(values_);
    if(p)values_.WriteWord(p+12u,bits);
    return p;
  }
  bool ParseFloat(U p,U text,U parse_scratch){
    std::lock_guard lock(mutex_);
    return p&&text&&values_.ReadWord(p)==0x82000430u&&!values_.ReadWord(p+8u)&&
      ParseOriginalVmFloatValue(p,text,parse_scratch,ops_);
  }
  std::optional<U> ReadFloatBits(U p){
    std::lock_guard lock(mutex_);
    if(!p||values_.ReadWord(p)!=0x82000430u)return std::nullopt;
    return values_.ReadWord(p+12u);
  }
  U ConvertFloatNumeric(U p,U type){
    std::lock_guard lock(mutex_);
    return p&&values_.ReadWord(p)==0x82000430u?ConvertOriginalVmFloatNumeric<true>(p,type,values_):0u;
  }
  U CreateVector(bool four){
    std::lock_guard lock(mutex_);
    return CreateOriginalVmVectorValue(four,values_);
  }
  // Unobserved values only; 28 writable scratch bytes, nonaliasing.
  bool ParseVector(U p,U text,U parse_scratch){
    std::lock_guard lock(mutex_);
    if(!p||!text||values_.ReadWord(p+8u))return false;
    const auto type=values_.ReadWord(p);
    if(type!=0x82000ed8u&&type!=0x820735f0u)return false;
    return ParseOriginalVmVectorValue(p,text,type==0x820735f0u,parse_scratch,ops_);
  }
  // Snapshot only; no pointer into movable source storage is returned.
  std::optional<std::array<U,4>> ReadVectorBits(U p){
    std::lock_guard lock(mutex_);
    if(!p)return std::nullopt;
    const auto type=values_.ReadWord(p);
    if(type!=0x82000ed8u&&type!=0x820735f0u)return std::nullopt;
    const bool four=type==0x820735f0u;
    std::array<U,4> result{};
    for(U i=0;i<(four?4u:3u);++i)result[i]=values_.ReadWord(p+(four?16u:12u)+4u*i);
    return result;
  }
  // Only ownerless reference values are exposed by this host domain.
  // Existing owner callbacks/lifetime are not made safe by serialization.
  U CreateReference(U id){
    std::lock_guard lock(mutex_);
    const auto p=CreateOriginalVmReferenceValue(values_);
    if(p)values_.WriteWord(p+12u,id);
    return p;
  }
  // Host factory: reject unknown names before allocating, preserve the
  // original category and identifier fields. Name is stable/readable.
  // Standalone descriptor tokens must not be passed to value methods.
  // Caller owns the live token exclusively until ReleaseResourceDescriptor.
  U CreateResourceDescriptor(U text,U category){
    std::lock_guard lock(mutex_);
    return CreateGuardedVmResourceDescriptor(text,category,values_);
  }
  std::optional<std::pair<std::string,U>> ReadResourceDescriptor(U p){
    std::lock_guard lock(mutex_);
    if(!p)return std::nullopt;
    const auto category=values_.ReadWord(p+4u);
    if(category>=kOriginalVmResourceCategoryCount)return std::nullopt;
    auto text=ReadStringToken(values_.ReadWord(p));
    if(!text)return std::nullopt;
    return std::pair<std::string,U>{std::move(*text),category};
  }
  bool ReleaseResourceDescriptor(U p){
    std::lock_guard lock(mutex_);
    if(!p)return false;
    ReleaseOriginalVmResourceDescriptor(p,values_);return true;
  }
  U CreateResourceReference(U id,U category_name){
    std::lock_guard lock(mutex_);
    if(!category_name)return 0u;
    const auto category=FindOriginalVmResourceCategory(category_name,ops_);
    if(category>=kOriginalVmResourceCategoryCount)return 0u;
    const auto p=values_.AllocateVmValue(24u,24u);
    return p?InitializeOriginalVmDerivedReference(p,id,category,values_):0u;
  }
  std::optional<std::array<std::string,2>> ReadResourceCategoryNames(U p){
    std::lock_guard lock(mutex_);
    if(!p||values_.ReadWord(p)!=0x82072db8u||values_.ReadWord(p+16u)||values_.ReadWord(p+20u)>=kOriginalVmResourceCategoryCount)return std::nullopt;
    const std::array<U,2> addresses{OriginalVmResourceTypeName(p,values_),OriginalVmResourceGroupName(p,values_)};
    std::array<std::string,2> result;
    for(U i=0;i<2u;++i){
      U j=0;for(;j<32u;++j){const auto c=values_.ReadByte(addresses[i]+j);if(!c)break;result[i].push_back(static_cast<char>(c));}
      if(j==32u)return std::nullopt;
    }
    return result;
  }
  // Original path assignment, restricted to ownerless/unobserved live
  // reference objects. Stable NUL-terminated text; null uses empty text.
  // Native owner policy: caller provides a dedicated 12-byte list, initializes
  // once, and exclusively owns it until clear. Never pass its entries to
  // value destruction or the original polymorphic-list destructor.
  bool InitializeResourceDescriptorList(U list){
    std::lock_guard lock(mutex_);if(!list)return false;
    InitializeOriginalVmPointerList(list,values_);return true;
  }
  U ParseOwnedResourceExpression(U cursor,U scratch,U capacity,U list,U slot){
    std::lock_guard lock(mutex_);
    return ParseGuardedVmOwnedResourceExpression(cursor,scratch,capacity,list,slot,values_,ops_);
  }
  std::optional<U> ResourceDescriptorListCount(U list){
    std::lock_guard lock(mutex_);if(!list)return std::nullopt;
    return values_.ReadWord(list+4u);
  }
  std::optional<std::pair<std::string,U>> ReadResourceDescriptorListEntry(U list,U index){
    std::lock_guard lock(mutex_);
    if(!list||index>=values_.ReadWord(list+4u))return std::nullopt;
    const auto base=ResolveOriginalVmPointerListToken(values_.ReadWord(list),values_);
    const auto p=values_.ReadWord(base+4u*index);if(!p)return std::nullopt;
    const auto category=values_.ReadWord(p+4u);if(category>=kOriginalVmResourceCategoryCount)return std::nullopt;
    auto text=ReadStringToken(values_.ReadWord(p));if(!text)return std::nullopt;
    return std::pair<std::string,U>{std::move(*text),category};
  }
  bool ClearResourceDescriptorList(U list){
    std::lock_guard lock(mutex_);if(!list)return false;
    ClearGuardedVmResourceDescriptorList(list,values_);return true;
  }
  U ParseResourceExpression(U cursor,U scratch,U capacity){
    std::lock_guard lock(mutex_);
    return ParseGuardedVmResourceExpression(cursor,scratch,capacity,values_,ops_);
  }
  bool SetReferencePath(U p,U text){
    std::lock_guard lock(mutex_);
    if(!p)return false;
    const auto type=values_.ReadWord(p);
    if((type!=0x82001cf8u&&type!=0x82072db8u)||values_.ReadWord(p+8u)||values_.ReadWord(p+16u))return false;
    SetOriginalVmReferencePath(p,text,ops_);return true;
  }
  bool ParseReference(U p,U text,U parse_scratch){
    std::lock_guard lock(mutex_);
    if(!p||!text)return false;
    const auto type=values_.ReadWord(p);
    return (type==0x82001cf8u||type==0x82072db8u)&&!values_.ReadWord(p+8u)&&!values_.ReadWord(p+16u)&&
      ParseOriginalVmReferenceValue(p,text,parse_scratch,ops_);
  }
  std::optional<U> ReadReference(U p){
    std::lock_guard lock(mutex_);
    if(!p||values_.ReadWord(p)!=0x82001cf8u||values_.ReadWord(p+16u))return std::nullopt;
    return values_.ReadWord(p+12u);
  }
  U ConvertReferenceNumeric(U p,U type){
    std::lock_guard lock(mutex_);
    if(!p)return 0u;
    const auto vtable=values_.ReadWord(p);
    return (vtable==0x82001cf8u||vtable==0x82072db8u)&&!values_.ReadWord(p+16u)?ConvertOriginalVmReferenceNumeric(p,type,values_):0u;
  }
  std::optional<std::array<U,2>> ReadDerivedReference(U p){
    std::lock_guard lock(mutex_);
    if(!p||values_.ReadWord(p)!=0x82072db8u||values_.ReadWord(p+16u))return std::nullopt;
    return std::array<U,2>{values_.ReadWord(p+12u),values_.ReadWord(p+20u)};
  }
  // Only the two verified integer/reference formatter literals. Caller
  // supplies 36 writable nonaliasing bytes, exclusive to the domain.
  // Guarded allocation is deliberate; no external virtual callbacks.
  U ConvertIntegerReferenceToString(U p,U format_scratch){
    std::lock_guard lock(mutex_);
    if(!p)return 0u;
    const auto type=values_.ReadWord(p);
    if(type!=0x82000498u&&((type!=0x82001cf8u&&type!=0x82072db8u)||values_.ReadWord(p+16u)))return 0u;
    OriginalVmFormatCall call;
    if(!BuildOriginalVmFormatCall(type==0x82000498u?0x826b3230u:0x826c6c98u,p,call,ops_))return 0u;
    const U buffer=format_scratch+20u;std::int32_t length=0;
    if(!FormatOriginalVmIntegerLiteral(buffer,16u,call,format_scratch,length,ops_)||length<0||length>=16)return 0u;
    const auto out=values_.AllocateVmValue(16u,16u);
    if(!out)return 0u;
    InitializeOriginalVmStringValue(out,0u,values_);
    if(values_.TryAssignString(out+12u,buffer,static_cast<U>(length)))return out;
    DeleteOriginalVmStringValue(out,1u,values_);return 0u;
  }
  // Exact float/vector VM literals. Caller provides 618 writable bytes
  // of nonaliasing scratch, exclusive to this domain. Ops must implement
  // the verified fixed-format memory/locale contract. Guarded allocation,
  // no external virtual callbacks or original runtime replacement.
  U ConvertFloatingToString(U p,U format_scratch){
    std::lock_guard lock(mutex_);
    if(!p)return 0u;
    const auto type=values_.ReadWord(p);
    const U method=type==0x82000430u?0x826b2cd0u:type==0x82000ed8u?0x826c4180u:type==0x820735f0u?0x826edff8u:0u;
    if(!method)return 0u;
    OriginalVmFormatCall call;
    if(!BuildOriginalVmFormatCall(method,p,call,ops_))return 0u;
    const U buffer=format_scratch+426u;std::int32_t length=0;
    if(!FormatOriginalVmFloatingLiteral(buffer,192u,call,format_scratch,length,ops_)||length<0||length>=192)return 0u;
    const auto out=values_.AllocateVmValue(16u,16u);
    if(!out)return 0u;
    InitializeOriginalVmStringValue(out,0u,values_);
    if(values_.TryAssignString(out+12u,buffer,static_cast<U>(length)))return out;
    DeleteOriginalVmStringValue(out,1u,values_);return 0u;
  }
  U ConvertByte(U p,U type){
    std::lock_guard lock(mutex_);
    return p?values_.ConvertKnownByteGuarded(p,type):0u;
  }
  U CreateString(U text,U length){
    std::lock_guard lock(mutex_);
    const auto p=values_.AllocateVmValue(16u,16u);
    if(!p)return 0u;
    InitializeOriginalVmStringValue(p,0u,values_);
    if(values_.TryAssignString(p+12u,text,length))return p;
    DeleteOriginalVmStringValue(p,1u,values_);return 0u;
  }
  bool SetString(U p,U text,U length){
    std::lock_guard lock(mutex_);
    return p&&values_.ReadWord(p)==0x820272b8u&&values_.TryAssignString(p+12u,text,length);
  }
  std::optional<U> ReadScalar(U p){
    std::lock_guard lock(mutex_);
    if(!p)return std::nullopt;
    const auto type=values_.ReadWord(p);
    if(type==0x82000500u)return values_.ReadByte(p+12u);
    if(type==0x82000498u)return values_.ReadWord(p+12u);
    return std::nullopt;
  }
  // Return an owned host snapshot, never an address into movable storage.
  // With the enabled manager, odd string tokens are exactly 4096-byte
  // raw page requests (including general-heap fallback). Other tokens
  // resolve to pool payloads or managed physical blocks.
  std::optional<std::string> ReadString(U p){
    std::lock_guard lock(mutex_);
    if(!p||values_.ReadWord(p)!=0x820272b8u)return std::nullopt;
    return ReadStringToken(values_.ReadWord(p+12u));
  }
  // Exclusive, unobserved values only; reference/observer lifetime is
  // still the caller's responsibility. No arbitrary/stale token guarantee.
  bool DestroyValue(U p){std::lock_guard lock(mutex_);return DestroyValueUnlocked(p);}
  // Caller supplies exclusive initialized list/cursor and >=16 writable
  // nonaliasing scratch bytes. Optional owner is a separate descriptor
  // list; descriptor retention on later list failure is intentional.
  bool InitializeLiteralList(U list){std::lock_guard lock(mutex_);if(!list)return false;InitializeOriginalVmPointerList(list,values_);return true;}
  U ParseLiteral(U cursor,U scratch,U capacity,U owner,OriginalVmLiteralDiagnostic& diagnostic){
    std::lock_guard lock(mutex_);diagnostic={};if(!cursor||!scratch||capacity<16u||!values_.ReadWord(cursor))return 0u;
    GuardedVmLiteralDomain adapter(values_,ops_,[&](U p){DestroyValueUnlocked(p);},scratch,capacity,diagnostic);
    return DispatchOriginalVmLiteral(cursor,0u,owner,adapter);
  }
  bool ParseLiteralList(U list,U cursor,U scratch,U capacity,U owner,OriginalVmLiteralDiagnostic& diagnostic){
    std::lock_guard lock(mutex_);diagnostic={};if(!list||!cursor||!scratch||capacity<16u||!values_.ReadWord(cursor)||list==owner)return false;
    GuardedVmLiteralDomain adapter(values_,ops_,[&](U p){DestroyValueUnlocked(p);},scratch,capacity,diagnostic);
    return ParseOriginalVmExpressionList(list,cursor,0u,owner,adapter);
  }
  // Borrowed token: caller must keep the exclusively owned list alive,
  // and never independently destroy an entry. No stale-token guarantee.
  U ReadLiteralListEntry(U list,U index){
    std::lock_guard lock(mutex_);if(!list||index>=values_.ReadWord(list+4u))return 0u;
    return values_.ReadWord(ResolveOriginalVmPointerListToken(values_.ReadWord(list),values_)+4u*index);
  }
  bool ClearLiteralList(U list){
    std::lock_guard lock(mutex_);if(!list)return false;
    const auto base=ResolveOriginalVmPointerListToken(values_.ReadWord(list),values_),n=values_.ReadWord(list+4u);
    for(U i=0;i<n;++i){const auto p=values_.ReadWord(base+4u*i);if(p)DestroyValueUnlocked(p);}
    return ResizeOriginalVmPointerList(list,0u,0u,values_);
  }
  void Reclaim(){std::lock_guard lock(mutex_);heap_.ReclaimHeap(manager_,1u,1u);}
};
} // namespace hulk::eor::source_fields
