#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <span>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace hulk::eor::source_fields {
// Real synchronous host file handles. Source handles are non-reused 32-bit
// tokens, never truncated HANDLEs. POSIX supports only the ordinary file
// access subset for portable regression, not Windows sharing semantics.
class NativeFileHandles {
 public:
  using U=std::uint32_t;
  static constexpr U Invalid=0xffffffffu;
 private:
#ifdef _WIN32
  using Handle=HANDLE;
  static void CloseRaw(Handle h){(void)::CloseHandle(h);}
  static U Error(){return ::GetLastError();}
#else
  using Handle=int;
  static void CloseRaw(Handle h){(void)::close(h);}
  static U Error(){switch(errno){case ENOENT:return 2u;case EACCES:case EPERM:return 5u;case EBADF:return 6u;case ENOMEM:return 8u;case EEXIST:return 80u;case ENOSPC:return 112u;case EINVAL:return 87u;default:return 31u;}}
#endif
  std::mutex mutex_;std::map<U,Handle> handles_;U next_=1u;
  inline static thread_local U error_=0u;
  Handle* Find(U token){auto i=handles_.find(token);if(i==handles_.end()){error_=6u;return nullptr;}return &i->second;}
 public:
  NativeFileHandles()=default;
  NativeFileHandles(const NativeFileHandles&)=delete;
  NativeFileHandles& operator=(const NativeFileHandles&)=delete;
  ~NativeFileHandles(){for(auto& entry:handles_)CloseRaw(entry.second);}
  static U LastError(){return error_;}
  static void SetError(U e){error_=e;}
  std::size_t Count(){std::scoped_lock lock(mutex_);return handles_.size();}
  U Open(const std::string& path,U access,U share,U disposition,U attributes){
    std::scoped_lock lock(mutex_);
    if(next_==Invalid){error_=4u;return Invalid;}
    if(path.empty()||path.find('\0')!=std::string::npos){error_=87u;return Invalid;}
#ifdef _WIN32
    auto h=::CreateFileA(path.c_str(),access,share,nullptr,disposition,attributes,nullptr);
    if(h==INVALID_HANDLE_VALUE){error_=Error();return Invalid;}
    error_=::GetLastError();
#else
    if((access!=0x80000000u&&access!=0x40000000u&&access!=0xc0000000u)||share!=3u||attributes!=128u){error_=87u;return Invalid;}
    int flags=access==0x80000000u?O_RDONLY:access==0x40000000u?O_WRONLY:O_RDWR;
    switch(disposition){case 1:flags|=O_CREAT|O_EXCL;break;case 2:flags|=O_CREAT|O_TRUNC;break;case 3:break;case 4:flags|=O_CREAT;break;case 5:flags|=O_TRUNC;break;default:error_=87u;return Invalid;}
    auto h=::open(path.c_str(),flags|O_CLOEXEC,0666);if(h<0){error_=Error();return Invalid;}error_=0u;
#endif
    auto token=next_++;try{handles_.emplace(token,h);}catch(...){CloseRaw(h);throw;}return token;
  }
  bool Close(U token){std::scoped_lock lock(mutex_);auto h=Find(token);if(!h)return false;
#ifdef _WIN32
    if(!::CloseHandle(*h)){error_=Error();return false;}
    handles_.erase(token);return true;
#else
    // On Linux close releases the descriptor even on EINTR; never retry a
    // numeric fd that the OS may already have reassigned.
    auto result=::close(*h);if(result)error_=Error();handles_.erase(token);return result==0;
#endif
  }
  bool Read(U token,std::span<std::byte> bytes,U& count){std::scoped_lock lock(mutex_);count=0u;auto h=Find(token);if(!h)return false;if(bytes.size()>Invalid){error_=87u;return false;}
#ifdef _WIN32
    DWORD n=0;auto ok=::ReadFile(*h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr);count=n;if(!ok)error_=Error();return ok!=0;
#else
    auto n=::read(*h,bytes.data(),bytes.size());if(n<0){error_=Error();return false;}count=static_cast<U>(n);return true;
#endif
  }
  bool Write(U token,std::span<const std::byte> bytes,U& count){std::scoped_lock lock(mutex_);count=0u;auto h=Find(token);if(!h)return false;if(bytes.size()>Invalid){error_=87u;return false;}
#ifdef _WIN32
    DWORD n=0;auto ok=::WriteFile(*h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr);count=n;if(!ok)error_=Error();return ok!=0;
#else
    auto n=::write(*h,bytes.data(),bytes.size());if(n<0){error_=Error();return false;}count=static_cast<U>(n);return true;
#endif
  }
  U Seek(U token,U offset,U origin){std::scoped_lock lock(mutex_);auto h=Find(token);if(!h)return Invalid;if(origin>2u){error_=87u;return Invalid;}auto delta=std::bit_cast<std::int32_t>(offset);
#ifdef _WIN32
    ::SetLastError(0);auto result=::SetFilePointer(*h,delta,nullptr,origin);error_=Error();return result;
#else
    auto old=::lseek(*h,0,SEEK_CUR);if(old<0){error_=Error();return Invalid;}
    auto result=::lseek(*h,delta,origin==0u?SEEK_SET:origin==1u?SEEK_CUR:SEEK_END);
    if(result<0){error_=Error();return Invalid;}if(static_cast<std::uint64_t>(result)>Invalid){(void)::lseek(*h,old,SEEK_SET);error_=87u;return Invalid;}error_=0u;return static_cast<U>(result);
#endif
  }
  bool Size(U token,std::uint64_t& size){std::scoped_lock lock(mutex_);auto h=Find(token);if(!h)return false;
#ifdef _WIN32
    LARGE_INTEGER n{};if(!::GetFileSizeEx(*h,&n)){error_=Error();return false;}size=static_cast<std::uint64_t>(n.QuadPart);return true;
#else
    struct stat s{};if(::fstat(*h,&s)){error_=Error();return false;}size=static_cast<std::uint64_t>(s.st_size);return true;
#endif
  }
  bool Flush(U token){std::scoped_lock lock(mutex_);auto h=Find(token);if(!h)return false;
#ifdef _WIN32
    if(!::FlushFileBuffers(*h)){error_=Error();return false;}
#else
    if(::fsync(*h)){error_=Error();return false;}
#endif
    return true;
  }
};
// Memory supplies checked byte spans for source-width addresses and
// big-endian ReadWord/WriteWord. Spans must remain valid for the synchronous
// call. No direct reinterpretation of a source address as a host pointer.
template<class Memory> class OriginalFileHandleServices {
  using U=std::uint32_t;Memory& m_;NativeFileHandles handles_;
 public:
  explicit OriginalFileHandleServices(Memory& memory):m_(memory){}
  NativeFileHandles& Handles(){return handles_;}
  U CallOriginalFileStreamOpenHandle(U path,U access,U share,U security,U disposition,U attributes,U template_handle){
    if(security||template_handle){NativeFileHandles::SetError(87u);return NativeFileHandles::Invalid;}
    std::string text;for(U i=0;i<260u;++i){if(path>0xffffffffu-i)break;auto b=m_.ReadSpan(path+i,1u);if(b.size()!=1u)break;char c=static_cast<char>(std::to_integer<unsigned char>(b[0]));if(!c)return handles_.Open(text,access,share,disposition,attributes);text+=c;}
    NativeFileHandles::SetError(87u);return NativeFileHandles::Invalid;
  }
  U CallOriginalFileStreamRead(U h,U d,U n,U out,U over){auto dst=m_.WriteSpan(d,n);auto result=m_.WriteSpan(out,4u);if(result.size()!=4u||over||dst.size()!=n){NativeFileHandles::SetError(87u);return 0u;}U count=0;auto ok=handles_.Read(h,dst,count);m_.WriteWord(out,count);return ok;}
  U CallOriginalFileStreamWrite(U h,U s,U n,U out,U over){auto src=m_.ReadSpan(s,n);auto result=m_.WriteSpan(out,4u);if(result.size()!=4u||over||src.size()!=n){NativeFileHandles::SetError(87u);return 0u;}U count=0;auto ok=handles_.Write(h,src,count);m_.WriteWord(out,count);return ok;}
  U CallOriginalFileStreamSetPointer(U h,U offset,U hi,U origin){if(hi){NativeFileHandles::SetError(87u);return NativeFileHandles::Invalid;}return handles_.Seek(h,offset,origin);}
  U CallOriginalFileStreamGetSize(U h,U out){if(m_.WriteSpan(out,8u).size()!=8u){NativeFileHandles::SetError(87u);return 0u;}std::uint64_t size=0;if(!handles_.Size(h,size))return 0u;m_.WriteWord(out,static_cast<U>(size>>32u));m_.WriteWord(out+4u,static_cast<U>(size));return 1u;}
  U CallOriginalFileStreamFlush(U h){return handles_.Flush(h);}
  U CallOriginalFileStreamLastError(){return NativeFileHandles::LastError();}
  void CallOriginalFileStreamSetError(U e){NativeFileHandles::SetError(e);}
  void CallOriginalDisposalCloseHandle(U h){(void)handles_.Close(h);}
};
} // namespace hulk::eor::source_fields
