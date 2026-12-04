#pragma once
#include "ParticleMaterialRoutes.h"
#include "TextureCacheBridge.h"
#include <windows.h>
#include <bcrypt.h>
#include <string>
extern "C" int HulkBridgeParticlesSelected(void);
namespace hulkpc::particles {
#if defined(_MSC_VER) && defined(_M_IX86)
inline void* nativeBinder=nullptr;
inline HANDLE pinnedFiles[3]={INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE};
// Exact candidate identity; held read handles deny concurrent writes/deletion.
inline HANDLE PinFile(const std::wstring& path,const wchar_t* expected) noexcept {
 HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
 if(f==INVALID_HANDLE_VALUE)return f;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
 bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0;
 if(ok)ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
 unsigned char buffer[64*1024],digest[32]{};
 while(ok){DWORD n=0;if(!ReadFile(f,buffer,sizeof(buffer),&n,nullptr)){ok=false;break;}if(!n)break;ok=BCryptHashData(hash,buffer,n,0)>=0;}
 if(ok)ok=BCryptFinishHash(hash,digest,32,0)>=0;
 if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);
 wchar_t hex[65]{};constexpr wchar_t digits[]=L"0123456789abcdef";
 for(unsigned i=0;i<32;++i){hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15];}
 if(!ok||std::wcscmp(hex,expected)){CloseHandle(f);return INVALID_HANDLE_VALUE;}
 return f;
}
inline void Unpin() noexcept {for(auto& f:pinnedFiles)if(f!=INVALID_HANDLE_VALUE){CloseHandle(f);f=INVALID_HANDLE_VALUE;}}
inline void __cdecl RouteArguments(const unsigned char* effect,uint32_t* args) noexcept {
 // Stack starts at return address, then four original thiscall arguments.
 if(!HulkBridgeParticlesSelected()||!effect||!args||args[2]||args[3]||args[4])return;
 try {
  auto key=ReadKey(effect);wchar_t hex[65]{};
  if(key[18]!=args[1]||!texturecache::Digest(key.data(),sizeof(key),hex))return;
  const auto* route=Find(hex);if(!route)return;
  for(unsigned i=0;i<3;++i)args[i+2]=route->extras[i];
 }catch(...){}
}
// Original ECX=this, ESI=effect. Leave all original arguments in place;
// tail-call the actual native binder, which performs ret 16 itself.
__declspec(naked) inline void BindShim(){
 __asm {
  push ecx
  lea eax,[esp+4]
  push eax
  push esi
  call RouteArguments
  add esp,8
  pop ecx
  jmp dword ptr [nativeBinder]
 }
}
inline bool Install(const wchar_t* ini) {
 if(!ini||!*ini||GetPrivateProfileIntW(L"ResourceBridge",L"EnableResourceBridge",0,ini)!=1||
    GetPrivateProfileIntW(L"ResourceBridge",L"Category",0,ini)!=5)return false;
 auto* host=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(!host)return false;
 const unsigned char original[]={0x53,0x53,0x53,0xff,0x76,0x28,0x8b,0xcf,0xe8,0x70,0x1e,0xfe,0xff,0x6a,0x06,0xb9};
 auto* site=host+0x1e7650;
 const unsigned char binder[]={0x55,0x8b,0xec,0x53,0x56,0x57,0x8b,0xf9};
 if(std::memcmp(site-8,original,sizeof(original))||std::memcmp(host+0x1c94c5,binder,sizeof(binder))||
    (reinterpret_cast<uintptr_t>(site)&7u))return false;
 std::wstring root(ini);const auto slash=root.find_last_of(L'\\');if(slash==std::wstring::npos)return false;
 root.resize(slash+1);root+=L"HulkBridge\\Data\\";
 pinnedFiles[0]=PinFile(root+L"index.ind",L"a900c54ccf2894e1841b17baa4be848163cf0f580b0af8d4630534759eace051");
 pinnedFiles[1]=PinFile(root+L"PCLEFFEC.ARC",L"788f313d516f42b7e33c5ad19032dcb303b5e4e64d6db426f0a6bff07272970e");
 pinnedFiles[2]=PinFile(root+L"TEXTURES.ARC",L"27e0b07b5c80d1f791691302db0c5f8316eaeba69fcd40ebf1f065ed264c9b03");
 for(auto f:pinnedFiles)if(f==INVALID_HANDLE_VALUE){Unpin();return false;}
 // A published call target must remain mapped for the lifetime of the game.
 HMODULE module=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
     reinterpret_cast<LPCWSTR>(&BindShim),&module)){Unpin();return false;}
 nativeBinder=host+0x1c94c5;
 unsigned char patch[8];std::memcpy(patch,original+8,8);
 const uint32_t displacement=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&BindShim)-reinterpret_cast<uintptr_t>(site+5));
 std::memcpy(patch+1,&displacement,4);
 LONG64 expected,replacement;std::memcpy(&expected,original+8,8);std::memcpy(&replacement,patch,8);
 DWORD protection=0;if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&protection)){Unpin();return false;}
 const bool installed=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),replacement,expected)==expected;
 if(installed)FlushInstructionCache(GetCurrentProcess(),site,8);
 DWORD ignored=0;VirtualProtect(site,8,protection,&ignored);
 if(!installed)Unpin();
 return installed;
}
#else
inline bool Install(const wchar_t*) noexcept {return false;}
#endif
} // namespace
