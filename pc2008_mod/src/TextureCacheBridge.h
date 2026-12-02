#pragma once
// Original PC D3DX9 texture loading only. No dependency on Xenos or DXVK internals.
#include <windows.h>
#include <d3d9.h>
#include <bcrypt.h>
#include <vector>
#include <string>
#include <cstring>
#include <mutex>
#include "../bridge/tools/DdsCacheFormat.h"
#include "TextureLoadPolicy.h"
#include "TextureMipLimit.h"
#include "XboxArchiveTextures.h"

namespace hulkpc::texturecache {
using Basic=HRESULT (WINAPI*)(IDirect3DDevice9*,const void*,UINT,IDirect3DTexture9**);
using Ex=HRESULT (WINAPI*)(IDirect3DDevice9*,const void*,UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,PALETTEENTRY*,IDirect3DTexture9**);
// D3DXIMAGE_INFO ABI from D3dx9tex.h. Resolve the exact game's D3DX35
// export rather than adding a dependency on a newer legacy DX SDK.
struct SourceImageInfo {
  UINT width,height,depth,levels;
  D3DFORMAT format;
  D3DRESOURCETYPE resourceType;
  UINT fileFormat;
};
static_assert(sizeof(SourceImageInfo)==28);
using GetImageInfo=HRESULT (WINAPI*)(const void*,UINT,SourceImageInfo*);
inline GetImageInfo originalGetImageInfo=nullptr;
inline Basic originalBasic=nullptr;
inline Ex originalEx=nullptr;
inline std::wstring root;
inline std::once_flag installOnce;
inline unsigned installed=0;
inline bool includeSameResolution=false;
inline bool preserveHdSourceInfo=false;
inline uint32_t maxReplacementDimension=0;
inline arc::Source xboxSource;
using OriginalOwnersGuard=int(*)();
inline OriginalOwnersGuard originalOwnersAllowed=nullptr;
inline volatile LONG firstReplacement=0;

inline bool Digest(const void* data,UINT size,wchar_t (&hex)[65]) {
  static BCRYPT_ALG_HANDLE alg=nullptr;
  static std::once_flag once;
  std::call_once(once,[]{ BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0); });
  if(!alg)return false;
  BCRYPT_HASH_HANDLE hash=nullptr;
  if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)<0)return false;
  unsigned char bytes[32]{};
  bool ok=BCryptHashData(hash,static_cast<PUCHAR>(const_cast<void*>(data)),size,0)>=0 &&
          BCryptFinishHash(hash,bytes,sizeof(bytes),0)>=0;
  BCryptDestroyHash(hash);
  if(!ok)return false;
  constexpr wchar_t digits[]=L"0123456789abcdef";
  for(unsigned i=0;i<32;++i){hex[2*i]=digits[bytes[i]>>4];hex[2*i+1]=digits[bytes[i]&15];}
  hex[64]=0;return true;
}
inline bool ReadCacheFile(const std::wstring& path,std::vector<uint8_t>& bytes) {
  HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                          OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file==INVALID_HANDLE_VALUE)return false;
  LARGE_INTEGER length{};
  bool ok=GetFileSizeEx(file,&length) && length.QuadPart>=128 && length.QuadPart<=(64ll<<20);
  if(ok) {
    try {bytes.resize(static_cast<size_t>(length.QuadPart));}
    catch(...) {CloseHandle(file);return false;}
    DWORD got=0;
    ok=ReadFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&got,nullptr) &&
       got==bytes.size();
  }
  CloseHandle(file);
  return ok;
}
template<class AcceptCandidate>
inline bool TryLoad(IDirect3DDevice9* dev,const void* data,UINT size,const dds::Info& original,AcceptCandidate accept) {
  wchar_t hex[65]{};
  if(!Digest(data,size,hex))return false;
  const std::wstring path=root+hex+L".dds";
  std::vector<uint8_t> replacement;
  // Do not stop at a structurally valid loose DDS if native D3DX9/DXVK
  // rejects its actual resource creation. Try the independent archive
  // source, then let the original game request run untouched.
  return dds::TryUpgrades(data,size,original,includeSameResolution,replacement,
    [&](std::vector<uint8_t>& bytes){return ReadCacheFile(path,bytes);},
    [&](std::vector<uint8_t>& bytes){
      // A transformed DDS may have the same bytes as an unrelated original
      // PC resource. The offline combined package provides verified aliases
      // for both generations; never fall back to original-only ownership
      // when the virtual texture archive is active or still selectable.
      if(originalOwnersAllowed && !originalOwnersAllowed())return false;
      return xboxSource.Convert(hex,original,includeSameResolution,bytes);
    },[&](const std::vector<uint8_t>& bytes,const dds::Info&){
      // Only query caps when a real, structurally compatible candidate exists.
      // Failure leaves the original texture request completely untouched.
      D3DCAPS9 caps{};
      if(FAILED(dev->GetDeviceCaps(&caps)))return false;
      return TryReplacementMipCandidates(bytes,data,size,original,
          caps.MaxTextureWidth,caps.MaxTextureHeight,maxReplacementDimension,
          includeSameResolution,[&](const std::vector<uint8_t>& selected,const dds::Info& target){
            const ImageShape shape{target.width,target.height,target.levels,target.format};
            if(!SupportsNativeBcShape(shape,(caps.TextureCaps&D3DPTEXTURECAPS_POW2)!=0,
                (caps.TextureCaps&D3DPTEXTURECAPS_SQUAREONLY)!=0,
                (caps.TextureCaps&D3DPTEXTURECAPS_MIPMAP)!=0,caps.MaxTextureAspectRatio))
              return CandidateLoadResult::Rejected;
            return accept(selected,target);
          });
    });
}
inline CandidateLoadResult RejectedLoad(HRESULT hr) noexcept {
  return (hr==E_OUTOFMEMORY || hr==D3DERR_OUTOFVIDEOMEMORY)
      ? CandidateLoadResult::RetrySmaller : CandidateLoadResult::Rejected;
}
inline bool Accept(HRESULT hr,IDirect3DTexture9* candidate,const dds::Info& target,IDirect3DTexture9** out) {
  D3DSURFACE_DESC d{};
  if(SUCCEEDED(hr) && candidate && SUCCEEDED(candidate->GetLevelDesc(0,&d)) &&
      d.Width==target.width && d.Height==target.height &&
      d.Format==static_cast<D3DFORMAT>(target.format) &&
      candidate->GetLevelCount()==target.levels) {
    *out=candidate;
    if(InterlockedExchange(&firstReplacement,1)==0)
      OutputDebugStringA("[HulkPC] Xbox DDS cache: compatible original texture accepted by D3D9\n");
    return true;
  }
  if(candidate)candidate->Release();
  return false;
}
inline HRESULT WINAPI HookBasic(IDirect3DDevice9* dev,const void* bytes,UINT len,IDirect3DTexture9** out) {
  if(!originalBasic)return D3DERR_INVALIDCALL;
  if(dev && out)try {
    dds::Info original;
    if(dds::Parse(bytes,len,original)) {
      HRESULT accepted=D3DERR_INVALIDCALL;
      if(TryLoad(dev,bytes,len,original,[&](const std::vector<uint8_t>& cache,const dds::Info& target){
        // Basic D3DX loading requests the full chain. A partial DDS would
        // generate new levels, contrary to an authentic source replacement.
        if(!CanLoadAuthoredMipChain(Default,{target.width,target.height,target.levels,target.format}))
          return CandidateLoadResult::Rejected;
        IDirect3DTexture9* tex=nullptr;
        const HRESULT hr=originalBasic(dev,cache.data(),static_cast<UINT>(cache.size()),&tex);
        if(!Accept(hr,tex,target,out))return RejectedLoad(hr);
        accepted=hr;return CandidateLoadResult::Accepted;
      }))return accepted;
    }
  } catch(...) {}
  return originalBasic(dev,bytes,len,out);
}
inline HRESULT WINAPI HookEx(IDirect3DDevice9* dev,const void* bytes,UINT len,UINT w,UINT h,UINT levels,DWORD usage,
    D3DFORMAT format,D3DPOOL pool,DWORD filter,DWORD mipFilter,D3DCOLOR color,void* info,PALETTEENTRY* palette,IDirect3DTexture9** out) {
  if(!originalEx)return D3DERR_INVALIDCALL;
  // Explicit top-mip skips, downscaling, format conversion, mip truncation
  // and palette outputs belong to the engine. For source-info requests,
  // return metadata from the real original image (not invented DDS values).
  if(dev && out && usage==0 && !color && !palette &&
     (!info || originalGetImageInfo) && !HasExplicitMipSkip(mipFilter))try {
    dds::Info original;
    if(dds::Parse(bytes,len,original)) {
      const LoadRequest request{w,h,levels,static_cast<uint32_t>(format)};
      const ImageShape shape{original.width,original.height,original.levels,original.format};
      LoadRequest unchanged{};
      if(UpgradeRequest(request,shape,shape,unchanged,true)) {
        HRESULT accepted=D3DERR_INVALIDCALL;
        SourceImageInfo sourceInfo{};
        bool infoRead=false;
        if(TryLoad(dev,bytes,len,original,[&](const std::vector<uint8_t>& cache,const dds::Info& target){
          const ImageShape targetShape{target.width,target.height,target.levels,target.format};
          LoadRequest upgraded{};
          if(!UpgradeRequest(request,shape,targetShape,upgraded,includeSameResolution) ||
             !CanLoadAuthoredMipChain(upgraded.levels,targetShape) ||
             !AllowsSourceInfoReplacement(info!=nullptr,preserveHdSourceInfo,shape,targetShape))
            return CandidateLoadResult::Rejected;
          if(info && !infoRead) {
            // A failed candidate must not mutate caller metadata. Fetch once
            // into a local object and publish only after native GPU acceptance.
            if(FAILED(originalGetImageInfo(bytes,len,&sourceInfo)) ||
               sourceInfo.width!=shape.width || sourceInfo.height!=shape.height ||
               sourceInfo.depth!=1 || sourceInfo.levels!=shape.levels ||
               static_cast<uint32_t>(sourceInfo.format)!=shape.format ||
               sourceInfo.resourceType!=D3DRTYPE_TEXTURE)return CandidateLoadResult::Rejected;
            infoRead=true;
          }
          IDirect3DTexture9* tex=nullptr;
          const HRESULT hr=originalEx(dev,cache.data(),static_cast<UINT>(cache.size()),
              upgraded.width,upgraded.height,upgraded.levels,usage,
              static_cast<D3DFORMAT>(upgraded.format),pool,filter,mipFilter,color,nullptr,nullptr,&tex);
          if(!Accept(hr,tex,target,out))return RejectedLoad(hr);
          if(info)std::memcpy(info,&sourceInfo,sizeof(sourceInfo));
          accepted=hr;return CandidateLoadResult::Accepted;
        }))return accepted;
      }
    }
  } catch(...) {}
  return originalEx(dev,bytes,len,w,h,levels,usage,format,pool,filter,mipFilter,color,info,palette,out);
}
template<class Fn> inline bool Patch(void** slot,FARPROC exportAddress,Fn hook,Fn& original) {
  void* target=reinterpret_cast<void*>(exportAddress);
  if(!target || *slot!=target)return false;
  DWORD protect=0;
  if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&protect))return false;
  original=reinterpret_cast<Fn>(exportAddress);
  void* observed=InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(slot),reinterpret_cast<PVOID>(hook),target);
  DWORD ignored=0;VirtualProtect(slot,sizeof(void*),protect,&ignored);
  return observed==target;
}
inline unsigned Install(const wchar_t* ini,OriginalOwnersGuard guard=nullptr) {
  // Do not consume the one-time initialization before the D3DX import
  // module is available; a later Create9 may be the first usable attempt.
  HMODULE dll=GetModuleHandleW(L"d3dx9_35.dll");
  if(!dll)return 0;
  std::call_once(installOnce,[&]{
    if(!ini || !*ini || GetPrivateProfileIntW(L"Graphics",L"EnableXboxTextureCache",0,ini)!=1)return;
    std::wstring path(ini);
    auto pos=path.find_last_of(L"\\/");
    if(pos==std::wstring::npos)return;
    root=path.substr(0,pos+1)+L"HulkBridge\\textures";
    // No supplied cache: do not hook D3DX or hash the game's original textures.
    // With a cache present, each candidate still has to pass the exact original
    // DDS hash, dimensions/format/mip checks and native driver creation.
    const DWORD attributes=GetFileAttributesW(root.c_str());
    const bool hasCache=attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY);
    if(GetPrivateProfileIntW(L"Graphics",L"EnableXboxArchiveTextures",1,ini)==1) {
      try { xboxSource.Init(std::filesystem::path(path.substr(0,pos+1)),&Digest,
          GetPrivateProfileIntW(L"Graphics",L"EnableXboxPersistentTextureCache",1,ini)==1); } catch(...) {}
    }
    if(!hasCache && !xboxSource.Active())return;
    root+=L"\\";
    originalOwnersAllowed=guard;
    includeSameResolution=GetPrivateProfileIntW(L"Graphics",L"EnableXboxSameResolutionTextures",0,ini)==1;
    preserveHdSourceInfo=GetPrivateProfileIntW(L"Graphics",L"ExperimentalHDTextureSourceInfo",0,ini)==1;
    originalGetImageInfo=reinterpret_cast<GetImageInfo>(
        GetProcAddress(dll,"D3DXGetImageInfoFromFileInMemory"));
    const UINT limit=GetPrivateProfileIntW(L"Graphics",L"MaxXboxTextureDimension",0,ini);
    maxReplacementDimension=limit<=8192 ? limit : 0;
    auto base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(!base)return;
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew!=0x40)return;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
       nt->OptionalHeader.SizeOfImage!=0x81b000u || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->FileHeader.TimeDateStamp!=0x48503ec6u || nt->OptionalHeader.AddressOfEntryPoint!=0x24e129u)return;
    const DWORD image=nt->OptionalHeader.SizeOfImage;
    auto within=[&](DWORD rva,size_t n){return rva>0 && rva<image && n<=image-rva;};
    auto stringAt=[&](DWORD rva)->const char* {
      if(!within(rva,1))return nullptr;
      auto p=reinterpret_cast<const char*>(base+rva);
      return memchr(p,0,image-rva)?p:nullptr;
    };
    auto imports=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if(!within(imports.VirtualAddress,imports.Size))return;
    auto desc=reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base+imports.VirtualAddress);
    for(size_t i=0;i<imports.Size/sizeof(*desc) && desc[i].Name;++i) {
      const char* name=stringAt(desc[i].Name);
      if(!name || _stricmp(name,"d3dx9_35.dll")!=0)continue;
      DWORD names=desc[i].OriginalFirstThunk,slots=desc[i].FirstThunk;
      if(!within(names,4) || !within(slots,4))continue;
      size_t count=(image-names)/4;
      if(count>(image-slots)/4)count=(image-slots)/4;
      auto entries=reinterpret_cast<const IMAGE_THUNK_DATA32*>(base+names);
      auto table=reinterpret_cast<void**>(base+slots);
      for(size_t j=0;j<count && entries[j].u1.AddressOfData;++j) {
        DWORD at=entries[j].u1.AddressOfData;
        if(IMAGE_SNAP_BY_ORDINAL32(at) || !within(at,3))continue;
        const char* imported=stringAt(at+2);
        if(!imported)continue;
        if(strcmp(imported,"D3DXCreateTextureFromFileInMemory")==0)
          installed+=Patch(&table[j],GetProcAddress(dll,imported),&HookBasic,originalBasic)?1:0;
        else if(strcmp(imported,"D3DXCreateTextureFromFileInMemoryEx")==0)
          installed+=Patch(&table[j],GetProcAddress(dll,imported),&HookEx,originalEx)?1:0;
      }
    }
  });
  return installed;
}
}
