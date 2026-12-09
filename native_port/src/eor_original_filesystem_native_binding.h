#pragma once
#include "eor_native_file_handles.h"
#include "eor_original_filesystem_shutdown.h"
#include "eor_native_filesystem_init.h"
#include "eor_native_archive_transaction.h"
#include <stdexcept>

namespace hulk::eor::source_fields {
// Binds known USA stream virtuals to recovered code, leaving the address
// space, actual allocator, locks, path splitting and error reporting to the
// host. Scratch regions are caller-owned (736,128,16,8 bytes respectively).
// Serialize the complete filesystem operation (not only individual OS calls).
// Filesystem-only: do not route thread/semaphore closes to this handle table.
// No installation of a game hook or substitution of unknown resource classes.
template<class Backing> class OriginalNativeFileSystemBinding:public Backing {
  using U=std::uint32_t;
  U fs_scratch_,mode_scratch_,access_scratch_,io_scratch_;
  OriginalFileHandleServices<Backing> io_;
 public:
  template<class... Args> OriginalNativeFileSystemBinding(U fs,U mode,U access,U io,Args&&... args):Backing(static_cast<Args&&>(args)...),fs_scratch_(fs),mode_scratch_(mode),access_scratch_(access),io_scratch_(io),io_(*this){}
  NativeFileHandles& Handles(){return io_.Handles();}
  bool HasString(U p,U limit){if(!p)return false;for(U i=0;i<limit;++i){if(p>0xffffffffu-i)return false;auto b=this->ReadSpan(p+i,1u);if(b.size()!=1u)return false;if(b[0]==std::byte{0})return true;}return false;}
  U CallOriginalFileStreamOpenHandle(U p,U a,U s,U sec,U d,U f,U t){return io_.CallOriginalFileStreamOpenHandle(p,a,s,sec,d,f,t);}
  U CallOriginalFileStreamRead(U h,U d,U n,U out,U over){return io_.CallOriginalFileStreamRead(h,d,n,out,over);}
  U CallOriginalFileStreamWrite(U h,U s,U n,U out,U over){return io_.CallOriginalFileStreamWrite(h,s,n,out,over);}
  U CallOriginalFileStreamSetPointer(U h,U off,U hi,U origin){return io_.CallOriginalFileStreamSetPointer(h,off,hi,origin);}
  U CallOriginalFileStreamGetSize(U h,U out){return io_.CallOriginalFileStreamGetSize(h,out);}
  U CallOriginalFileStreamFlush(U h){return io_.CallOriginalFileStreamFlush(h);}
  U CallOriginalFileStreamLastError(){return io_.CallOriginalFileStreamLastError();}
  void CallOriginalFileStreamSetError(U e){io_.CallOriginalFileStreamSetError(e);}
  void CallOriginalDisposalCloseHandle(U h){io_.CallOriginalDisposalCloseHandle(h);}
  U CallOriginalFileStreamMode(U f,U p){if(f!=0x826f5488u)throw std::logic_error("unknown stream mode virtual");return this->ReadWord(p+780u);}
  U CallOriginalFileStreamErrorName(U f,U p){if(f!=0x826f54a8u)throw std::logic_error("unknown stream error-name virtual");return p+4u;}
  void CallOriginalFileStreamSeek(U f,U p,U off,U origin){if(f==0x826f52d8u)(void)SeekOriginalFileStream(p,off,origin,*this);else if(f==0x826f5bb8u)(void)SeekOriginalBufferedFileStream(p,off,origin,*this);else throw std::logic_error("unknown stream seek virtual");}
  void CallOriginalFileStreamDelete(U f,U p,U flags){if(f!=0x826f57d0u&&f!=0x826f5d18u)throw std::logic_error("unknown stream destructor");(void)DestroyOriginalFileStreamWithSharedBuffer(p,flags,f==0x826f5d18u,*this);}
  void CallOriginalFileSystemCloseVirtual(U f,U p){if(f==0x826f51a8u)CloseOriginalFileStreamHandle(p,*this);else if(f==0x826f5e80u)CloseOriginalBufferedFileStream(p,*this);else throw std::logic_error("unknown stream close virtual");}
  U CallOriginalFileSystemStreamFactory(U f,U p,U path,U fmt,U flags,U third,U kind,U type){
    // The original copies format at +775. Admit only a complete short mode
    // string and newly owned streams on this native boundary.
    if(p)return 0u;
    if(!HasString(fmt,5u)||!HasString(path,260u))return 0u;
    if(f!=0x826f5968u&&f!=0x826f5d78u)throw std::logic_error("unknown stream factory");
    // Reserve the active-list node before the factory allocates the stream.
    // The source silently skips registration on node OOM, but still opens
    // the handle and increments the counter. Never admit such a stream.
    const auto node=this->AllocateVmValue(12u,12u);if(!node)return 0u;
    struct PreparedServices:NativeFileStreamIoServices<OriginalNativeFileSystemBinding>{
      U node;
      void CallOriginalFileStreamBaseConstruct(U stream){
        auto& ops=this->ops;
        (void)RegisterOriginalFileStreamWithQueue(stream,ops,[&](U list,U p){AppendPreparedOriginalWorldActivation(list,p,node,ops);node=0u;});
      }
    } services{{{*this,access_scratch_}},node};
    const auto result=f==0x826f5968u?CreateOriginalFileStreamWithServices(p,path,fmt,flags,third,kind,mode_scratch_,*this,services):CreateOriginalBufferedFileStreamWithServices<true>(p,path,fmt,flags,third,kind,type,mode_scratch_,*this,services);
    if(services.node)this->ReleaseVmValue(services.node,12u,12u);
    return result;
  }
  bool Open(U fs,U out,U path,U fmt,U first,U flags,U third,U kind,U type){
    if(this->ReadWord(OriginalFileSystemGlobal)!=fs||this->ReadWord(fs)!=OriginalFileSystemVtable||!HasString(path,260u)||!HasString(fmt,5u)||this->WriteSpan(out,4u).size()!=4u||this->ReadWord(out))return false;
    if(!this->ReadByte(fs+52u)){
      if(this->ReadWord(OriginalFileSystemVtable+12u)!=0x826ce030u)throw std::logic_error("unknown filesystem initializer");
      if(!InitializeNativeFileSystemGuarded(fs,0u,0xffffffffu,*this))return false;
    }
    return OpenOriginalFileSystemStream(fs,out,path,fmt,first,flags,third,kind,type,fs_scratch_,*this,[](auto,auto,auto,auto){std::terminate();});
  }
  U CallOriginalDisposalFileSystem(){return this->ReadWord(OriginalFileSystemGlobal);}
  void CallOriginalDisposalOpenStream(U f,U fs,U out,U path,U fmt,U first,U flags,U third,U kind,U type){if(f!=0x826f4908u)throw std::logic_error("unknown filesystem open virtual");(void)Open(fs,out,path,fmt,first,flags,third,kind,type);}
  void CallOriginalDisposalCloseStream(U f,U,U slot){if(f!=0x826f4148u)throw std::logic_error("unknown filesystem close virtual");CloseOriginalFileSystemStream(slot,*this);}
  // Native-only policy: failed replacement preserves the old live stream
  // and path. The caller must propagate failure before request admission.
  bool TryOpenArchive(U owner,U index,U mode,U close_scratch,U path_scratch){
    const auto fs=CallOriginalDisposalFileSystem();if(!fs||this->ReadWord(fs)!=OriginalFileSystemVtable||!OriginalArchiveModeFits(mode))return false;
    return TryOpenNativeArchiveTransactional(owner,index,mode,close_scratch,path_scratch,*this);
  }
  U Read(U p,U dest,U count){
    if(this->WriteSpan(dest,count).size()!=count)return 0u;
    auto f=this->ReadWord(this->ReadWord(p)+4u);
    if(f==0x826f5200u)return ReadOriginalFileStream(p,dest,count,io_scratch_,*this);
    if(f==0x826f6198u){const auto pos=this->ReadWord(p+808u),b=this->ReadWord(p+812u);
      // Source seeks use signed 32-bit distances. Reject out-of-domain
      // positions and inconsistent shared capacity rather than copying stale data.
      if(pos>0x7fffffffu||count>0x7fffffffu-pos)return 0u;
      if(b){const auto cap=this->ReadWord(b+8u),override_size=this->ReadWord(p+820u);if(!cap||cap>0x7fffffffu||(OriginalPositiveWord(override_size)&&override_size>cap)||!this->ReadWord(b+4u))return 0u;}
      return ReadOriginalBufferedFileStream<true>(p,dest,count,io_scratch_+4u,io_scratch_,*this);
    }
    throw std::logic_error("unknown stream read virtual");
  }
  // Known file-stream virtuals used by the recovered serialized reader.
  // Only this filesystem's live streams are supported; compressed or other
  // stream classes need their own dispatch. The reader's null destination
  // skip path calls Seek, not Read. Operations remain externally serialized.
  U CallOriginalDatasetTell(U f,U p){
    if(f==0x826f53a8u)return TellOriginalFileStream(p,*this);
    if(f==0x826f5b80u)return TellOriginalBufferedFileStream(p,*this);
    throw std::logic_error("unknown dataset stream tell virtual");
  }
  U CallOriginalReaderStreamSeek(U f,U p,U off,U origin){
    if(origin>2u)throw std::logic_error("invalid dataset stream seek origin");
    if(f==0x826f52d8u)return SeekOriginalFileStream(p,off,origin,*this);
    if(f==0x826f5bb8u)return SeekOriginalBufferedFileStream(p,off,origin,*this);
    throw std::logic_error("unknown dataset stream seek virtual");
  }
  U CallOriginalReaderStreamRead(U f,U p,U dest,U count){
    if(f!=0x826f5200u&&f!=0x826f6198u)throw std::logic_error("unknown dataset stream read virtual");
    return Read(p,dest,count);
  }
  U CallOriginalReaderStreamWrite(U f,U p,U src,U count){
    if(f==0x826f5bb0u)return 0u; // original buffered write leaf
    if(f!=0x826f52a0u)throw std::logic_error("unknown dataset stream write virtual");
    if(this->ReadSpan(src,count).size()!=count)return 0u;
    return WriteOriginalFileStream(p,src,count,io_scratch_,*this);
  }
  bool Shutdown(U fs){if(this->ReadWord(OriginalFileSystemGlobal)!=fs||this->ReadWord(fs)!=OriginalFileSystemVtable||Handles().Count())return false;return DestroyQuiescentOriginalFileSystem(fs,*this);}
};
// Exact allocation ABI mapping observed at 826B42E0/826B4450/826B4320,
// 826BB4A0/826BA128 and 826B29A0/826B2720. Heap is the existing recovered
// OriginalVmHeapArenaBackend (or equivalent contract). No new pool algorithm.
// Calls must be serialized and the source heap initialized by its owner.
template<class Heap> struct OriginalFileSystemHeapServices {
  using U=std::uint32_t;Heap& heap;U manager,scratch;
  U AllocateVmValue(U n,U bucket){return heap.AcquireSmallPool(n,bucket);}
  void ReleaseVmValue(U p,U n,U bucket){heap.ReleaseSmallPool(p,n,bucket);}
  U CallOriginalFileSystemAllocateRecord(U n){return heap.AllocateVmRaw(n,4u,0u,1u);}
  void CallOriginalFileSystemFreeRecord(U p){heap.ReleaseVmRawAllocation(p);}
  U CallOriginalArchivePathAllocate(U n){return heap.AllocateVmRaw(n,4u,0u,1u);}
  void CallOriginalArchivePathFree(U p){heap.ReleaseVmRawAllocation(p);}
  U CallOriginalSharedBufferAllocate(U n,U a){return heap.AllocateVmRaw(n,a,0u,1u);}
  void CallOriginalSharedBufferFree(U p){heap.ReleaseVmRawAllocation(p);}
  U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){return heap.AllocateGuarded(manager,a,b,n,align,0u,0u,scratch);}
  void CallOriginalDisposalDescriptorRelease(U p){heap.Release(manager,p);}
};
} // namespace hulk::eor::source_fields
