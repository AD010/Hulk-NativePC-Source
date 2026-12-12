#pragma once
#include "ParticleMaterialRoutes.h"
#include "Category10PinPolicy.h"
#include "TextureCacheBridge.h"
#include <windows.h>
#include <bcrypt.h>
#include <string>
extern "C" int HulkBridgeParticlesSelected(void);
namespace hulkpc::particles {
#if defined(_MSC_VER) && defined(_M_IX86)
inline void* nativeBinder=nullptr;
inline HANDLE pinnedFiles[13]={INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,
 INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,
 INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE};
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
static __declspec(naked) void BindShim(){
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
 if(!ini||!*ini||GetPrivateProfileIntW(L"ResourceBridge",L"EnableResourceBridge",0,ini)!=1)return false;
 const unsigned category=GetPrivateProfileIntW(L"ResourceBridge",L"Category",0,ini);
 if(category<5||category>10)return false;
 auto* host=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(!host)return false;
 const unsigned char original[]={0x53,0x53,0x53,0xff,0x76,0x28,0x8b,0xcf,0xe8,0x70,0x1e,0xfe,0xff,0x6a,0x06,0xb9};
 auto* site=host+0x1e7650;
 const unsigned char binder[]={0x55,0x8b,0xec,0x53,0x56,0x57,0x8b,0xf9};
 if(std::memcmp(site-8,original,sizeof(original))||std::memcmp(host+0x1c94c5,binder,sizeof(binder))||
    (reinterpret_cast<uintptr_t>(site)&7u))return false;
 std::wstring root(ini);const auto slash=root.find_last_of(L'\\');if(slash==std::wstring::npos)return false;
 root.resize(slash+1);
 if(category>=6){
  HANDLE originalIndex=PinFile(root+L"Data\\index.ind",L"3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a");
  if(originalIndex==INVALID_HANDLE_VALUE)return false;
  CloseHandle(originalIndex);
 }
 root+=L"HulkBridge\\Data\\";
 if(category==5){
  pinnedFiles[0]=PinFile(root+L"index.ind",L"a900c54ccf2894e1841b17baa4be848163cf0f580b0af8d4630534759eace051");
  pinnedFiles[1]=PinFile(root+L"PCLEFFEC.ARC",L"788f313d516f42b7e33c5ad19032dcb303b5e4e64d6db426f0a6bff07272970e");
  pinnedFiles[2]=PinFile(root+L"TEXTURES.ARC",L"27e0b07b5c80d1f791691302db0c5f8316eaeba69fcd40ebf1f065ed264c9b03");
  for(unsigned i=0;i<3;++i)if(pinnedFiles[i]==INVALID_HANDLE_VALUE){Unpin();return false;}
 }else{
  struct FilePin {const wchar_t* name;const wchar_t* sha;};
  static constexpr FilePin pins[]={
   {L"index.ind",L"e61755614f76795226575c4f42d82e381ea6c80ee480054320b8363afcee74f6"},
   {L"MODELS.ARC",L"64f1115ca06dbd8fea547d677b8184ccf193fc9dfa570306189b43a390f3e5d7"},
   {L"TEXTURES.ARC",L"74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c"},
   {L"PCLEFFEC.ARC",L"788f313d516f42b7e33c5ad19032dcb303b5e4e64d6db426f0a6bff07272970e"},
   {L"HAVOKS.ARC",L"fdde264f9c2c2e2314733d772deff46d33536f48fca4dcd03f4b22bf480dbbd1"},
   {L"HAVOKMOP.ARC",L"32350b335f593709143380b75f08e4a9a661f5030248a40e81166a5d74e9a74d"},
   {L"SKELETON.ARC",L"c695abff162e68141c9dce95c5a53b18049c953a29f2b6112982572b48b6f7f5"},
   {L"QUICKDAT.ARC",L"bd173138aeb4e74dde6154c3a099db6a1a0bf7b62dda0f77804ded007abe9eb9"},
   {L"SOUNDS.ARC",L"1dac108dc883b13f01a22badec8f9425b1e882925e164180a4dfc2e0c9f9a1ca"},
   {L"FMODPROJ.ARC",L"6532a8909ec3ca3d6801426548703a6b618c2aa730f143bc86a81d458a7ba2c3"},
   {L"WAVEBANK.ARC",L"a3317cabe920749c91881479f90790189f9b145e700eaa5aaf6e5070765b8617"},
   {L"DATASETS.ARC",L"94eae4e1ec8ff2a2a592cc8da6d89b44b2c197db87b95a685b6a43346208dcf3"}
  };
  static_assert(sizeof(pins)/sizeof(pins[0])+1==sizeof(pinnedFiles)/sizeof(pinnedFiles[0]));
  // Select one complete, SHA-pinned Category 10 generation before pinning
  // its remaining archives. A bad overlay archive causes the normal fail-closed
  // cleanup below; it can never fall through to a base-generation file.
  bool category10AliasGeneration=false;
  for(unsigned i=0;i<sizeof(pins)/sizeof(pins[0]);++i){
   const wchar_t* digest=pins[i].sha;
   if(category==10 && std::wcscmp(pins[i].name,L"index.ind")==0){
    HANDLE aliasIndex=PinFile(root+pins[i].name,category10::kAliasIndexSha);
    if(aliasIndex!=INVALID_HANDLE_VALUE){
     pinnedFiles[i]=aliasIndex;
     category10AliasGeneration=true;
     continue;
    }
   }
   if(category>=7){
    if(std::wcscmp(pins[i].name,L"index.ind")==0)digest=L"fcb9417966204842736271b0672a499bedcd329c6325d5333dd0c8a268f61cb7";
    else if(std::wcscmp(pins[i].name,L"DATASETS.ARC")==0)digest=L"ba6517ef946f341f3614d78de2a0c3f589159746f1de54708528cf9ed029b7be";
   }
   if(category>=8){
    if(std::wcscmp(pins[i].name,L"index.ind")==0)digest=L"c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2";
    else if(std::wcscmp(pins[i].name,L"MODELS.ARC")==0)digest=L"4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1";
    else if(std::wcscmp(pins[i].name,L"QUICKDAT.ARC")==0)digest=L"e494165f8b3ef1d537fab522d96df25209dbcb378969ce2c49d4127cc59ffefb";
   }
   if(category>=9){
    if(std::wcscmp(pins[i].name,L"index.ind")==0)digest=L"3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce";
    else if(std::wcscmp(pins[i].name,L"TEXTURES.ARC")==0)digest=L"0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c";
    else if(std::wcscmp(pins[i].name,L"DATASETS.ARC")==0)digest=L"f200719b6ae59e65578ca017c7a921e33eb92e84494f4f5eff9dda575537c4a3";
   }
   if(category==10){
    if(std::wcscmp(pins[i].name,L"index.ind")==0)digest=L"a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d";
    else if(std::wcscmp(pins[i].name,L"MODELS.ARC")==0)digest=L"9d8ff4a0ad127b29f77fa7bc94b7514e22f160550d97583451b67424f42683b8";
    else if(std::wcscmp(pins[i].name,L"QUICKDAT.ARC")==0)digest=L"a178b18ca3144d233748ad8c6864efca17dfa23446117a3b65501b4298f9c220";
   }
   if(category10AliasGeneration)
    digest=category10::AliasArchiveDigest(pins[i].name,digest);
   pinnedFiles[i]=PinFile(root+pins[i].name,digest);
   if(pinnedFiles[i]==INVALID_HANDLE_VALUE){Unpin();return false;}
  }
  if(category>=7){
   pinnedFiles[12]=PinFile(root+L"ANIMATIO.ARC",L"5e2f3b193c1a586dc9134d08096e9f4c7284d50adc9f0a1f233303c40fcce493");
   if(pinnedFiles[12]==INVALID_HANDLE_VALUE){Unpin();return false;}
  }
 }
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
