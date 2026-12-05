#pragma once
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 826B2354..826B23DC, called by 826B2720. The original pool
// recycles storage by overwriting only its first word, not by freeing
// the backing allocation here. Ops models the source lock and storage.
// Precondition: valid manager, bucket, size class and live block. This
// is not a thread-safe native allocator or permission to use freed memory.
template<class Ops> void ReleaseOriginalPoolBlock(std::uint32_t manager,
    std::uint32_t block,std::uint32_t size,std::uint32_t bucket,Ops& ops) {
  if(!block)return;
  if(bucket>=53u)throw std::out_of_range("original pool bucket");
  const auto lock=manager+244u;
  ops.LockPool(lock,0xffffffffu);
  auto pool=std::uint32_t{};
  const bool cached=ops.ReadWord(manager+216u)==size;
  if(cached)pool=ops.ReadWord(manager+212u);
  else {
    pool=ops.ReadWord(manager+4u*bucket);
    while(pool && ops.ReadWord(pool)!=size)pool=ops.ReadWord(pool+4u);
  }
  if(!pool){ops.UnlockPool(lock);throw std::invalid_argument("original pool size class missing");}
  if(!cached) {
    ops.WriteWord(manager+212u,pool);
    ops.WriteWord(manager+216u,size);
  }
  ops.WriteWord(block,ops.ReadWord(pool+8u));
  ops.WriteWord(pool+20u,ops.ReadWord(pool+20u)-1u);
  ops.WriteWord(pool+8u,block);
  ops.UnlockPool(lock);
}
// USA 825F0A54..825F0AE4. Decoder allocations are released in source
// order (+0, +8, +4) using the exact size classes and bucket numbers.
// Resource count is signed; original rereads the table base each iteration.
template<class Ops> void ReleaseOriginalTrackDecoderStorage(std::uint32_t owner,
    std::uint32_t track,Ops& ops) {
  if(!ops.ReadWord(track+192u))return;
  const auto count=std::bit_cast<std::int32_t>(ops.ReadWord(ops.ReadWord(owner+28u)+24u));
  for(std::int32_t i=0;i<count;++i) {
    const auto row=ops.ReadWord(track+192u)+12u*static_cast<std::uint32_t>(i);
    ops.ReleaseBlock(ops.ReadWord(row),124u,18u);
    ops.ReleaseBlock(ops.ReadWord(row+8u),132u,26u);
    ops.ReleaseBlock(ops.ReadWord(row+4u),132u,26u);
  }
  const auto bytes=12u*static_cast<std::uint32_t>(count);
  ops.ReleaseBlock(ops.ReadWord(track+192u),bytes,bytes%53u);
  ops.WriteWord(track+192u,0u);
}
// USA 825CBFE0..825CC034. Manager-owned resources use a different
// release route; unmanaged resources invoke vslot+64 BEFORE refcount
// decrement, then vslot+60 only when the resulting word is zero.
template<class Ops> void ReleaseOriginalAnimationResource(std::uint32_t resource,Ops& ops) {
  if(const auto manager=ops.ReadWord(resource+8u)) {
    ops.ReleaseManagedResource(manager,resource);return;
  }
  ops.CallResourceVirtual(ops.ReadWord(ops.ReadWord(resource)+64u),resource);
  const auto count=ops.ReadWord(resource+16u)-1u;
  ops.WriteWord(resource+16u,count);
  if(!count)ops.CallResourceVirtual(ops.ReadWord(ops.ReadWord(resource)+60u),resource);
}
} // namespace hulk::eor::shared_anim
