#pragma once
#include "eor_original_filesystem_shared_buffer.h"
#include <array>
#include <exception>

namespace hulk::eor::source_fields {
// Native-only transaction for the seven default factory registrations.
// Source assumes successful allocation and publishes initialized early.
// Roll back new allocations and header without walking a partial tree.
// Requires unused, externally serialized filesystem and nonthrowing
// backing callbacks. Reuses original allocation and balancing algorithms.
template<class Ops> bool InitializeNativeFileSystemGuarded(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  using U=std::uint32_t;
  if(ops.ReadByte(fs+52u)||ops.ReadWord(fs+4u)||ops.ReadWord(fs+8u)||ops.ReadWord(fs+20u)||ops.ReadWord(fs+56u))return false;
  struct Failed{};
  struct Transaction{
    Ops& ops;
    enum class Kind{Pool,Record,Buffer,Path};
    struct Entry{U p,n,b;Kind kind;};
    // Seven tuples * (4 nodes, 4 records, 3 child tables), plus shared buffer and storage.
    std::array<Entry,79> entries{};std::size_t used=0;
    U Track(U p,U n,U b,Kind kind){if(!p)throw Failed{};entries[used++]={p,n,b,kind};return p;}
    void CheckCapacity(){if(used==entries.size())throw Failed{};}
    U ReadWord(U a){return ops.ReadWord(a);}U ReadByte(U a){return ops.ReadByte(a);}
    void WriteWord(U a,U v){ops.WriteWord(a,v);}void WriteByte(U a,U v){ops.WriteByte(a,v);}
    U AllocateVmValue(U n,U b){CheckCapacity();return Track(ops.AllocateVmValue(n,b),n,b,Kind::Pool);}
    U CallOriginalFileSystemAllocateRecord(U n){CheckCapacity();return Track(ops.CallOriginalFileSystemAllocateRecord(n),n,0u,Kind::Record);}
    U CallOriginalSharedBufferAllocate(U n,U a){CheckCapacity();return Track(ops.CallOriginalSharedBufferAllocate(n,a),n,a,Kind::Buffer);}
    U CallOriginalArchivePathAllocate(U n){CheckCapacity();return Track(ops.CallOriginalArchivePathAllocate(n),n,0u,Kind::Path);}
    // Default tuples have no names or replacements. These general registry
    // operations are instantiated but unreachable during this transaction.
    void ReleaseVmValue(U,U,U){std::terminate();}
    void CallOriginalArchivePathFree(U){std::terminate();}
    void Rollback(){while(used){const auto e=entries[--used];switch(e.kind){
      case Kind::Pool:ops.ReleaseVmValue(e.p,e.n,e.b);break;
      case Kind::Record:ops.CallOriginalFileSystemFreeRecord(e.p);break;
      case Kind::Buffer:ops.CallOriginalSharedBufferFree(e.p);break;
      case Kind::Path:ops.CallOriginalArchivePathFree(e.p);break;
    }}}
  } tx{ops};
  constexpr std::array<U,6> offsets={4u,8u,12u,16u,52u,56u};
  std::array<U,offsets.size()> before{};for(std::size_t i=0;i<offsets.size();++i)before[i]=ops.ReadWord(fs+offsets[i]);
  try{
    return InitializeOriginalFileSystemWithSharedBuffer(fs,flags,count,tx);
  }catch(const Failed&){
    for(std::size_t i=0;i<offsets.size();++i)ops.WriteWord(fs+offsets[i],before[i]);
    tx.Rollback();return false;
  }
}
} // namespace hulk::eor::source_fields
