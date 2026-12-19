// Optional official 2008 PC host enhancement, independent of Xenos/ReXGlue.
// This library is NOT a finished Xbox graphics port. All game-data-changing
// paths are explicitly opt-in. Requires the exact original HULK.EXE x86 build.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include "HudGeometry.h"
#include "FontViewport.h"
#include "ShaderHudRects.h"
#include "SceneProjection.h"
#include "CityLodPolicy.h"
#include "SkyClockPolicy.h"
#include <intrin.h>
#include "SamplerCapsCache.h"
#include "PresentTelemetry.h"
#include "StateBlockRecording.h"
#include "VtableOwnership.h"
#include "GameImageIdentity.h"
#include "TextureCacheBridge.h"
#include "ParticleMaterialHook.h"
#include "PixelShaderCache.h"
#include "Sm3OriginalDrawHook.h"
#include "Sm3OriginalModelStreamCapture.h"
#include "Sm3PhysicsMainCapture.h"
#include "Sm3DriverStateScope.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <cstdint>

static_assert(sizeof(void*) == 4, "The Incredible Hulk PC 2008 is PE32/x86");
extern "C" int HulkBridgeInitialize(void);
extern "C" void HulkBridgeSetParticleMaterialReady(int);
extern "C" int HulkBridgeOriginalTextureOwners(void);
namespace {
using Create9 = IDirect3D9* (WINAPI*)(UINT);
using CreateDeviceFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice9**);
using ReleaseDeviceFn = ULONG (STDMETHODCALLTYPE*)(IDirect3DDevice9*);
using ReleaseVSFn = ULONG (STDMETHODCALLTYPE*)(IDirect3DVertexShader9*);
using PresentFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
using ResetFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*);
using CreateVSFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const DWORD*,IDirect3DVertexShader9**);
using CreatePSFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const DWORD*,IDirect3DPixelShader9**);
using CreateStateBlockFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DSTATEBLOCKTYPE,IDirect3DStateBlock9**);
using StateBlockFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DStateBlock9*);
using BeginStateBlockFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*);
using EndStateBlockFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,IDirect3DStateBlock9**);
using SamplerFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,D3DSAMPLERSTATETYPE,DWORD);
using SetTextureFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,IDirect3DBaseTexture9*);
using DrawFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT);
using DrawIndexedFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
using DrawUPFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT);
using DrawIndexedUPFn = HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT,UINT,const void*,D3DFORMAT,const void*,UINT);
Create9 realCreate9{};
CreateDeviceFn realCreateDevice{};
PresentFn realPresent{};
ReleaseDeviceFn realReleaseDevice{};
ReleaseVSFn realReleaseVS{};
ResetFn realReset{};
CreateVSFn realCreateVS{};
CreatePSFn realCreatePS{};
CreateStateBlockFn realCreateStateBlock{};
StateBlockFn realCaptureStateBlock{},realApplyStateBlock{};
BeginStateBlockFn realBeginStateBlock{};
EndStateBlockFn realEndStateBlock{};
SamplerFn realSampler{};
SetTextureFn realSetTexture{};
DrawFn realDraw{};
DrawIndexedFn realDrawIndexed{};
DrawUPFn realDrawUP{};
DrawIndexedUPFn realDrawIndexedUP{};
// Sampler requests must be reapplied when a texture of another type is bound.
std::mutex mipMutex;
// Isolate sampler rollback state by D3D9 device, including DXVK devices.
struct DeviceSamplerState {
  bool mipPointRequested[16]{};
  bool minLinearRequested[16]{};
  bool afMaximumOverridden[16]{};
  DWORD afOriginalMaximum[16]{};
  // Presentation HWND belongs to the device, never to the last CreateDevice.
  HWND presentationWindow = nullptr;
  uint64_t presentationEpoch = 0;
  bool filteringHooksReady = false;
  bool fixedHardwareProcessing = false;
  hulkpc::SamplerCapsCache<D3DCAPS9> samplerCaps;
  bool hudHooksReady = false;
  bool fontHooksReady = false;
  bool sceneHooksReady = false;
  bool sm3HooksReady = false;
  bool sm3ScreenHooksReady = false;
  hulkpc::StateBlockRecording stateBlock;
};
std::unordered_map<IDirect3DDevice9*,DeviceSamplerState> samplerStates;
// Access only under mipMutex. Distinguish recreation/reset even at reused addresses.
uint64_t nextPresentationEpoch=0;
bool IsTrackedDevice(IDirect3DDevice9* dev) {
  std::lock_guard lock(mipMutex);
  return samplerStates.find(dev)!=samplerStates.end();
}
struct ShaderInfo {
  UINT view = 0, world = 0;
  WORD matrixClass = 0;
  bool hasView = false, hasWorld = false;
  bool originalFont = false;
  UINT originalProjectionReg = hulkpc::NoSceneProjectionRegister;
};
std::mutex shaderMutex, logMutex;
std::unordered_map<void*,ShaderInfo> shaderMap;
std::atomic<uint32_t> vsCount{0}, psCount{0}, viewProjCount{0};
std::once_flag configOnce, resourceBridgeOnce;
void EnsureResourceBridge();
wchar_t ini[MAX_PATH]{}, logFile[MAX_PATH]{};
bool fixAspect = false;
// Optional D3D9 presentation interval override; independent of HUD geometry.
bool forceImmediatePresent = false;
// Optional experimental support for full-size offscreen 3D scene passes.
bool allowOffscreenHorPlus = false;
bool centerFixedFunctionHud = false;
bool centerShaderFont = false;
bool centerShaderRects = false;
std::atomic<bool> firstMappedFont{false},firstMappedScene{false},firstMappedRect{false};
std::atomic<unsigned> mappedHudDraws{0};
// Optional texture-quality enhancement; disabled unless explicitly configured.
bool forceTrilinearMip = false;
uint32_t width = 0, height = 0, anisotropy = 0;
double sourceAspect = 4.0 / 3.0;
// D3D9's hFocusWindow can differ from the actual device presentation window.
// Track the effective hDeviceWindow for accurate client/backbuffer diagnostics.
// Stored alongside per-device sampler state under mipMutex.
// Optional native-PC engine camera far-clip experiment. The game's separate
// LOD distances and shadow cascades are NOT changed by this setting.
volatile float cameraFarPlaneScale = 1.0f;
std::mutex cameraFarPlaneHookMutex;
bool cameraFarPlaneHookInstalled = false;
float cityLodDistanceScale=1.0f;
std::mutex cityLodHookMutex;
bool cityLodHookInstalled=false;
bool repairTimeOfDayBlend=false;
bool resumeAuthoredSkyTime=false;
float dayNightCycleMinutes=0.0f;
std::mutex skyClockHookMutex;
bool skyClockHookInstalled=false;

bool OriginalHulk() noexcept {
  auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
  if(!dos || dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew!=0x40) return false;
  const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(
      reinterpret_cast<const BYTE*>(dos)+dos->e_lfanew);
  return nt->Signature==IMAGE_NT_SIGNATURE &&
         nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386 &&
         nt->FileHeader.TimeDateStamp==0x48503ec6u &&
         nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
         nt->OptionalHeader.AddressOfEntryPoint==0x24e129u &&
         nt->OptionalHeader.SizeOfImage==0x81b000u;
}
// The immediate D3D9 IAT bootstrap preserves early initialization timing.
// No resource, camera, shader or device hook is enabled until the on-disk
// original image passes the full SHA-256 check outside the loader lock.
bool ExactOriginalHulk() {
  if(!OriginalHulk())return false;
  static const bool verified=[]() noexcept {
    wchar_t path[MAX_PATH]{};
    const DWORD length=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!length || length>=MAX_PATH)return false;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                            FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    bool ok=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0;
    if(ok)ok=BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0;
    unsigned char buffer[64*1024],digest[32]{};
    while(ok) {
      DWORD read=0;
      if(!ReadFile(file,buffer,sizeof(buffer),&read,nullptr)){ok=false;break;}
      if(!read)break;
      ok=BCryptHashData(hash,buffer,read,0)>=0;
    }
    if(ok)ok=BCryptFinishHash(hash,digest,sizeof(digest),0)>=0 &&
              hulkpc::MatchesOriginalGameDigest(digest,sizeof(digest));
    if(hash)BCryptDestroyHash(hash);
    if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
    CloseHandle(file);
    if(!ok)OutputDebugStringA("[HulkPC] Original HULK.EXE SHA-256 verification failed; enhancements disabled\n");
    return ok;
  }();
  return verified;
}
void LoadConfig() {
  std::call_once(configOnce, [] {
    wchar_t path[MAX_PATH]{};
    const DWORD pathLength=GetModuleFileNameW(nullptr,path,MAX_PATH);
    // A truncated executable path must never be treated as an install directory.
    // GetModuleFileNameW reports nSize on truncation; a suffix could otherwise
    // resolve to an unrelated HulkPC.ini or log path.
    if(!pathLength || pathLength>=MAX_PATH)return;
    wchar_t* slash=wcsrchr(path,L'\\');
    if(!slash)return;
    *(slash+1)=0;
    // GetModuleFileNameW can return a path almost MAX_PATH characters long.
    // Both destination buffers must fit the longer log filename; otherwise
    // wcscat_s invokes the MSVC invalid-parameter handler inside the game.
    constexpr size_t kLogNameChars = sizeof(L"HulkPC_ASI.log") / sizeof(wchar_t);
    if(wcslen(path) > MAX_PATH - kLogNameChars) return;
    wcscpy_s(ini,path);wcscat_s(ini,L"HulkPC.ini");
    wcscpy_s(logFile,path);wcscat_s(logFile,L"HulkPC_ASI.log");
    fixAspect=GetPrivateProfileIntW(L"Graphics",L"EnableExperimentalViewProj16x10",0,ini)==1;
    forceImmediatePresent=GetPrivateProfileIntW(
        L"Graphics",L"ForceVSyncOff",0,ini)==1;
    allowOffscreenHorPlus=GetPrivateProfileIntW(
        L"Graphics",L"ExperimentalHorPlusSceneTargets",0,ini)==1;
    centerFixedFunctionHud=GetPrivateProfileIntW(
        L"Graphics",L"ExperimentalCenterFixedFunctionHUD",0,ini)==1;
    centerShaderFont=GetPrivateProfileIntW(
        L"Graphics",L"ExperimentalCenterShaderFont",0,ini)==1;
    centerShaderRects=GetPrivateProfileIntW(
        L"Graphics",L"ExperimentalCenterShaderRects",0,ini)==1;
    anisotropy=GetPrivateProfileIntW(L"Graphics",L"ForceAnisotropy",0,ini);
    forceTrilinearMip=GetPrivateProfileIntW(L"Graphics",L"ForceTrilinearMipFilter",0,ini)==1;
    if(anisotropy!=2&&anisotropy!=4&&anisotropy!=8&&anisotropy!=16)anisotropy=0;
    width=GetPrivateProfileIntW(L"Graphics",L"ForceFullscreenWidth",0,ini);
    height=GetPrivateProfileIntW(L"Graphics",L"ForceFullscreenHeight",0,ini);
    if(!width||!height||width>16384||height>16384)width=height=0;
    // DXVK HUD-SAFE: original 2008 PC HUD uses a 4:3 layout even when
    // forced backbuffer/projection display a 16:10 3D scene. Never change
    // the engine's UI by accident, including when an old INI is present.
    // Opt-in ProtectOriginalHUD=0 only AFTER a real native UI mapper exists.
    if(GetPrivateProfileIntW(L"Graphics",L"ProtectOriginalHUD",1,ini)!=0) {
      fixAspect=false;
      allowOffscreenHorPlus=false;
      centerFixedFunctionHud=false;
      centerShaderFont=false;
      centerShaderRects=false;
      width=height=0;
    }
    wchar_t value[64]{};
    GetPrivateProfileStringW(L"Graphics",L"SourceAspect",
                             L"1.333333333333333",value,64,ini);
    wchar_t* end=nullptr;
    const double aspect=wcstod(value,&end);
    if(end!=value && *end==L'\0' && std::isfinite(aspect) && aspect>=1.0 && aspect<=3.0)
      sourceAspect=aspect;
    // Keep Visual Studio Win32 ASI consistent with the freestanding x86
    // HulkPC.asi distributed in the DXVK 16:10 source package.
    // The legacy integer aspect pair is optional. Do not silently override
    // a user-supplied SourceAspect with implicit default 4:3 values.
    wchar_t numeratorText[32]{}, denominatorText[32]{};
    const DWORD numeratorLength=GetPrivateProfileStringW(
        L"Graphics",L"BaseAspectNumerator",L"",numeratorText,32,ini);
    const DWORD denominatorLength=GetPrivateProfileStringW(
        L"Graphics",L"BaseAspectDenominator",L"",denominatorText,32,ini);
    if(numeratorLength && denominatorLength) {
      wchar_t* numeratorEnd=nullptr;
      wchar_t* denominatorEnd=nullptr;
      const unsigned long numerator=wcstoul(numeratorText,&numeratorEnd,10);
      const unsigned long denominator=wcstoul(denominatorText,&denominatorEnd,10);
      if(numeratorEnd!=numeratorText && *numeratorEnd==L'\0' &&
         denominatorEnd!=denominatorText && *denominatorEnd==L'\0' &&
         numerator>=3 && numerator<=64 &&
         denominator>=3 && denominator<=64)
        sourceAspect=double(numerator)/double(denominator);
    }
    wchar_t farScaleText[48]{};
    GetPrivateProfileStringW(L"Graphics",L"ExperimentalCameraFarPlaneScale",
                             L"1.0",farScaleText,48,ini);
    wchar_t* farScaleEnd=nullptr;
    const double farScale=wcstod(farScaleText,&farScaleEnd);
    // Fail closed on malformed text, infinity, or extreme depth ranges.
    if(farScaleEnd!=farScaleText && *farScaleEnd==L'\0' &&
       std::isfinite(farScale) && farScale>=1.0 && farScale<=2.0)
      cameraFarPlaneScale=static_cast<float>(farScale);
    wchar_t lodScaleText[48]{};
    GetPrivateProfileStringW(L"Graphics",L"ExperimentalCityLodDistanceScale",
                             L"1.0",lodScaleText,48,ini);
    wchar_t* lodEnd=nullptr;
    const double lodScale=wcstod(lodScaleText,&lodEnd);
    if(lodEnd!=lodScaleText && *lodEnd==L'\0' &&
       std::isfinite(lodScale) && lodScale>=1.0 && lodScale<=2.0)
      cityLodDistanceScale=static_cast<float>(lodScale);
    repairTimeOfDayBlend=GetPrivateProfileIntW(L"Graphics",L"ExperimentalRepairTimeOfDayBlend",0,ini)==1;
    resumeAuthoredSkyTime=GetPrivateProfileIntW(L"Graphics",L"ExperimentalDayNightCycleAfterAuthoredTime",0,ini)==1;
    const UINT cycle=GetPrivateProfileIntW(L"Graphics",L"ExperimentalDayNightCycleMinutes",0,ini);
    if(cycle>=5 && cycle<=180)dayNightCycleMinutes=static_cast<float>(cycle);
  });
}
void EnsureResourceBridge() {
  std::call_once(resourceBridgeOnce,[]{
    LoadConfig();
    const bool ready=hulkpc::particles::Install(ini);
    HulkBridgeSetParticleMaterialReady(ready?1:0);
    const int result=HulkBridgeInitialize();
    if(ready)OutputDebugStringA(result?"[HulkPC] experimental particle generation ready\n":"[HulkPC] particle generation not selected\n");
  });
}
void Log(const char* fmt,...) {
  LoadConfig();
  if(!logFile[0])return;
  char buffer[1024]{};
  va_list args;va_start(args,fmt);
  vsnprintf_s(buffer,sizeof(buffer),_TRUNCATE,fmt,args);va_end(args);
  std::lock_guard lock(logMutex);
  HANDLE file=CreateFileW(logFile,FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,
                          OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file==INVALID_HANDLE_VALUE)return;
  DWORD written=0;
  WriteFile(file,buffer,(DWORD)strlen(buffer),&written,nullptr);
  CloseHandle(file);
}

#if defined(_MSC_VER) && defined(_M_IX86)
// Exact HULK.EXE SHA-256 verified off-line:
// 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233
// 004AC728: movss dword ptr [esi+40h], xmm0  (CameraFarPlane parser)
// Replace only this 5-byte store with CALL. RET continues at 004AC72D.
// The original XMM0, all GPRs, EFLAGS and the stack are preserved.
__declspec(naked) void CameraFarPlaneStoreHook() {
  __asm {
    pushfd
    sub esp, 4
    movss dword ptr [esp], xmm0
    mulss xmm0, dword ptr [cameraFarPlaneScale]
    movss dword ptr [esi+0x40], xmm0
    movss xmm0, dword ptr [esp]
    add esp, 4
    popfd
    ret
  }
}
bool InstallCameraFarPlaneHook() {
  if(!OriginalHulk() || cameraFarPlaneScale<=1.0001f)return false;
  auto* host=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  if(!host)return false;
  auto* site=host+0x000AC728u;
  // Verify both the store AND the following call to the resource parser.
  // Do not overwrite an altered EXE, a conflicting plugin, or an unknown TU.
  static constexpr BYTE expected[10] = {
    0xF3,0x0F,0x11,0x46,0x40,0xE8,0x1C,0x53,0x0D,0x00
  };
  if(memcmp(site,expected,sizeof(expected))!=0) {
    Log("[Camera] far-plane hook refused: unexpected original instruction bytes\r\n");
    return false;
  }
  // This hook runs later from executable code. Pin the ASI to prevent a
  // dinput8 loader unloading the destination while the game is running.
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&CameraFarPlaneStoreHook),&pinned))
    return false;
  DWORD previousProtect=0;
  if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&previousProtect))
    return false;
  BYTE patch[5]{0xE8,0,0,0,0};
  const DWORD target=static_cast<DWORD>(
      reinterpret_cast<uintptr_t>(&CameraFarPlaneStoreHook));
  const DWORD next=static_cast<DWORD>(reinterpret_cast<uintptr_t>(site+5));
  const DWORD displacement=target-next; // E8 relative32, modulo 2^32 on x86.
  memcpy(patch+1,&displacement,sizeof(displacement));
  memcpy(site,patch,sizeof(patch));
  FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
  DWORD unused=0;
  const BOOL restored=VirtualProtect(site,5,previousProtect,&unused);
  Log("[Camera] native PC CameraFarPlane store hooked at 004AC728, scale=%.3f protection_restored=%u\r\n",
      static_cast<double>(cameraFarPlaneScale),static_cast<unsigned>(restored!=0));
  return true;
}
#else
bool InstallCameraFarPlaneHook() { return false; }
#endif

// Verified original EICityBlock LODDistance reader. Only this call site
// gets the modified value; the shared property getter and object records
// stay intact. Caller initializes its stack float to 50.0 and ignores AL.
#if defined(_MSC_VER) && defined(_M_IX86)
using CityLodReadFn=bool (__thiscall*)(void*,uint32_t,float*);
std::atomic<CityLodReadFn> cityLodReader{nullptr};
bool __fastcall ReadCityLodDistance(void* self,void*,uint32_t key,float* distance) {
  const auto read=cityLodReader.load(std::memory_order_acquire);
  if(!read)return false; // published before the call operand is changed
  const bool found=read(self,key,distance);
  if(key==0xe499ed46u && distance)
    *distance=hulkpc::ScaleCityLodDistance(*distance,cityLodDistanceScale);
  return found;
}
bool InstallCityLodHook() {
  if(!OriginalHulk() || cityLodDistanceScale<=1.0001f)return false;
  auto* host=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  if(!host)return false;
  auto* context=host+0x00092ffbu;
  auto* site=host+0x0009300bu;
  auto* getter=host+0x001850e8u;
  // Exact bytes were checked against the owner's pinned PC executable.
  // Match the stack output, property key, initialized float and call.
  static constexpr BYTE expected[]={0x8d,0x44,0x24,0x04,0x50,0x68,0x46,0xed,
      0x99,0xe4,0xf3,0x0f,0x11,0x44,0x24,0x0c,0xe8,0xd8,0x20,0x0f,0x00};
  static constexpr BYTE getterEntry[]={0x8b,0x49,0x74,0x85,0xc9,0x74,0x0b};
  static constexpr BYTE getterReturn[]={0x8a,0xc1,0xc2,0x08,0x00};
  if(memcmp(context,expected,sizeof(expected)) ||
     memcmp(getter,getterEntry,sizeof(getterEntry)) ||
     memcmp(getter+40,getterReturn,sizeof(getterReturn)) ||
     (reinterpret_cast<uintptr_t>(site+1)&3u)) {
    Log("[CityLOD] unexpected original PC call/getter bytes; disabled\r\n");
    return false;
  }
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&ReadCityLodDistance),&pinned))return false;
  DWORD old=0;
  if(!VirtualProtect(site+1,4,PAGE_EXECUTE_READWRITE,&old))return false;
  // Keep the original E8 opcode. Publish only the aligned 32-bit operand
  // during startup; CAS refuses an intervening foreign patch.
  bool installed=false;
  if(!memcmp(context,expected,sizeof(expected))) {
    cityLodReader.store(reinterpret_cast<CityLodReadFn>(getter),
                        std::memory_order_release);
    const DWORD displacement=static_cast<DWORD>(reinterpret_cast<uintptr_t>(&ReadCityLodDistance))-
                             static_cast<DWORD>(reinterpret_cast<uintptr_t>(site+5));
    installed=InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(site+1),
                     static_cast<LONG>(displacement),0x000f20d8L)==0x000f20d8L;
    if(installed)FlushInstructionCache(GetCurrentProcess(),site,5);
  }
  DWORD unused=0;
  const BOOL restored=VirtualProtect(site+1,4,old,&unused);
  if(installed)Log("[CityLOD] original PC city-block margin scale %.3f (protection restored=%u)\r\n",
      double(cityLodDistanceScale),unsigned(restored!=0));
  return installed;
}
#else
bool InstallCityLodHook(){return false;}
#endif
void TryInstallCityLodHook() {
  std::lock_guard<std::mutex> lock(cityLodHookMutex);
  if(!cityLodHookInstalled && cityLodDistanceScale>1.0001f)
    cityLodHookInstalled=InstallCityLodHook();
}

// Native EISkyManager scheduled update, original PC image only. The
// original script transition and all lighting/FX consumers remain in HULK.EXE.
#if defined(_MSC_VER) && defined(_M_IX86)
using SkyUpdateFn=void (__thiscall*)(void*);
using SkySetSecondsFn=void (__thiscall*)(void*,float);
std::atomic<BYTE*> skyClockHost{nullptr};
std::atomic<SkyUpdateFn> skyOriginalUpdate{nullptr};
template<class T> T SkyField(const BYTE* object,size_t offset) noexcept {
  T value{};std::memcpy(&value,object+offset,sizeof(value));return value;
}
__declspec(noinline) void __fastcall OnSkyClockUpdate(void* self,void*) {
  const auto original=skyOriginalUpdate.load(std::memory_order_acquire);
  auto* host=skyClockHost.load(std::memory_order_acquire);
  if(!original)return; // published before the vtable slot
  const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
  const auto base=reinterpret_cast<uintptr_t>(host);
  // 584b80 dispatches through slot +84, either a call or a tail jump.
  // Direct script/FX callbacks through this slot are deliberately untouched.
  if(host && self && (caller==base+0x184ba2u || caller==base+0x199c40u) &&
      SkyField<void*>(host,0x46ff50u)==self) {
    auto* manager=static_cast<BYTE*>(self);
    if(SkyField<void*>(manager,0)==host+0x3dc5b4u) {
      auto* dome=SkyField<BYTE*>(host,0x471ab8u);
      const bool ready=SkyField<void*>(manager,0xcc)&&SkyField<void*>(manager,0xd0)&&
          SkyField<void*>(manager,0xd4)&&SkyField<void*>(manager,0xd8)&&
          SkyField<void*>(manager,0xdc)&&dome&&
          SkyField<void*>(dome,0)==host+0x3e2abcu&&SkyField<void*>(dome,0xb4);
      auto* dirty=host+0x4503e0u;
      const hulkpc::sky::State state{
          SkyField<float>(manager,0xa8),SkyField<float>(manager,0x184),
          SkyField<float>(manager,0x188),SkyField<float>(manager,0x18c),
          SkyField<float>(manager,0x190),SkyField<float>(host,0x45abf4u),
          ready,*dirty!=0,SkyField<BYTE>(manager,0xc9)!=0,
          SkyField<BYTE>(manager,0xca)!=0,SkyField<BYTE>(manager,0xcb)!=0};
      const auto decision=hulkpc::sky::Decide(state,repairTimeOfDayBlend,dayNightCycleMinutes,resumeAuthoredSkyTime);
      if(decision.action==hulkpc::sky::Action::Advance) {
        // Native seconds setter preserves the authored-time latch, unlike
        // the separate original hours setter. The original update owns FX.
        reinterpret_cast<SkySetSecondsFn>(host+0x97530u)(self,decision.seconds);
        *dirty=1;
      } else if(decision.action==hulkpc::sky::Action::RearmBlend) {
        *dirty=1;
      }
    }
  }
  original(self);
}
bool InstallSkyClockHook() {
  if((!repairTimeOfDayBlend && dayNightCycleMinutes==0)||!ExactOriginalHulk())return false;
  auto* host=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  if(!host)return false;
  // All code witnesses are from the pinned original PE32 image; reject
  // foreign patches and relocated absolute operands rather than guessing.
  static constexpr BYTE update[]={0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0xf4,0,0,0,
      0x80,0x3d,0xe0,0x03,0x85,0,0,0x53,0x56,0x57,0x8b,0xf1,0x0f,0x84,0x52,0x0f,0,0};
  static constexpr BYTE seconds[]={0xf3,0x0f,0x10,0x44,0x24,0x04,0xf3,0x0f,0x11,0x81,
      0xa8,0,0,0,0xc6,0x81,0xca,0,0,0,1,0xc2,0x04,0};
  static constexpr BYTE dispatch[]={0x8b,0x06,0x8b,0xce,0xff,0x90,0x84,0,0,0};
  static constexpr BYTE tail[]={0x8b,0x06,0x5e,0xff,0xa0,0x84,0,0,0};
  static constexpr BYTE frameCall[]={0x8b,0xce,0xe8,0x40,0xaf,0xfe,0xff};
  static constexpr BYTE authoredLatch[]={0x88,0x81,0xca,0,0,0,0x88,0x81,0xcb,0,0,0};
  static constexpr BYTE authoredBranch[]={0x80,0xbe,0xcb,0,0,0,0,0x74,0x55,
      0x80,0xbe,0xca,0,0,0,0,0x75,0x4c};
  static constexpr BYTE refreshComplete[]={0x80,0xbe,0xc9,0,0,0,0,0x75,0x07,0xc6,0x86,0xca,0,0,0,0};
  static constexpr BYTE blendWrites[]={0xd9,0x99,0x8c,0x01,0,0,0x76,0x1d,0xd9,0x81,0xa8,0,0,0,
      0xf3,0x0f,0x11,0x89,0x84,0x01,0,0,0xd9,0x99,0x90,0x01,0,0,
      0xf3,0x0f,0x11,0x89,0x88,0x01,0,0,0xc3};
  if(reinterpret_cast<uintptr_t>(host)!=0x400000u ||
      std::memcmp(host+0x97830u,update,sizeof(update))||
      std::memcmp(host+0x97530u,seconds,sizeof(seconds))||
      std::memcmp(host+0x184b98u,dispatch,sizeof(dispatch))||
      std::memcmp(host+0x184bb6u,tail,sizeof(tail))||
      std::memcmp(host+0x199c39u,frameCall,sizeof(frameCall))||
      std::memcmp(host+0x98877u,blendWrites,sizeof(blendWrites))||
      std::memcmp(host+0x974edu,authoredLatch,sizeof(authoredLatch))||
      std::memcmp(host+0x97910u,authoredBranch,sizeof(authoredBranch))||
      std::memcmp(host+0x98790u,refreshComplete,sizeof(refreshComplete))) {
    Log("[SkyClock] original update/dispatch signature differs; disabled\r\n");return false;
  }
  auto** slot=reinterpret_cast<void**>(host+0x3dc638u);
  auto* expected=host+0x97830u;
  if(*slot!=expected)return false;
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&OnSkyClockUpdate),&pinned))return false;
  DWORD old=0;
  if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return false;
  skyClockHost.store(host,std::memory_order_release);
  skyOriginalUpdate.store(reinterpret_cast<SkyUpdateFn>(expected),std::memory_order_release);
  const bool installed=InterlockedCompareExchangePointer(
      reinterpret_cast<PVOID volatile*>(slot),reinterpret_cast<PVOID>(&OnSkyClockUpdate),expected)==expected;
  DWORD unused=0;
  const BOOL restored=VirtualProtect(slot,sizeof(void*),old,&unused);
  if(installed)Log("[SkyClock] native scheduled update hooked; blend=%u cycleMinutes=%.0f resumeAuthored=%u protection=%u\r\n",
      unsigned(repairTimeOfDayBlend),double(dayNightCycleMinutes),unsigned(resumeAuthoredSkyTime),unsigned(restored!=0));
  return installed;
}
#else
bool InstallSkyClockHook(){return false;}
#endif
void TryInstallSkyClockHook() {
  std::lock_guard<std::mutex> lock(skyClockHookMutex);
  if(!skyClockHookInstalled&&(repairTimeOfDayBlend||dayNightCycleMinutes>0))
    skyClockHookInstalled=InstallSkyClockHook();
}

// A hook already present in an unfamiliar vtable must never be accepted
// merely because another vtable supplied a global original function.
std::mutex vtableHookMutex;
std::unordered_map<void**,void*> ownedVtableSlots;
template<typename Fn> bool ReplaceVtable(void* object,size_t index,Fn hook,Fn& original) {
  if(!object)return false;
  auto** table=*reinterpret_cast<void***>(object);
  if(!table)return false;
  auto* slot=&table[index];
  std::lock_guard<std::mutex> lock(vtableHookMutex);
  DWORD previousProtect=0;
  return hulkpc::InstallOwnedVtableSlot(slot,hook,original,ownedVtableSlots,
      [&]() noexcept {
        return VirtualProtect(slot,sizeof(void*),PAGE_EXECUTE_READWRITE,&previousProtect)!=FALSE;
      },
      [&](void* replacement,void* expected) noexcept {
        return InterlockedCompareExchangePointer(
            reinterpret_cast<PVOID volatile*>(slot),replacement,expected);
      },
      [&]() noexcept {
        DWORD unused=0;
        VirtualProtect(slot,sizeof(void*),previousProtect,&unused);
      });
}
uint32_t U32(const uint8_t* p) {
  return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
uint16_t U16(const uint8_t* p){return uint16_t(p[0])|uint16_t(p[1]<<8);}
ShaderInfo ReadCtab(IDirect3DVertexShader9* shader) {
  ShaderInfo info{};
  UINT bytes=0;
  if(!shader || FAILED(shader->GetFunction(nullptr,&bytes)) ||
     bytes<44||bytes>(1u<<20))return info;
  std::vector<uint8_t> code(bytes);
  const UINT allocated=bytes;
  if(FAILED(shader->GetFunction(code.data(),&bytes)) ||
     bytes>allocated || bytes<44 || (bytes&3u))return info;
  // CTAB is a D3D9 COMMENT payload, not an arbitrary four-byte signature
  // in shader instructions. Bound all offsets to that comment, not the shader.
  for(size_t i=4;i+8<=bytes;i+=4) {
    const DWORD token=U32(code.data()+i);
    if((token&0xffffu)!=0xfffeu || memcmp(code.data()+i+4,"CTAB",4))continue;
    const size_t words=(token>>16)&0x7fffu;
    if(words<8 || words>(bytes-i-4)/4)continue;
    const size_t base=i+8, extent=(words-1)*4;
    if(U32(code.data()+base)!=28)continue;
    const size_t count=U32(code.data()+base+12);
    const size_t offset=U32(code.data()+base+16);
    if(count>128 || offset>extent || 20*count>extent-offset)continue;
    ShaderInfo candidate{};
    UINT projReg=hulkpc::NoSceneProjectionRegister;
    for(size_t j=0;j<count;++j) {
      const size_t at=base+offset+j*20;
      const auto nameOff=U32(code.data()+at);
      const auto set=U16(code.data()+at+4);
      const auto reg=U16(code.data()+at+6);
      const auto size=U16(code.data()+at+8);
      const auto type=U32(code.data()+at+12);
      if(nameOff>=extent || type>extent-16 || set!=2 ||
         size!=4 || reg>252)continue;
      const char* name=reinterpret_cast<const char*>(code.data()+base+nameOff);
      if(!memchr(name,'\0',extent-nameOff))continue;
      const auto* shape=code.data()+base+type;
      // D3DXPT_FLOAT, four rows/columns, one element, no struct members.
      if(U16(shape+2)!=3 || U16(shape+4)!=4 || U16(shape+6)!=4 ||
         U16(shape+8)!=1 || U16(shape+10)!=0)continue;
      const WORD matrixClass=U16(shape);
      if(matrixClass!=2 && matrixClass!=3)continue;
      if(!strcmp(name,"ViewProj")) {
        if(candidate.hasView)return {};
        candidate.view=reg;candidate.matrixClass=matrixClass;
        candidate.hasView=true;
      }
      if(!strcmp(name,"World")) {
        if(candidate.hasWorld)return {};
        candidate.world=reg;candidate.hasWorld=true;
      }
      if(!strcmp(name,"Proj") && matrixClass==3) {
        if(projReg!=hulkpc::NoSceneProjectionRegister)return {};
        projReg=reg;
      }
    }
    // Aliased World/ViewProj registers cannot establish camera semantics.
    if(candidate.hasView && candidate.hasWorld &&
       candidate.view<candidate.world+4 && candidate.world<candidate.view+4)
      return {};
    // Exact original PC bytecode plus the reflected projection register.
    // Skinned meshes, ribbons and particles do not all have World in CTAB.
    const UINT viewReg=candidate.hasView && candidate.matrixClass==3
        ? candidate.view : hulkpc::NoSceneProjectionRegister;
    if(fixAspect && (viewReg==11 || projReg==21)) {
      wchar_t hex[65]{};
      if(hulkpc::texturecache::Digest(code.data(),bytes,hex))
        candidate.originalProjectionReg=hulkpc::VerifiedSceneProjectionRegister(hex,viewReg,projReg);
    }
    return candidate;
  }
  return info;
}
HRESULT STDMETHODCALLTYPE OnCreateDevice(IDirect3D9*,UINT,D3DDEVTYPE,HWND,
                                         DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice9**);
ULONG STDMETHODCALLTYPE OnReleaseDevice(IDirect3DDevice9*);
ULONG STDMETHODCALLTYPE OnReleaseVS(IDirect3DVertexShader9*);
HRESULT STDMETHODCALLTYPE OnPresent(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
HRESULT STDMETHODCALLTYPE OnReset(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*);
HRESULT STDMETHODCALLTYPE OnCreateVS(IDirect3DDevice9*,const DWORD*,IDirect3DVertexShader9**);
HRESULT STDMETHODCALLTYPE OnCreatePS(IDirect3DDevice9*,const DWORD*,IDirect3DPixelShader9**);
HRESULT STDMETHODCALLTYPE OnCreateStateBlock(IDirect3DDevice9*,D3DSTATEBLOCKTYPE,IDirect3DStateBlock9**);
HRESULT STDMETHODCALLTYPE OnCaptureStateBlock(IDirect3DStateBlock9*);
HRESULT STDMETHODCALLTYPE OnApplyStateBlock(IDirect3DStateBlock9*);
HRESULT STDMETHODCALLTYPE OnBeginStateBlock(IDirect3DDevice9*);
HRESULT STDMETHODCALLTYPE OnEndStateBlock(IDirect3DDevice9*,IDirect3DStateBlock9**);
HRESULT STDMETHODCALLTYPE OnSampler(IDirect3DDevice9*,DWORD,D3DSAMPLERSTATETYPE,DWORD);
HRESULT STDMETHODCALLTYPE OnSetTexture(IDirect3DDevice9*,DWORD,IDirect3DBaseTexture9*);
HRESULT STDMETHODCALLTYPE OnDraw(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT);
HRESULT STDMETHODCALLTYPE OnDrawIndexed(IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
HRESULT STDMETHODCALLTYPE OnDrawUP(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT);
HRESULT STDMETHODCALLTYPE OnDrawIndexedUP(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT,UINT,const void*,D3DFORMAT,const void*,UINT);

// A failed early attempt must not permanently consume the only install chance:
// the loader may not yet have finished preparing the original camera parser.
// Serialize attempts from the loader worker and the first D3D9 initialization.
void TryInstallCameraFarPlaneHook() {
  std::lock_guard<std::mutex> lock(cameraFarPlaneHookMutex);
  if(cameraFarPlaneHookInstalled || cameraFarPlaneScale<=1.0001f)return;
  cameraFarPlaneHookInstalled=InstallCameraFarPlaneHook();
  if(!cameraFarPlaneHookInstalled)
    Log("[Camera] far-plane hook not installed; a later D3D9 attempt may retry\r\n");
}
// Run outside DllMain, before the first texture request when the loader
// calls InitializeASI synchronously. OnCreate9 remains a fallback for
// LoadLibrary-only loaders. Optional resource failures must not prevent D3D9.
void TryInstallTextureCache() noexcept {
  try {
    if(GetPrivateProfileIntW(L"Graphics",L"EnableXboxTextureCache",0,ini)!=1)return;
    const unsigned hooks=hulkpc::texturecache::Install(ini,&HulkBridgeOriginalTextureOwners);
    Log("[TextureCache] matching D3DX9 texture imports hooked: %u\r\n",hooks);
  } catch(...) {
    OutputDebugStringA("HulkPC: optional DDS cache initialization failed\n");
  }
}
void TryInstallSharedSM3() noexcept {
  try {
    if(hulkpc::sm3::physicsmain::Install(ini))
      Log("[SM3] Selected-group main capture installed (diagnostic only)\r\n");
    if(hulkpc::sm3::originalstream::Install(ini))
      Log("[SM3] Original model stream capture installed (diagnostic only)\r\n");
    if(hulkpc::sm3::originaldraw::Install(ini))
      Log("[SM3] Original draw scope installed; replacement=%u\r\n",
          unsigned(hulkpc::sm3::originaldraw::ReplacementEnabled()));
  } catch(...) {OutputDebugStringA("HulkPC: optional shared SM3 initialization failed\n");}
}
IDirect3D9* WINAPI OnCreate9(UINT sdk) {
  if(!realCreate9)return nullptr;
  if(!ExactOriginalHulk())return realCreate9(sdk);
  try {
    EnsureResourceBridge();
    LoadConfig();
    if(cameraFarPlaneScale>1.0001f) TryInstallCameraFarPlaneHook();
    TryInstallCityLodHook();
    TryInstallSkyClockHook();
    TryInstallSharedSM3();
    TryInstallTextureCache();
  } catch(...) {
    OutputDebugStringA("HulkPC: optional D3D9 initialization failed\n");
  }
  auto* api=realCreate9(sdk);
  if(api && ReplaceVtable(api,16,&OnCreateDevice,realCreateDevice))
    Log("[ASI] HULK.EXE x86; Direct3DCreate9 / CreateDevice hook installed\r\n");
  return api;
}
// Attach-time and late worker attempts must agree on IAT ownership. An
// already installed hook is success, not a reason to retry for two seconds.
std::mutex iatHookMutex;
bool HookIat() {
  if(!OriginalHulk())return false;
  std::lock_guard<std::mutex> lock(iatHookMutex);
  auto* exe=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
  HMODULE dll=GetModuleHandleW(L"d3d9.dll");
  if(!dll)return false;
  void* target=reinterpret_cast<void*>(GetProcAddress(dll,"Direct3DCreate9"));
  auto** thunk=reinterpret_cast<void**>(exe+0x003cc310u);
  if(!target)return false;
  if(*thunk==reinterpret_cast<void*>(&OnCreate9))
    return realCreate9!=nullptr;
  if(*thunk!=target)return false; // Do not overwrite another ASI's hook.
  DWORD old=0;
  if(!VirtualProtect(thunk,sizeof(void*),PAGE_READWRITE,&old))return false;
  // Recheck after changing page protection, before taking ownership.
  if(*thunk!=target) {
    DWORD unused=0;
    VirtualProtect(thunk,sizeof(void*),old,&unused);
    return false;
  }
  // The import may outlive a loader's reference to this ASI. Keep the
  // destination mapped before publishing the hook; never overwrite a racing
  // foreign hook between the ownership check and the actual pointer store.
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&OnCreate9),&pinned)) {
    DWORD unused=0;
    VirtualProtect(thunk,sizeof(void*),old,&unused);
    return false;
  }
  realCreate9=reinterpret_cast<Create9>(target);
  void* observed=InterlockedCompareExchangePointer(
      reinterpret_cast<PVOID volatile*>(thunk),
      reinterpret_cast<PVOID>(&OnCreate9),target);
  DWORD unused=0;
  VirtualProtect(thunk,sizeof(void*),old,&unused);
  return observed==target;
}
// Explicit loader entry and compatibility worker share initialization.
// A loader calling us synchronously must not return to the game's first
// resource or camera request while only the archive half is installed.
bool InitializePCOutsideLoaderLock() {
  if(!ExactOriginalHulk())return false;
  EnsureResourceBridge();
  LoadConfig();
  if(cameraFarPlaneScale>1.0001f) TryInstallCameraFarPlaneHook();
  TryInstallCityLodHook();
  TryInstallSkyClockHook();
  // Shared SM3 code publication is restricted to the Direct3DCreate9 bootstrap.
  // HookIat is idempotent and independently serialized. Retry immediately
  // if Direct3D9 became available since DLL_PROCESS_ATTACH.
  if(!HookIat())return false;
  // HookIat pins the ASI before publication. Do not expose D3DX hooks
  // from an unpinned module or while the loader lock is held.
  TryInstallTextureCache();
  return true;
}
DWORD WINAPI TryLateHook(void*) {
  if(!ExactOriginalHulk())return 0;
  bool initialized=false;
  try { initialized=InitializePCOutsideLoaderLock(); } catch(...) {}
  if(!initialized) {
    // Do not wait inside a loader callback. Only the compatibility worker
    // retries when D3D9 has not yet loaded or a foreign hook owns the slot.
    for(unsigned n=0;n<200;++n) {
      if(HookIat()) {
        TryInstallTextureCache();
        return 0;
      }
      Sleep(10);
    }
    OutputDebugStringA("HulkPC: original D3D9 import not found, leaving game untouched\n");
  }
  return 0;
}
HRESULT STDMETHODCALLTYPE OnCreateDevice(IDirect3D9* api,UINT adapter,
  D3DDEVTYPE type,HWND window,DWORD flags,D3DPRESENT_PARAMETERS* pp,
  IDirect3DDevice9** result) {
  if(!realCreateDevice)return D3DERR_INVALIDCALL;
  if(!pp||!result)return realCreateDevice(api,adapter,type,window,flags,pp,result);
  const D3DPRESENT_PARAMETERS original=*pp;
  // Capture our own change before calling the driver: a failed CreateDevice
  // is allowed to modify the caller's presentation parameters.
  const bool sizeChanged=width && height && !pp->Windowed &&
    (pp->BackBufferWidth!=width || pp->BackBufferHeight!=height);
  const bool intervalChanged=forceImmediatePresent &&
    pp->PresentationInterval!=D3DPRESENT_INTERVAL_IMMEDIATE;
  const bool changed=sizeChanged || intervalChanged;
  if(sizeChanged) {
    pp->BackBufferWidth=width;
    pp->BackBufferHeight=height;
    // A refresh rate selected for the old resolution may be invalid.
    pp->FullScreen_RefreshRateInHz=D3DPRESENT_RATE_DEFAULT;
  }
  if(intervalChanged)
    pp->PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
  HRESULT hr=realCreateDevice(api,adapter,type,window,flags,pp,result);
  if(FAILED(hr)) {
    // A failed driver call may mutate presentation parameters even when no
    // override was requested. Never return driver-written garbage to the game.
    *pp=original;
    *result=nullptr;
    if(changed) {
      hr=realCreateDevice(api,adapter,type,window,flags,pp,result);
      if(FAILED(hr)) {
        *pp=original;
        *result=nullptr;
      }
    }
  }
  if(SUCCEEDED(hr) && *result) {
    // A successful fallback may have changed hDeviceWindow. Record the
    // effective presentation HWND, not the application's focus HWND.
    // Device lifetime tracking must be installed before any other device
    // hooks or sampler records. Incompatible DXVK/foreign COM vtables fail
    // closed instead of leaving uncollectable per-device state behind.
    if(!ReplaceVtable(*result,2,&OnReleaseDevice,realReleaseDevice)) {
      Log("[D3D9] Release hook unavailable; refusing partial device hooks\r\n");
      return hr;
    }
    // A new device starts with fresh sampler state. Never replay requests
    // recorded for a previous device after a CreateDevice/recreate cycle.
    {std::lock_guard lock(mipMutex);
     auto& state=samplerStates[*result];
     state=DeviceSamplerState{};
     state.presentationEpoch=++nextPresentationEpoch;
     state.presentationWindow=pp->hDeviceWindow ? pp->hDeviceWindow : window;}
    // Do not erase shader reflections belonging to other live D3D9 devices.
    // CreateVertexShader replaces a reflection entry when an address is reused,
    // and Reset does not destroy managed shader objects. Clearing the global
    // map here could silently disable Hor+ on an unrelated live device.
    // Keep existing entries until shader/device lifetime tracking is added.
    D3DCAPS9 caps{};
    // D3D9 has separate mip-filter capabilities for 2D/cube/volume textures.
    // Keep the exact device caps: DXVK or older native drivers may differ.
    const bool capsKnown=SUCCEEDED((*result)->GetDeviceCaps(&caps));
    const bool fixedHardware=(flags&D3DCREATE_HARDWARE_VERTEXPROCESSING)!=0 &&
      (flags&(D3DCREATE_MIXED_VERTEXPROCESSING|D3DCREATE_SOFTWARE_VERTEXPROCESSING))==0;
    const DWORD mipLinearCaps2D=capsKnown ? caps.TextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR : 0;
    const DWORD mipLinearCapsCube=capsKnown ? caps.CubeTextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR : 0;
    const DWORD mipLinearCapsVolume=capsKnown ? caps.VolumeTextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR : 0;
    ReplaceVtable(*result,16,&OnReset,realReset);
    ReplaceVtable(*result,17,&OnPresent,realPresent);
    ReplaceVtable(*result,91,&OnCreateVS,realCreateVS);
    ReplaceVtable(*result,106,&OnCreatePS,realCreatePS);
    // Track state-block recording even with all HUD/FOV options off.
    // Never inject AF/MIP calls into a game-owned recording or mutate its live
    // sampler rollback cache. Multithreaded devices cannot guarantee that
    // checking the recording flag and issuing the driver call are atomic.
    // GetSamplerState cannot retrieve values on a D3DCREATE_PUREDEVICE.
    const bool singleThreaded=(flags&(D3DCREATE_MULTITHREADED|D3DCREATE_PUREDEVICE))==0;
    const bool begin=singleThreaded && ReplaceVtable(*result,60,&OnBeginStateBlock,realBeginStateBlock);
    const bool end=begin && ReplaceVtable(*result,61,&OnEndStateBlock,realEndStateBlock);
    // CreateStateBlock captures live sampler state immediately. Require its
    // hook as well as Begin/End before enabling persistent sampler overrides.
    const bool captureReady=end && !(flags&D3DCREATE_PUREDEVICE) &&
        ReplaceVtable(*result,59,&OnCreateStateBlock,realCreateStateBlock);
    const bool textureHooked=captureReady && ReplaceVtable(*result,65,&OnSetTexture,realSetTexture);
    const bool samplerHooked=textureHooked && ReplaceVtable(*result,69,&OnSampler,realSampler);
    {std::lock_guard lock(mipMutex);
     auto& state=samplerStates[*result];
     state.filteringHooksReady=textureHooked && samplerHooked;
     state.fixedHardwareProcessing=fixedHardware;
     state.samplerCaps.Update(fixedHardware,capsKnown,caps); }
    // Scoped state modifications must not interleave between threads or
    // record temporary values in a game-owned D3D9 state block.
    const bool scopedAllowed=(flags&(D3DCREATE_MULTITHREADED|D3DCREATE_PUREDEVICE))==0;
    const bool hudAllowed=centerFixedFunctionHud && scopedAllowed && begin && end;
    const bool fontAllowed=(centerShaderFont || centerShaderRects) && scopedAllowed;
    const bool sceneAllowed=fixAspect && scopedAllowed;
    if(hudAllowed || fontAllowed || sceneAllowed) {
      const bool up=ReplaceVtable(*result,83,&OnDrawUP,realDrawUP);
      const bool indexed=up && ReplaceVtable(*result,84,&OnDrawIndexedUP,realDrawIndexedUP);
      bool scoped=false;
      if((fontAllowed || sceneAllowed) && up && indexed) {
        const bool draw=ReplaceVtable(*result,81,&OnDraw,realDraw);
        const bool drawIndexed=draw && ReplaceVtable(*result,82,&OnDrawIndexed,realDrawIndexed);
        // Begin/End hooks are installed independently of HUD/FOV.
        // Reuse the already checked state-block hooks.
        scoped=draw && drawIndexed && begin && end;
      }
      {std::lock_guard lock(mipMutex);
       auto& state=samplerStates[*result];
       state.hudHooksReady=hudAllowed && up && indexed;
       state.fontHooksReady=fontAllowed && scoped;
       state.sceneHooksReady=sceneAllowed && scoped;}
      Log("[HUD] fixed-function UP=%u; exact Font VS viewport=%u; exact shader rect UP=%u; scoped scene projection=%u\r\n",
          unsigned(hudAllowed && up && indexed),unsigned(centerShaderFont && fontAllowed && scoped),
          unsigned(centerShaderRects && fontAllowed && scoped),unsigned(sceneAllowed && scoped));
    }
    if(hulkpc::sm3::originaldraw::Enabled()&&scopedAllowed&&captureReady&&
       ReplaceVtable(*result,82,&OnDrawIndexed,realDrawIndexed)){
      std::lock_guard lock(mipMutex);samplerStates[*result].sm3HooksReady=true;
    }
    if(hulkpc::sm3::originaldraw::ScreenRectEnabled()&&scopedAllowed&&captureReady&&
       ReplaceVtable(*result,81,&OnDraw,realDraw)){
      std::lock_guard lock(mipMutex);samplerStates[*result].sm3ScreenHooksReady=true;
    }
    if(!samplerHooked)
      Log("[D3D9] Filtering disabled for device: incomplete state-block/texture/sampler hooks or multithreaded device\r\n");
    Log("[D3D9] trilinear mip: requested=%u caps 2D=%u cube=%u volume=%u\r\n",
        (unsigned)forceTrilinearMip,(unsigned)!!mipLinearCaps2D,
        (unsigned)!!mipLinearCapsCube,(unsigned)!!mipLinearCapsVolume);
    Log("[HulkPC] DXVK-compatible D3D9 x86 Hor+ experimental; audited ViewProj/Proj VS constants\r\n");
    Log("[D3D9] Device %ux%u fullscreen=%u, FOV experimental=%u, AF=%u\r\n",
        pp->BackBufferWidth,pp->BackBufferHeight,(unsigned)!pp->Windowed,
        (unsigned)fixAspect,anisotropy);
  }
  return hr;
}
ULONG STDMETHODCALLTYPE OnReleaseDevice(IDirect3DDevice9* dev) {
  if(!realReleaseDevice)return 1;
  // Drop cached child COM resources before forwarding the device Release.
  hulkpc::sm3::originalowner::ReleaseDevice(dev);
  const ULONG remaining=realReleaseDevice(dev);
  if(remaining==0) {
    std::lock_guard lock(mipMutex);
    samplerStates.erase(dev);
  }
  return remaining;
}
HRESULT STDMETHODCALLTYPE OnReset(IDirect3DDevice9* dev,D3DPRESENT_PARAMETERS* pp) {
  if(!realReset)return D3DERR_INVALIDCALL;
  // D3D9 implementations can share vtables across device instances. Do not
  // impose the game mode on devices that were never registered by CreateDevice.
  if(!IsTrackedDevice(dev))return realReset(dev,pp);
  // Retire device-local geometry before Reset; the next eligible original
  // Draw will authenticate and upload a fresh buffer set for the live VS.
  hulkpc::sm3::originalowner::ReleaseDevice(dev);
  // Apply the same opt-in fullscreen dimensions on Reset as CreateDevice.
  // A lost device may be reset repeatedly (including when DXVK is in use).
  // If the requested mode fails, retry the game's untouched parameters.
  D3DPRESENT_PARAMETERS original{};
  bool changed=false;
  if(pp) {
    original=*pp;
    const bool sizeChanged=width && height && !pp->Windowed &&
      (pp->BackBufferWidth!=width || pp->BackBufferHeight!=height);
    const bool intervalChanged=forceImmediatePresent &&
      pp->PresentationInterval!=D3DPRESENT_INTERVAL_IMMEDIATE;
    changed=sizeChanged || intervalChanged;
    if(sizeChanged) {
      pp->BackBufferWidth=width;
      pp->BackBufferHeight=height;
      // A refresh rate selected for the old resolution may be invalid.
      pp->FullScreen_RefreshRateInHz=D3DPRESENT_RATE_DEFAULT;
    }
    if(intervalChanged)
      pp->PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
  }
  // A failed Reset leaves the old device state in place. Invalidate the
  // tracked shader only after a successful reset, not before the call.
  const HRESULT firstHr=realReset(dev,pp);
  HRESULT hr=firstHr;
  if(FAILED(hr) && pp) {
    // D3D9 is permitted to rewrite the caller's parameters on failure.
    // Restore the host request even without an active override; otherwise a
    // failed ordinary Reset can poison the game's next lost-device retry.
    *pp=original;
    if(changed) {
      hr=realReset(dev,pp);
      if(FAILED(hr)) *pp=original;
      Log("[D3D9] Reset forced mode failed hr=0x%08lX; original retry hr=0x%08lX\r\n",
          (unsigned long)(unsigned int)firstHr,(unsigned long)(unsigned int)hr);
    }
  }
  if(SUCCEEDED(hr)) {
    // Reset can change the presentation window, or clear hDeviceWindow to
    // request the device's focus window. Never retain a stale HWND from a
    // previous fullscreen/windowed mode after a successful Reset.
    HWND effectiveWindow=pp ? pp->hDeviceWindow : nullptr;
    if(!effectiveWindow) {
      D3DDEVICE_CREATION_PARAMETERS creation{};
      if(SUCCEEDED(dev->GetCreationParameters(&creation)))
        effectiveWindow=creation.hFocusWindow;
    }
    // Refresh only after successful Reset, outside the state mutex.
    bool fixedHardware=false;
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it!=samplerStates.end())fixedHardware=it->second.fixedHardwareProcessing;}
    D3DCAPS9 caps{};
    const bool capsKnown=fixedHardware && SUCCEEDED(dev->GetDeviceCaps(&caps));
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it==samplerStates.end())return hr;
     auto& state=it->second;
     const bool filteringHooksReady=state.filteringHooksReady;
     const bool hudHooksReady=state.hudHooksReady;
     const bool fontHooksReady=state.fontHooksReady;
     const bool sceneHooksReady=state.sceneHooksReady;
     const bool sm3HooksReady=state.sm3HooksReady;
     state=DeviceSamplerState{};
     state.filteringHooksReady=filteringHooksReady;
     state.hudHooksReady=hudHooksReady;
     state.fontHooksReady=fontHooksReady;
     state.sceneHooksReady=sceneHooksReady;
     state.sm3HooksReady=sm3HooksReady;
     state.fixedHardwareProcessing=fixedHardware;
     state.samplerCaps.Update(fixedHardware,capsKnown,caps);
     state.presentationWindow=effectiveWindow;
     state.presentationEpoch=++nextPresentationEpoch;}
  }
  if(pp)Log("[D3D9] Reset %ux%u windowed=%u hr=0x%08lX\r\n",
            pp->BackBufferWidth,pp->BackBufferHeight,
            (unsigned)pp->Windowed,(unsigned long)(unsigned int)hr);
  return hr;
}
HRESULT STDMETHODCALLTYPE OnPresent(IDirect3DDevice9* dev,const RECT* a,
                                    const RECT* b,HWND c,const RGNDATA* d) {
  if(!realPresent)return D3DERR_INVALIDCALL;
  // Preserve the exact driver result. Failed/lost-device retries are not frames.
  const HRESULT hr=realPresent(dev,a,b,c,d);
  thread_local hulkpc::PresentTelemetry clock;
  thread_local LARGE_INTEGER frequency{};
  uint64_t epoch=0;
  HWND regularWindow=nullptr;
  {
    std::lock_guard lock(mipMutex);
    const auto it=samplerStates.find(dev);
    if(it==samplerStates.end())return hr;
    epoch=it->second.presentationEpoch;
    regularWindow=it->second.presentationWindow;
  }
  if(FAILED(hr)) {
    clock.Record(epoch,false,0,0);
    return hr;
  }
  LARGE_INTEGER now{};
  if((!frequency.QuadPart && !QueryPerformanceFrequency(&frequency)) ||
     !QueryPerformanceCounter(&now)) {
    frequency.QuadPart=0;
    clock.Record(epoch,false,0,0);
    return hr;
  }
  const auto sample=clock.Record(epoch,true,now.QuadPart,frequency.QuadPart);
  if(!sample.report)return hr;
  D3DVIEWPORT9 vp{};
  if(FAILED(dev->GetViewport(&vp)))vp={};
  UINT backWidth=0,backHeight=0,clientWidth=0,clientHeight=0;
  IDirect3DSurface9* back=nullptr;
  if(SUCCEEDED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) && back) {
    D3DSURFACE_DESC desc{};
    if(SUCCEEDED(back->GetDesc(&desc))) {
      backWidth=desc.Width;
      backHeight=desc.Height;
    }
  }
  if(back)back->Release();
  // A Present override is temporary; never store it as the device HWND.
  HWND clientWindow=(c && IsWindow(c)) ? c : regularWindow;
  if(!clientWindow || !IsWindow(clientWindow)) {
    D3DDEVICE_CREATION_PARAMETERS creation{};
    clientWindow=nullptr;
    if(SUCCEEDED(dev->GetCreationParameters(&creation)) &&
       creation.hFocusWindow && IsWindow(creation.hFocusWindow))
      clientWindow=creation.hFocusWindow;
  }
  if(clientWindow) {
    RECT client{};
    if(GetClientRect(clientWindow,&client) &&
       client.right>=client.left && client.bottom>=client.top) {
      clientWidth=UINT(client.right-client.left);
      clientHeight=UINT(client.bottom-client.top);
    }
  }
  // Report dimensions on the first successful frame and after Reset, not
  // only after a 300-frame wait. No fictitious initial FPS value.
  char fps[32]="n/a";
  if(sample.fps>0.0)sprintf_s(fps,sizeof(fps),"%.1f",sample.fps);
  Log("[D3D9] fps=%s viewport=%ux%u backbuffer=%ux%u client=%ux%u VS=%u PS=%u ViewProjVS=%u\r\n",
      fps,vp.Width,vp.Height,backWidth,backHeight,
      clientWidth,clientHeight,vsCount.load(),psCount.load(),viewProjCount.load());
  return hr;
}
ULONG STDMETHODCALLTYPE OnReleaseVS(IDirect3DVertexShader9* shader) {
  if(!realReleaseVS)return 1;
  // The final COM Release destroys the shader. Never dereference it after
  // forwarding; use the address only to retire its cached CTAB reflection.
  const ULONG remaining=realReleaseVS(shader);
  if(remaining==0) {
    std::lock_guard lock(shaderMutex);
    shaderMap.erase(shader);
  }
  return remaining;
}
HRESULT STDMETHODCALLTYPE OnCreateVS(IDirect3DDevice9* dev,const DWORD* data,
                                     IDirect3DVertexShader9** output) {
  if(!realCreateVS)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realCreateVS(dev,data,output);
  const HRESULT hr=realCreateVS(dev,data,output);
  if(SUCCEEDED(hr) && output && *output && IsTrackedDevice(dev)) {
    ShaderInfo reflection{};
    try {reflection=ReadCtab(*output);}catch(...){}
    // Identity recovered from the original PC SHADEREF.ARC. Renderer and
    // ScreenRect share a different VS; never change those full-screen passes.
    if(centerShaderFont) {
      UINT n=0;
      if(SUCCEEDED((*output)->GetFunction(nullptr,&n)) && n==376) {
        DWORD words[94]{};wchar_t hex[65]{};
        if(SUCCEEDED((*output)->GetFunction(words,&n)) && n==sizeof(words) &&
           hulkpc::texturecache::Digest(words,n,hex))
          reflection.originalFont=wcscmp(hex,
             L"9fbf5ecc75924160204d24fb0ebe9811f435af7a27131c9808c6da8a1240d655")==0;
      }
    }
    // A matching CTAB describes register layout, not clip-space math.
    // Keep the original camera shader whenever scoped Hor+ is requested;
    // otherwise mixing replaced and original world draws can produce
    // inconsistent geometry. Other shaders remain eligible for the cache.
    const bool sceneBinding=reflection.originalProjectionReg!=hulkpc::NoSceneProjectionRegister ||
        hulkpc::HasSceneProjectionBinding(reflection.hasView,reflection.hasWorld,
            reflection.matrixClass,reflection.originalFont,reflection.view);
    const bool protectOriginal=hulkpc::ProtectOriginalVertexShader(
        centerShaderFont,reflection.originalFont,fixAspect,sceneBinding);
    try {
      if(hulkpc::shadercache::ReplaceVertex(ini,dev,output,realCreateVS,protectOriginal))
        Log("[ShaderCache] explicit PC vertex shader replacement accepted by D3D9\r\n");
    } catch(...) { /* retain original shader */ }
    // Vertex shaders are COM objects. Remove their reflection when the last
    // reference goes away; otherwise an address reused for another object
    // can inherit stale camera metadata. Never overwrite a foreign hook.
    const bool releaseHooked=ReplaceVtable(*output,2,&OnReleaseVS,realReleaseVS);
    if(releaseHooked) {
      std::lock_guard lock(shaderMutex);
      shaderMap[*output]=reflection;
    } else {
      Log("[D3D9] VS Release hook unavailable; skipping unsafe CTAB cache\r\n");
    }
    ++vsCount;
    if(reflection.hasView)++viewProjCount;
  }
  return hr;
}
HRESULT STDMETHODCALLTYPE OnCreatePS(IDirect3DDevice9* dev,const DWORD* data,
                                     IDirect3DPixelShader9** output) {
  if(!realCreatePS)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realCreatePS(dev,data,output);
  const HRESULT hr=realCreatePS(dev,data,output);
  if(SUCCEEDED(hr) && IsTrackedDevice(dev)) {
    ++psCount;
    try {
      if(hulkpc::shadercache::Replace(ini,dev,output,realCreatePS))
        Log("[ShaderCache] explicit PC pixel shader replacement accepted by D3D9\r\n");
    } catch(...) { /* keep original shader */ }
  }
  return hr;
}
// State blocks bypass SetSamplerState hooks on some drivers. First remove
// our own changes from live state, so Capture never serializes an ASI
// override as an engine request. Single-threaded non-pure devices only.
void RestoreSamplerRequestsForBlock(IDirect3DDevice9* dev) {
  DeviceSamplerState snapshot{};
  {
    std::lock_guard lock(mipMutex);
    const auto it=samplerStates.find(dev);
    if(it==samplerStates.end() ||
       !it->second.stateBlock.AllowsOverrides(it->second.filteringHooksReady))return;
    snapshot=it->second;
  }
  bool ok=true;
  for(DWORD stage=0;stage<16;++stage) {
    const auto plan=hulkpc::PlanSamplerBlockBoundary(
        anisotropy!=0 && snapshot.minLinearRequested[stage],
        forceTrilinearMip && snapshot.mipPointRequested[stage],
        snapshot.afMaximumOverridden[stage],snapshot.afOriginalMaximum[stage]);
    if(plan.restoreMin && FAILED(realSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR)))ok=false;
    if(plan.restoreMip && FAILED(realSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT)))ok=false;
    if(plan.restoreMaximum) {
      if(SUCCEEDED(realSampler(dev,stage,D3DSAMP_MAXANISOTROPY,plan.maximum))) {
        std::lock_guard lock(mipMutex);
        const auto it=samplerStates.find(dev);
        if(it!=samplerStates.end())it->second.afMaximumOverridden[stage]=false;
      } else ok=false;
    }
  }
  if(!ok) {
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it!=samplerStates.end())it->second.filteringHooksReady=false;}
    OutputDebugStringA("[HulkPC] sampler state-block rollback failed; filtering disabled for device\n");
  }
}
// Replay only the engine requests, through the existing capability and
// texture-kind checks. Never bind a texture or inject calls while recording.
void ResumeSamplerEnhancements(IDirect3DDevice9* dev) {
  DeviceSamplerState snapshot{};
  {
    std::lock_guard lock(mipMutex);
    const auto it=samplerStates.find(dev);
    if(it==samplerStates.end() ||
       !it->second.stateBlock.AllowsOverrides(it->second.filteringHooksReady))return;
    snapshot=it->second;
  }
  for(DWORD stage=0;stage<16;++stage) {
    if(forceTrilinearMip && snapshot.mipPointRequested[stage] &&
       FAILED(OnSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT))) {
      RestoreSamplerRequestsForBlock(dev);
      return;
    }
    if(anisotropy && snapshot.minLinearRequested[stage] &&
       FAILED(OnSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR))) {
      RestoreSamplerRequestsForBlock(dev);
      return;
    }
  }
}
void InstallStateBlockHooks(IDirect3DDevice9* dev,IDirect3DStateBlock9* block) {
  if(!block)return;
  {
    std::lock_guard lock(mipMutex);
    const auto it=samplerStates.find(dev);
    if(it==samplerStates.end() || !it->second.filteringHooksReady)return;
  }
  if(ReplaceVtable(block,4,&OnCaptureStateBlock,realCaptureStateBlock) &&
     ReplaceVtable(block,5,&OnApplyStateBlock,realApplyStateBlock))return;
  {std::lock_guard lock(mipMutex);
   const auto it=samplerStates.find(dev);
   if(it!=samplerStates.end())it->second.filteringHooksReady=false;}
  OutputDebugStringA("[HulkPC] state-block capture/apply hook unavailable; filtering disabled for device\n");
}
HRESULT STDMETHODCALLTYPE OnCreateStateBlock(IDirect3DDevice9* dev,D3DSTATEBLOCKTYPE type,
                                              IDirect3DStateBlock9** block) {
  if(!realCreateStateBlock)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realCreateStateBlock(dev,type,block);
  RestoreSamplerRequestsForBlock(dev);
  const HRESULT hr=realCreateStateBlock(dev,type,block);
  if(SUCCEEDED(hr)&&block&&*block)InstallStateBlockHooks(dev,*block);
  ResumeSamplerEnhancements(dev);
  return hr;
}
HRESULT STDMETHODCALLTYPE OnCaptureStateBlock(IDirect3DStateBlock9* block) {
  if(!realCaptureStateBlock)return D3DERR_INVALIDCALL;
  IDirect3DDevice9* dev=nullptr;
  if(FAILED(block->GetDevice(&dev))) {
    if(dev)dev->Release();
    return realCaptureStateBlock(block);
  }
  if(hulkpc::sm3::DriverStateScope::Active(dev)){
    const HRESULT hr=realCaptureStateBlock(block);dev->Release();return hr;
  }
  if(dev)RestoreSamplerRequestsForBlock(dev);
  const HRESULT hr=realCaptureStateBlock(block);
  if(dev) {ResumeSamplerEnhancements(dev);dev->Release();}
  return hr;
}
HRESULT STDMETHODCALLTYPE OnApplyStateBlock(IDirect3DStateBlock9* block) {
  if(!realApplyStateBlock)return D3DERR_INVALIDCALL;
  IDirect3DDevice9* dev=nullptr;
  if(FAILED(block->GetDevice(&dev))) {
    if(dev)dev->Release();
    return realApplyStateBlock(block);
  }
  if(hulkpc::sm3::DriverStateScope::Active(dev)){
    const HRESULT hr=realApplyStateBlock(block);dev->Release();return hr;
  }
  if(dev)RestoreSamplerRequestsForBlock(dev);
  const HRESULT hr=realApplyStateBlock(block);
  if(dev) {
    // Do not assume a failed driver Apply left all live states unchanged.
    // Rebuild request flags from observed values on either HRESULT path.
    // While recording, the existing guard prevents all queries/replays.
    bool refresh=false;
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it!=samplerStates.end())
       refresh=it->second.stateBlock.AllowsOverrides(it->second.filteringHooksReady);}
    if(refresh) {
      bool minLinear[16]{},mipPoint[16]{};
      for(DWORD stage=0;stage<16;++stage) {
        // Failed reads must not resurrect old cache entries or consume an
        // output value left behind by a failing translation layer.
        if(anisotropy) {
          DWORD v=0;
          const HRESULT read=dev->GetSamplerState(stage,D3DSAMP_MINFILTER,&v);
          minLinear[stage]=hulkpc::ObservedSamplerRequest(
              true,SUCCEEDED(read),v,D3DTEXF_LINEAR);
        }
        if(forceTrilinearMip) {
          DWORD v=0;
          const HRESULT read=dev->GetSamplerState(stage,D3DSAMP_MIPFILTER,&v);
          mipPoint[stage]=hulkpc::ObservedSamplerRequest(
              true,SUCCEEDED(read),v,D3DTEXF_POINT);
        }
      }
      std::lock_guard lock(mipMutex);
      const auto it=samplerStates.find(dev);
      if(it!=samplerStates.end()) {
        for(unsigned stage=0;stage<16;++stage) {
          it->second.minLinearRequested[stage]=minLinear[stage];
          it->second.mipPointRequested[stage]=mipPoint[stage];
          it->second.afMaximumOverridden[stage]=false;
        }
      }
    }
  }
  if(dev) {ResumeSamplerEnhancements(dev);dev->Release();}
  return hr;
}
HRESULT STDMETHODCALLTYPE OnBeginStateBlock(IDirect3DDevice9* dev) {
  if(!realBeginStateBlock)return D3DERR_INVALIDCALL;
  RestoreSamplerRequestsForBlock(dev);
  const HRESULT hr=realBeginStateBlock(dev);
  if(SUCCEEDED(hr)) {
    std::lock_guard lock(mipMutex);
    const auto it=samplerStates.find(dev);
    if(it!=samplerStates.end())it->second.stateBlock.Begin(true);
  } else ResumeSamplerEnhancements(dev);
  return hr;
}
HRESULT STDMETHODCALLTYPE OnEndStateBlock(IDirect3DDevice9* dev,IDirect3DStateBlock9** block) {
  if(!realEndStateBlock)return D3DERR_INVALIDCALL;
  const HRESULT hr=realEndStateBlock(dev,block);
  if(SUCCEEDED(hr)) {
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it!=samplerStates.end())it->second.stateBlock.End(true);}
    if(block&&*block)InstallStateBlockHooks(dev,*block);
    ResumeSamplerEnhancements(dev);
  }
  return hr;
}
bool SceneProjectionScale(IDirect3DDevice9* dev,double& scale) {
  D3DVIEWPORT9 vp{};
  if(FAILED(dev->GetViewport(&vp))||!vp.Width||!vp.Height)
    return false;
  // Never infer a camera aspect from a HUD/minimap or partial viewport.
  // In particular, applying the 16:10 scale to a 4:3 UI viewport can
  // distort menu geometry even when its shader happens to expose ViewProj.
  // Only modify a full-target viewport; unknown targets fail closed.
  IDirect3DSurface9* renderTarget=nullptr;
  if(FAILED(dev->GetRenderTarget(0,&renderTarget)) || !renderTarget)
    return false;
  D3DSURFACE_DESC targetDesc{};
  const HRESULT descHr=renderTarget->GetDesc(&targetDesc);
  // Prefer the swap-chain backbuffer. Some D3D9 engines instead render
  // their 3D scene to a full-size texture, then composite it on Present.
  // Such passes are excluded by default. With explicit opt-in, accept only a
  // full-size render target matching the backbuffer dimensions and having a
  // matching depth-stencil surface with Z testing active. Fullscreen UI and
  // postprocessing passes normally lack these camera-depth prerequisites.
  IDirect3DSurface9* backbuffer=nullptr;
  const HRESULT backHr=dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&backbuffer);
  const bool isBackbuffer=SUCCEEDED(backHr) && backbuffer &&
                          renderTarget==backbuffer;
  D3DSURFACE_DESC backDesc{};
  const bool hasBackDesc=backbuffer &&
                        SUCCEEDED(backbuffer->GetDesc(&backDesc));
  bool eligible=isBackbuffer;
  // A matching offscreen target can still be a postprocessing/UI surface.
  // Require a texture-backed render target, not an arbitrary plain surface:
  // the intended scene-composite path renders to a texture and samples it
  // later. This is an additional safeguard, not proof of camera semantics.
  // D3D9 surfaces created as texture levels have an IDirect3DTexture9
  // container. Query that concrete interface first: some implementations
  // (including wrappers) do not expose the base-texture IID directly through
  // GetContainer even though the returned texture inherits that interface.
  // Never accept a cube face or a plain offscreen surface as a 2D scene RT.
  IDirect3DTexture9* sceneTexture=nullptr;
  bool textureBacked=false;
  if(allowOffscreenHorPlus && !isBackbuffer &&
     SUCCEEDED(renderTarget->GetContainer(
         IID_IDirect3DTexture9,
         reinterpret_cast<void**>(&sceneTexture))) && sceneTexture) {
    // A matching texture container is not enough: the active RT might be a
    // nonzero mip level. Only widen the full-resolution scene surface at mip 0.
    // COM identity is stable for repeated GetSurfaceLevel(0) queries.
    IDirect3DSurface9* topLevel=nullptr;
    if(SUCCEEDED(sceneTexture->GetSurfaceLevel(0,&topLevel)) && topLevel)
      textureBacked=(topLevel==renderTarget);
    if(topLevel)topLevel->Release();
  }
  if(sceneTexture)sceneTexture->Release();
  if(!eligible && textureBacked && SUCCEEDED(descHr) &&
     hasBackDesc && targetDesc.Width==backDesc.Width &&
     targetDesc.Height==backDesc.Height &&
     (targetDesc.Usage & D3DUSAGE_RENDERTARGET)!=0) {
    DWORD zEnable=D3DZB_FALSE;
    IDirect3DSurface9* depth=nullptr;
    if(SUCCEEDED(dev->GetRenderState(D3DRS_ZENABLE,&zEnable)) &&
       zEnable!=D3DZB_FALSE &&
       SUCCEEDED(dev->GetDepthStencilSurface(&depth)) && depth) {
      D3DSURFACE_DESC depthDesc{};
      eligible=SUCCEEDED(depth->GetDesc(&depthDesc)) &&
               depthDesc.Width==targetDesc.Width &&
               depthDesc.Height==targetDesc.Height;
    }
    if(depth)depth->Release();
  }
  if(backbuffer)backbuffer->Release();
  renderTarget->Release();
  if(FAILED(descHr) || !eligible || vp.X!=0 || vp.Y!=0 ||
     vp.Width!=targetDesc.Width || vp.Height!=targetDesc.Height)
    return false;
  // A full-backbuffer HUD can share the same shader constant names as the
  // world and bypass viewport/scissor guards. Do not widen projection uploads
  // during depth-disabled 2D compositing. Depth-tested translucent 3D remains
  // eligible: ZWRITEENABLE need not be set for a valid camera pass.
  DWORD depthTest=D3DZB_FALSE;
  if(FAILED(dev->GetRenderState(D3DRS_ZENABLE,&depthTest)) ||
     depthTest==D3DZB_FALSE)
    return false;
  // A full viewport alone does not mean the entire scene is being drawn.
  // The PC renderer may use a scissor rectangle for HUD panels, maps and
  // other partial passes while leaving the viewport at backbuffer size.
  // Do not change their ViewProj constants; fail closed on state-query errors.
  DWORD scissorEnabled=FALSE;
  if(FAILED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissorEnabled)))
    return false;
  if(scissorEnabled) {
    RECT scissor{};
    if(FAILED(dev->GetScissorRect(&scissor)) ||
       scissor.left!=0 || scissor.top!=0 ||
       scissor.right!=static_cast<LONG>(targetDesc.Width) ||
       scissor.bottom!=static_cast<LONG>(targetDesc.Height))
      return false;
  }
  scale=sourceAspect/(double(vp.Width)/vp.Height);
  if(!std::isfinite(scale)||scale<0.6||scale>1.8||
     std::abs(scale-1.0)<0.0001)return false;
  return true;
}
// Apply only to a verified full-target world draw, never to persistent
// engine constant state. A later UI draw or state-block capture must see
// the game's original ViewProj, regardless of shader binding/upload order.
struct ScopedSceneProjection {
  IDirect3DDevice9* dev=nullptr;
  UINT reg=0;
  float original[16]{};
  explicit ScopedSceneProjection(IDirect3DDevice9* device) {
    if(!fixAspect)return;
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(device);
     if(it==samplerStates.end() || !it->second.sceneHooksReady ||
        it->second.stateBlock.active)return;}
    IDirect3DVertexShader9* shader=nullptr;
    const HRESULT get=device->GetVertexShader(&shader);
    ShaderInfo reflected{};
    if(SUCCEEDED(get)&&shader) {
      std::lock_guard lock(shaderMutex);
      const auto it=shaderMap.find(shader);
      if(it!=shaderMap.end())reflected=it->second;
    }
    if(shader)shader->Release();
    if(reflected.originalFont || (reflected.originalProjectionReg!=11 &&
        reflected.originalProjectionReg!=21))return;
    double scale=1.0;
    if(!SceneProjectionScale(device,scale))return;
    reg=reflected.originalProjectionReg;
    if(FAILED(device->GetVertexShaderConstantF(reg,original,4)))return;
    float changed[16]{};
    if(!hulkpc::MakeHorPlusProjection(original,scale,changed))return;
    // Only the audited DP4 X register (c11 or c21) is modified.
    if(FAILED(device->SetVertexShaderConstantF(reg,changed,1)))return;
    dev=device;
  }
  ScopedSceneProjection(const ScopedSceneProjection&)=delete;
  ScopedSceneProjection& operator=(const ScopedSceneProjection&)=delete;
  ~ScopedSceneProjection() noexcept {
    if(dev && FAILED(dev->SetVertexShaderConstantF(reg,original,1))) {
      std::lock_guard lock(mipMutex);
      const auto it=samplerStates.find(dev);
      if(it!=samplerStates.end())it->second.sceneHooksReady=false;
      OutputDebugStringA("[HulkPC] scene projection restore failed; disabled for device\n");
    }
  }
  void Observe(HRESULT hr) const {
    if(dev && SUCCEEDED(hr) && !firstMappedScene.exchange(true))
      OutputDebugStringA("[HulkPC] original full-target 3D draw used scoped Hor+ projection\n");
  }
};
bool FilteringHooksReady(IDirect3DDevice9* dev) {
  std::lock_guard lock(mipMutex);
  const auto it=samplerStates.find(dev);
  return it!=samplerStates.end() &&
         it->second.stateBlock.AllowsOverrides(it->second.filteringHooksReady);
}
// Narrow opt-in HUD path: only fixed-function pre-transformed screen geometry
// submitted through UP calls, with no vertex/pixel shader, depth or scissor.
// This is not a classifier for the game's shader-based UI or vertex buffers.
bool PrepareHudVertices(IDirect3DDevice9* dev,const void* vertices,UINT count,
                        UINT stride,std::vector<unsigned char>& copy) {
  if(!centerFixedFunctionHud || !vertices || !count || count>16384 ||
     stride<16 || stride>256)return false;
  {std::lock_guard lock(mipMutex);
   const auto it=samplerStates.find(dev);
   if(it==samplerStates.end() ||
      !it->second.stateBlock.AllowsOverrides(it->second.hudHooksReady))return false;}
  DWORD fvf=0,z=0,scissor=0;
  if(FAILED(dev->GetFVF(&fvf)) || (fvf&D3DFVF_POSITION_MASK)!=D3DFVF_XYZRHW ||
     FAILED(dev->GetRenderState(D3DRS_ZENABLE,&z)) || z!=D3DZB_FALSE ||
     FAILED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissor)) || scissor)
    return false;
  IDirect3DVertexShader9* vs=nullptr;
  const HRESULT vsHr=dev->GetVertexShader(&vs);
  const bool fixedVS=SUCCEEDED(vsHr) && !vs;
  if(vs)vs->Release();
  if(!fixedVS)return false;
  IDirect3DPixelShader9* ps=nullptr;
  const HRESULT psHr=dev->GetPixelShader(&ps);
  const bool fixedPS=SUCCEEDED(psHr) && !ps;
  if(ps)ps->Release();
  if(!fixedPS)return false;
  D3DVIEWPORT9 vp{};
  if(FAILED(dev->GetViewport(&vp)) || vp.X || vp.Y || !vp.Width || !vp.Height ||
     vp.Width>16384 || vp.Height>16384)return false;
  IDirect3DSurface9* rt=nullptr;
  const HRESULT rtHr=dev->GetRenderTarget(0,&rt);
  IDirect3DSurface9* back=nullptr;
  const HRESULT backHr=dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back);
  D3DSURFACE_DESC desc{};
  const bool full=SUCCEEDED(rtHr) && SUCCEEDED(backHr) && rt && rt==back &&
                  SUCCEEDED(rt->GetDesc(&desc)) &&
                  desc.Width==vp.Width && desc.Height==vp.Height;
  if(back)back->Release();
  if(rt)rt->Release();
  if(!full || double(vp.Width)<=double(vp.Height)*4.0/3.0+2.0)return false;
  try { copy.resize(size_t(count)*stride); } catch(...) { return false; }
  memcpy(copy.data(),vertices,copy.size());
  return hulkpc::CenterHudVertices(copy.data(),count,stride,vp.Width,vp.Height);
}
void LogHudMapping() {
  const auto n=mappedHudDraws.fetch_add(1,std::memory_order_relaxed);
  if(n==0)Log("[HUD] first fixed-function XYZRHW draw centered; shader HUD not covered\r\n");
}
// Audit exact shader pairs at use, not just VS metadata: ScreenRect shares
// its VS with Renderer, and TexturedRect shares its VS with the movie decoder.
template<class Shader> bool RectShaderDigest(Shader* shader,UINT a,UINT b,wchar_t (&hex)[65]) {
  UINT n=0;
  DWORD words[177]{};
  if(!shader || FAILED(shader->GetFunction(nullptr,&n)) ||
     (n!=a && n!=b) || n>sizeof(words))return false;
  const UINT expected=n;
  if(FAILED(shader->GetFunction(words,&n)) || n!=expected)return false;
  try {return hulkpc::texturecache::Digest(words,n,hex);}catch(...){return false;}
}
bool ShaderRectEligible(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,UINT primitives,
    const void* vertices,UINT stride,UINT count=0,const void* indices=nullptr,UINT indexBytes=0) {
  if(!centerShaderRects || primitives!=2 || !vertices || stride>256)return false;
  hulkpc::HudRectTopology topology;
  if(type==D3DPT_TRIANGLELIST)topology=hulkpc::HudRectTopology::List;
  else if(type==D3DPT_TRIANGLESTRIP)topology=hulkpc::HudRectTopology::Strip;
  else if(type==D3DPT_TRIANGLEFAN)topology=hulkpc::HudRectTopology::Fan;
  else return false;
  if(!indices)count=type==D3DPT_TRIANGLELIST?6:4;
  if(count<4 || count>6)return false;
  {std::lock_guard lock(mipMutex);
   const auto it=samplerStates.find(dev);
   if(it==samplerStates.end() || !it->second.fontHooksReady ||
      it->second.stateBlock.active)return false;}
  IDirect3DVertexShader9* vs=nullptr;
  wchar_t hex[65]{};
  const HRESULT vh=dev->GetVertexShader(&vs);
  const auto kind=SUCCEEDED(vh) && RectShaderDigest(vs,240,300,hex)
      ? hulkpc::OriginalHudRectVS(hex) : hulkpc::HudRectKind::None;
  if(vs)vs->Release();
  if(kind==hulkpc::HudRectKind::None)return false;
  // D3D9 supplies a concrete POSITION0 declaration for the actual UP data.
  // Do not guess the vertex stride or read GPU-only vertex buffers.
  IDirect3DVertexDeclaration9* decl=nullptr;
  const HRESULT dh=dev->GetVertexDeclaration(&decl);
  D3DVERTEXELEMENT9 elems[65]{};
  UINT num=65;
  const bool got=SUCCEEDED(dh) && decl && SUCCEEDED(decl->GetDeclaration(elems,&num));
  if(decl)decl->Release();
  if(!got || num<2 || num>65 || elems[num-1].Stream!=0xff ||
     elems[num-1].Type!=D3DDECLTYPE_UNUSED)return false;
  UINT offset=0,components=0;
  for(UINT i=0;i+1<num;++i) {
    const auto& el=elems[i];
    if(el.Stream!=0 || el.Method!=D3DDECLMETHOD_DEFAULT)return false;
    if(el.Usage==D3DDECLUSAGE_POSITION && el.UsageIndex==0) {
      if(components || (el.Type!=D3DDECLTYPE_FLOAT3 && el.Type!=D3DDECLTYPE_FLOAT4))return false;
      offset=el.Offset;components=el.Type==D3DDECLTYPE_FLOAT3?3:4;
    }
  }
  if(!hulkpc::IsPartialHudRect(kind,topology,vertices,count,stride,offset,components,indices,indexBytes))
    return false;
  IDirect3DPixelShader9* ps=nullptr;
  const HRESULT ph=dev->GetPixelShader(&ps);
  const UINT bytes=kind==hulkpc::HudRectKind::Normalized?620:708;
  const bool match=SUCCEEDED(ph) && RectShaderDigest(ps,bytes,bytes,hex) &&
      hulkpc::MatchesOriginalHudRectPS(kind,hex);
  if(ps)ps->Release();
  return match;
}
// Scoped original Font or source-verified partial shader rectangle. Both
// require a full, depth-disabled backbuffer with no partial scissor, and
// both restore viewport and pixel correction before returning to the game.
struct ScopedFontViewport {
  IDirect3DDevice9* dev=nullptr;
  D3DVIEWPORT9 original{};
  float oldOffset[4]{};
  bool viewportChanged=false,offsetChanged=false,rectangle=false;
  void Restore() noexcept {
    if(!dev)return;
    bool ok=true;
    if(offsetChanged && FAILED(dev->SetVertexShaderConstantF(0,oldOffset,1)))ok=false;
    if(viewportChanged && FAILED(dev->SetViewport(&original)))ok=false;
    viewportChanged=offsetChanged=false;
    if(!ok) {
      {std::lock_guard lock(mipMutex);
       const auto it=samplerStates.find(dev);
       if(it!=samplerStates.end())it->second.fontHooksReady=false;}
      Log("[HUD] Shader UI state restore rejected; disabled for this device\r\n");
    }
    dev=nullptr;
  }
  explicit ScopedFontViewport(IDirect3DDevice9* device,bool rectEligible=false) {
    if(!centerShaderFont && !rectEligible)return;
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(device);
     if(it==samplerStates.end() || !it->second.fontHooksReady ||
        it->second.stateBlock.active)return;}
    if(!rectEligible) {
      IDirect3DVertexShader9* shader=nullptr;
      const HRESULT get=device->GetVertexShader(&shader);
      bool font=false;
      if(SUCCEEDED(get)&&shader) {
        std::lock_guard lock(shaderMutex);
        const auto it=shaderMap.find(shader);
        font=it!=shaderMap.end() && it->second.originalFont;
      }
      if(shader)shader->Release();
      if(!font)return;
    }
    rectangle=rectEligible;
    DWORD z=0,scissor=0;
    if(FAILED(device->GetRenderState(D3DRS_ZENABLE,&z)) || z!=D3DZB_FALSE ||
       FAILED(device->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissor)) ||
       FAILED(device->GetViewport(&original)) || original.X || original.Y)return;
    RECT clip{};
    if(scissor && FAILED(device->GetScissorRect(&clip)))return;
    if(!hulkpc::AllowsFontViewport(scissor!=FALSE,clip.left,clip.top,clip.right,clip.bottom,
                                  original.Width,original.Height))return;
    IDirect3DSurface9* rt=nullptr;
    IDirect3DSurface9* back=nullptr;
    const HRESULT r=device->GetRenderTarget(0,&rt);
    const HRESULT b=device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back);
    D3DSURFACE_DESC desc{};
    const bool full=SUCCEEDED(r)&&SUCCEEDED(b)&&rt&&rt==back&&
        SUCCEEDED(rt->GetDesc(&desc))&&desc.Width==original.Width&&desc.Height==original.Height;
    if(back)back->Release();
    if(rt)rt->Release();
    if(!full || FAILED(device->GetVertexShaderConstantF(0,oldOffset,1)))return;
    for(float v:oldOffset)if(!std::isfinite(v))return;
    hulkpc::FontViewportPlan plan;
    if(!hulkpc::PlanFontViewport(original.Width,original.Height,oldOffset[0],plan))return;
    D3DVIEWPORT9 centered=original;
    centered.X=plan.x;centered.Width=plan.width;
    dev=device;
    if(FAILED(dev->SetViewport(&centered))){dev=nullptr;return;}
    viewportChanged=true;
    const float changed[4]={plan.pixelOffsetX,oldOffset[1],oldOffset[2],oldOffset[3]};
    if(FAILED(dev->SetVertexShaderConstantF(0,changed,1))){Restore();return;}
    offsetChanged=true;
  }
  ScopedFontViewport(const ScopedFontViewport&)=delete;
  ScopedFontViewport& operator=(const ScopedFontViewport&)=delete;
  ~ScopedFontViewport(){Restore();}
  bool Active() const noexcept {return viewportChanged && offsetChanged;}
  void Observe(HRESULT hr) const {
    if(!Active() || FAILED(hr))return;
    if(rectangle) {
      if(!firstMappedRect.exchange(true))
        Log("[HUD] exact original partial shader rectangle centered in 4:3 viewport\r\n");
    } else if(!firstMappedFont.exchange(true)) {
      Log("[HUD] exact original Font VS draw used centered 4:3 viewport\r\n");
    }
  }
};
HRESULT STDMETHODCALLTYPE OnDraw(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,
                                  UINT start,UINT count) {
  if(!realDraw)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realDraw(dev,type,start,count);
  if(hulkpc::sm3::originaldraw::ScreenRectEnabled()){
    const auto caller=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
    bool ready=false;
    {std::lock_guard lock(mipMutex);const auto it=samplerStates.find(dev);
     ready=it!=samplerStates.end()&&it->second.sm3ScreenHooksReady&&!it->second.stateBlock.active;}
    HRESULT replacement=E_FAIL;
    if(ready&&hulkpc::sm3::originaldraw::TryScreenRect(dev,caller,type,start,count,
        [&]()noexcept{return realDraw(dev,type,start,count);},replacement))return replacement;
  }
  ScopedFontViewport font(dev);
  ScopedSceneProjection scene(dev);
  const HRESULT hr=realDraw(dev,type,start,count);font.Observe(hr);scene.Observe(hr);return hr;
}
HRESULT STDMETHODCALLTYPE OnDrawIndexed(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,
          INT base,UINT min,UINT vertices,UINT start,UINT count) {
  if(!realDrawIndexed)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realDrawIndexed(dev,type,base,min,vertices,start,count);
  if(hulkpc::sm3::originaldraw::Enabled()){
    const auto caller=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
    bool ready=false;
    {std::lock_guard lock(mipMutex);const auto it=samplerStates.find(dev);
     ready=it!=samplerStates.end()&&it->second.sm3HooksReady&&!it->second.stateBlock.active;}
    HRESULT replacement=E_FAIL;
    if(ready&&hulkpc::sm3::originaldraw::TryDraw(dev,caller,type,base,min,start,count,
        [&]() noexcept {return realDrawIndexed(dev,type,base,min,vertices,start,count);},replacement,vertices))
      return replacement;
  }
  ScopedFontViewport font(dev);
  ScopedSceneProjection scene(dev);
  const HRESULT hr=realDrawIndexed(dev,type,base,min,vertices,start,count);font.Observe(hr);scene.Observe(hr);return hr;
}
HRESULT STDMETHODCALLTYPE OnDrawUP(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,
                                    UINT primitives,const void* vertices,UINT stride) {
  if(!realDrawUP)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realDrawUP(dev,type,primitives,vertices,stride);
  ScopedFontViewport font(dev,ShaderRectEligible(dev,type,primitives,vertices,stride));
  if(font.Active()) {
    const HRESULT hr=realDrawUP(dev,type,primitives,vertices,stride);
    font.Observe(hr);return hr;
  }
  UINT count=0;
  if(primitives && primitives<=16384) {
    if(type==D3DPT_TRIANGLELIST && primitives<=16384/3)count=primitives*3;
    else if((type==D3DPT_TRIANGLESTRIP || type==D3DPT_TRIANGLEFAN) &&
            primitives<=16382)count=primitives+2;
  }
  std::vector<unsigned char> copy;
  if(count && PrepareHudVertices(dev,vertices,count,stride,copy)) {
    const HRESULT hr=realDrawUP(dev,type,primitives,copy.data(),stride);
    if(SUCCEEDED(hr))LogHudMapping();
    return hr;
  }
  ScopedSceneProjection scene(dev);
  const HRESULT hr=realDrawUP(dev,type,primitives,vertices,stride);
  scene.Observe(hr);return hr;
}
HRESULT STDMETHODCALLTYPE OnDrawIndexedUP(IDirect3DDevice9* dev,D3DPRIMITIVETYPE type,
    UINT minVertex,UINT vertexCount,UINT primitives,const void* indices,
    D3DFORMAT format,const void* vertices,UINT stride) {
  if(!realDrawIndexedUP)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realDrawIndexedUP(dev,type,minVertex,vertexCount,primitives,indices,format,vertices,stride);
  const bool rect=minVertex==0 && indices &&
      (format==D3DFMT_INDEX16 || format==D3DFMT_INDEX32) &&
      ShaderRectEligible(dev,type,primitives,vertices,stride,vertexCount,indices,
                         format==D3DFMT_INDEX16?2:4);
  ScopedFontViewport font(dev,rect);
  if(font.Active()) {
    const HRESULT hr=realDrawIndexedUP(dev,type,minVertex,vertexCount,primitives,indices,format,vertices,stride);
    font.Observe(hr);return hr;
  }
  std::vector<unsigned char> copy;
  // Restrict the pointer interpretation to the unambiguous zero-based case.
  if(centerFixedFunctionHud && minVertex==0 && primitives && primitives<=16384 &&
     indices && (format==D3DFMT_INDEX16 || format==D3DFMT_INDEX32) &&
     (type==D3DPT_TRIANGLELIST || type==D3DPT_TRIANGLESTRIP || type==D3DPT_TRIANGLEFAN) &&
     PrepareHudVertices(dev,vertices,vertexCount,stride,copy) &&
     hulkpc::HudIndicesInRange(indices,
         type==D3DPT_TRIANGLELIST ? primitives*3u : primitives+2u,
         format==D3DFMT_INDEX16 ? 2u : 4u,vertexCount)) {
    const HRESULT hr=realDrawIndexedUP(dev,type,minVertex,vertexCount,primitives,
                                        indices,format,copy.data(),stride);
    if(SUCCEEDED(hr))LogHudMapping();
    return hr;
  }
  ScopedSceneProjection scene(dev);
  const HRESULT hr=realDrawIndexedUP(dev,type,minVertex,vertexCount,primitives,
                           indices,format,vertices,stride);
  scene.Observe(hr);return hr;
}
HRESULT STDMETHODCALLTYPE OnSetTexture(IDirect3DDevice9* dev,DWORD stage,
                                       IDirect3DBaseTexture9* texture) {
  if(!realSetTexture)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realSetTexture(dev,stage,texture);
  const HRESULT hr=realSetTexture(dev,stage,texture);
  if(SUCCEEDED(hr) && stage<16 && realSampler && FilteringHooksReady(dev)) {
    bool point=false,linear=false,restoreMaximum=false;
    DWORD originalMaximum=0;
    {std::lock_guard lock(mipMutex);
     point=samplerStates[dev].mipPointRequested[stage];
     linear=samplerStates[dev].minLinearRequested[stage];
     restoreMaximum=samplerStates[dev].afMaximumOverridden[stage];
     originalMaximum=samplerStates[dev].afOriginalMaximum[stage];
    }
    // MIP restoration is independent of AF MAX restoration. Do it first:
    // even if the driver rejects MAXANISOTROPY rollback and we return early,
    // an unbound sampler must not retain the ASI's forced LINEAR mip filter.
    // The engine requested POINT mip filtering before the ASI upgraded it to
    // LINEAR. Retire that upgrade when the texture is unbound, just as the
    // anisotropic MIN override is retired above. Keep the recorded request
    // so a later supported texture can receive trilinear filtering again.
    if(!texture && forceTrilinearMip && point) {
      const HRESULT mipHr=realSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT);
      if(FAILED(mipHr))
        Log("[D3D9] MIP POINT restore on unbind failed stage=%lu hr=0x%08lX\r\n",
            (unsigned long)stage,(unsigned long)(unsigned int)mipHr);
    }
    // Restore the game's MAXANISOTROPY before evaluating the new texture.
    // A failed restore must not silently discard our rollback record or
    // apply a second AF override over the still-modified sampler.
    if(restoreMaximum) {
      const HRESULT restoreHr=realSampler(dev,stage,D3DSAMP_MAXANISOTROPY,originalMaximum);
      if(FAILED(restoreHr)) {
        Log("[D3D9] AF maximum restore failed stage=%lu hr=0x%08lX\r\n",
            (unsigned long)stage,(unsigned long)(unsigned int)restoreHr);
        // The new texture is already bound: avoid leaking the previous
        // texture's anisotropic MIN state onto an incompatible texture.
        // Preserve the MAX rollback record for the next restoration attempt.
        if(linear) {
          const HRESULT minHr=realSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
          if(FAILED(minHr))
            Log("[D3D9] AF MIN repair failed stage=%lu hr=0x%08lX\r\n",
                (unsigned long)stage,(unsigned long)(unsigned int)minHr);
        }
        // An AF rollback failure must not leave the previous texture's
        // enhanced LINEAR MIP state on a newly bound single-level/UI texture.
        // The normal OnSampler reapply below is skipped by this early return.
        if(texture && forceTrilinearMip && point) {
          const HRESULT mipHr=realSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT);
          if(FAILED(mipHr))
            Log("[D3D9] MIP POINT repair after AF failure stage=%lu hr=0x%08lX\r\n",
                (unsigned long)stage,(unsigned long)(unsigned int)mipHr);
        }
        return hr;
      }
      {
        std::lock_guard lock(mipMutex);
        samplerStates[dev].afMaximumOverridden[stage]=false;
      }
    }
    // An explicit engine MAXANISOTROPY request can retire our MAX rollback
    // record while leaving the previously enhanced MIN filter in place.
    // Therefore MIN restoration on unbind must not depend on that record.
    // Do not force a filter when AF is disabled or no LINEAR request exists.
    if(!texture && anisotropy && linear) {
      const HRESULT minHr=realSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
      if(FAILED(minHr))
        Log("[D3D9] AF MIN restore on unbind failed stage=%lu hr=0x%08lX\r\n",
            (unsigned long)stage,(unsigned long)(unsigned int)minHr);
    }
    // Reapply after binding: capability checks depend on the bound texture.
    // This also restores the game's LINEAR min filter when the next texture
    // cannot use the anisotropic override from a previous texture.
    // An unbound stage has no texture to filter. Preserve the game's recorded
    // requests for a future binding, but do not force enhanced filtering now.
    if(texture && forceTrilinearMip && point) {
      // If the optional override is rejected after a texture-type switch,
      // restore the game's original POINT request rather than leaving the
      // previous texture's LINEAR mip state behind.
      if(FAILED(OnSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT))) {
        const HRESULT fallbackHr=realSampler(dev,stage,D3DSAMP_MIPFILTER,D3DTEXF_POINT);
        if(FAILED(fallbackHr))
          Log("[D3D9] MIP POINT fallback failed stage=%lu hr=0x%08lX\r\n",
              (unsigned long)stage,(unsigned long)(unsigned int)fallbackHr);
      }
    }
    if(texture && anisotropy && linear) {
      // Likewise, a failed anisotropic reapply must not leak the previous
      // texture's anisotropic MIN state onto an unsupported new binding.
      if(FAILED(OnSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR))) {
        const HRESULT fallbackHr=realSampler(dev,stage,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
        if(FAILED(fallbackHr))
          Log("[D3D9] MIN LINEAR fallback failed stage=%lu hr=0x%08lX\r\n",
              (unsigned long)stage,(unsigned long)(unsigned int)fallbackHr);
      }
    }
  }
  return hr;
}
// Only enhance mipmapped source textures, never render/depth surfaces.
bool IsFilterableSourceTexture(IDirect3DBaseTexture9* texture) {
  if(!texture || texture->GetLevelCount()<2)return false;
  DWORD usage=0;
  switch(texture->GetType()) {
    case D3DRTYPE_TEXTURE: {
      D3DSURFACE_DESC desc{};
      if(FAILED(static_cast<IDirect3DTexture9*>(texture)->GetLevelDesc(0,&desc)))return false;
      usage=desc.Usage;
      break;
    }
    case D3DRTYPE_CUBETEXTURE: {
      D3DSURFACE_DESC desc{};
      if(FAILED(static_cast<IDirect3DCubeTexture9*>(texture)->GetLevelDesc(0,&desc)))return false;
      usage=desc.Usage;
      break;
    }
    case D3DRTYPE_VOLUMETEXTURE: {
      D3DVOLUME_DESC desc{};
      if(FAILED(static_cast<IDirect3DVolumeTexture9*>(texture)->GetLevelDesc(0,&desc)))return false;
      usage=desc.Usage;
      break;
    }
    default:return false;
  }
  return (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL))==0;
}
HRESULT STDMETHODCALLTYPE OnSampler(IDirect3DDevice9* dev,DWORD sampler,
                                    D3DSAMPLERSTATETYPE type,DWORD value) {
  if(!realSampler)return D3DERR_INVALIDCALL;
  if(hulkpc::sm3::DriverStateScope::Active(dev))return realSampler(dev,sampler,type,value);
  if(!FilteringHooksReady(dev))return realSampler(dev,sampler,type,value);
  // An explicit engine MAX request supersedes any saved AF restoration.
  if(type==D3DSAMP_MAXANISOTROPY && sampler<16) {
    const HRESULT hr=realSampler(dev,sampler,type,value);
    if(SUCCEEDED(hr)) {
      std::lock_guard lock(mipMutex);
      samplerStates[dev].afMaximumOverridden[sampler]=false;
    }
    return hr;
  }
  // A rejected engine MIN request must not change the sampler's MAX state.
  // Apply the requested MIN first, then retire our AF maximum only after
  // D3D9 accepts that transition. Keep rollback ownership on restore failure.
  if(type==D3DSAMP_MINFILTER && sampler<16 && value!=D3DTEXF_LINEAR) {
    const HRESULT minHr=realSampler(dev,sampler,type,value);
    if(FAILED(minHr))return minHr;
    {
      std::lock_guard lock(mipMutex);
      samplerStates[dev].minLinearRequested[sampler]=false;
    }
    bool overridden=false;
    DWORD originalMaximum=0;
    {std::lock_guard lock(mipMutex);
     overridden=samplerStates[dev].afMaximumOverridden[sampler];
     originalMaximum=samplerStates[dev].afOriginalMaximum[sampler];}
    if(overridden) {
      const HRESULT restoreHr=realSampler(dev,sampler,D3DSAMP_MAXANISOTROPY,
                                          originalMaximum);
      if(SUCCEEDED(restoreHr)) {
        std::lock_guard lock(mipMutex);
        samplerStates[dev].afMaximumOverridden[sampler]=false;
      } else {
        Log("[D3D9] AF maximum restore on MIN change failed stage=%lu hr=0x%08lX\r\n",
            (unsigned long)sampler,(unsigned long)(unsigned int)restoreHr);
      }
    }
    return minHr;
  }
  // Track only successful engine requests. Failed SetSamplerState calls must
  // not poison the remembered state used by the next SetTexture bind.
  const bool trackMip=type==D3DSAMP_MIPFILTER && sampler<16;
  const bool trackMin=type==D3DSAMP_MINFILTER && sampler<16;
  const bool pointRequested=value==D3DTEXF_POINT;
  const bool linearRequested=value==D3DTEXF_LINEAR;
  // Query the calling device, not the last device created. Multiple D3D9
  // devices (including DXVK-backed devices) may advertise different caps.
  // Only query when an enhancement could actually use them.
  D3DCAPS9 currentCaps{};
  const bool haveCaps=(forceTrilinearMip && trackMip && pointRequested) ||
                      (anisotropy && trackMin && linearRequested);
  bool capsValid=false;
  if(haveCaps) {
    {std::lock_guard lock(mipMutex);
     const auto it=samplerStates.find(dev);
     if(it!=samplerStates.end())capsValid=it->second.samplerCaps.CopyTo(currentCaps);}
    // Mixed/software vertex processing may change the reported capabilities;
    // preserve live queries there, and on any failed hardware snapshot.
    if(!capsValid)capsValid=SUCCEEDED(dev->GetDeviceCaps(&currentCaps));
  }
  // Preserve NONE (no mip sampling) and MIN/MAG filters. Use the capability
  // for the actual bound texture kind rather than requiring every texture
  // class to support linear mip filtering. GetTexture returns an AddRef'd
  // interface; release it on every path. Unknown/unbound samplers pass through.
  if(forceTrilinearMip && sampler<16 &&
     type==D3DSAMP_MIPFILTER && value==D3DTEXF_POINT) {
    IDirect3DBaseTexture9* texture=nullptr;
    if(SUCCEEDED(dev->GetTexture(sampler,&texture)) && texture) {
      DWORD supported=0;
      switch(texture->GetType()) {
        case D3DRTYPE_TEXTURE: supported=capsValid ? (currentCaps.TextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR) : 0; break;
        case D3DRTYPE_CUBETEXTURE: supported=capsValid ? (currentCaps.CubeTextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR) : 0; break;
        case D3DRTYPE_VOLUMETEXTURE: supported=capsValid ? (currentCaps.VolumeTextureFilterCaps & D3DPTFILTERCAPS_MIPFLINEAR) : 0; break;
        default: break;
      }
      // Preserve the original filter on single-level textures (often HUD,
      // fonts or UI atlases). Trilinear filtering only has meaning when at
      // least two source mip levels exist; do not manufacture new mipmaps.
      const bool source=IsFilterableSourceTexture(texture);
      texture->Release();
      if(supported && source)value=D3DTEXF_LINEAR;
    }
  }
  if(anisotropy && capsValid && currentCaps.MaxAnisotropy>1 && sampler<16) {
    const unsigned maximum=std::min<DWORD>(anisotropy,currentCaps.MaxAnisotropy);
    // Do not rewrite the game's independent MAXANISOTROPY requests.
    // The optional AF path sets its own maximum only when a compatible
    // bound texture actually accepts an anisotropic MIN filter. Rewriting
    // MAX here could affect samplers whose texture is unsupported or absent.
    if(type==D3DSAMP_MINFILTER && value==D3DTEXF_LINEAR) {
      // D3D9 advertises anisotropic MIN filtering separately for 2D,
      // cube and volume textures. Never force an unsupported filter.
      IDirect3DBaseTexture9* bound=nullptr;
      DWORD supported=0;
      if(SUCCEEDED(dev->GetTexture(sampler,&bound)) && bound) {
        switch(bound->GetType()) {
          case D3DRTYPE_TEXTURE: supported=currentCaps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC; break;
          case D3DRTYPE_CUBETEXTURE: supported=currentCaps.CubeTextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC; break;
          case D3DRTYPE_VOLUMETEXTURE: supported=currentCaps.VolumeTextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC; break;
          default: break;
        }
        // Preserve single-level UI atlases, render targets and depth textures.
        // AF is intended for mipmapped scene textures, not screen-space passes.
        if(!IsFilterableSourceTexture(bound)) supported=0;
        bound->Release();
      }
      if(supported) {
        // A failed anisotropic MIN filter must not leave MAXANISOTROPY
        // modified behind the game's back. Save and restore that state on
        // failure; if it cannot be queried, use the original MIN filter.
        DWORD previousMaximum=0;
        if(SUCCEEDED(dev->GetSamplerState(sampler,D3DSAMP_MAXANISOTROPY,
                                          &previousMaximum))) {
          // Repeated LINEAR requests can observe our own forced maximum.
          // Keep the original game's value as the rollback target.
          DWORD rollbackMaximum=previousMaximum;
          {
            std::lock_guard lock(mipMutex);
            if(samplerStates[dev].afMaximumOverridden[sampler])
              rollbackMaximum=samplerStates[dev].afOriginalMaximum[sampler];
          }
          if(SUCCEEDED(realSampler(dev,sampler,D3DSAMP_MAXANISOTROPY,maximum))) {
            if(SUCCEEDED(realSampler(dev,sampler,type,D3DTEXF_ANISOTROPIC))) {
              std::lock_guard lock(mipMutex);
              samplerStates[dev].minLinearRequested[sampler]=true;
              if(!samplerStates[dev].afMaximumOverridden[sampler]) {
                samplerStates[dev].afOriginalMaximum[sampler]=rollbackMaximum;
                samplerStates[dev].afMaximumOverridden[sampler]=true;
              }
              return D3D_OK;
            }
            const HRESULT rollbackHr=realSampler(
                dev,sampler,D3DSAMP_MAXANISOTROPY,rollbackMaximum);
            if(SUCCEEDED(rollbackHr)) {
              // The original MAX has been restored. A previous successful AF
              // override must no longer own a stale rollback record.
              std::lock_guard lock(mipMutex);
              samplerStates[dev].afMaximumOverridden[sampler]=false;
            } else {
              // The driver's MAX state may still be our forced value.
              // Retain the original game maximum for a later texture/MIN
              // transition rather than silently losing rollback ownership.
              {
                std::lock_guard lock(mipMutex);
                if(!samplerStates[dev].afMaximumOverridden[sampler]) {
                  samplerStates[dev].afOriginalMaximum[sampler]=rollbackMaximum;
                  samplerStates[dev].afMaximumOverridden[sampler]=true;
                }
              }
              Log("[D3D9] AF maximum rollback after rejected MIN failed stage=%lu hr=0x%08lX\r\n",
                  (unsigned long)sampler,(unsigned long)(unsigned int)rollbackHr);
            }
          }
        }
      }
    }
  }
  // A forced trilinear MIP state is optional. Some D3D9 drivers (including
  // translation layers) may advertise the capability but reject this exact
  // sampler/texture combination. Fall back to the game's POINT request so
  // an enhancement cannot turn a valid game call into a rendering failure.
  HRESULT hr=realSampler(dev,sampler,type,value);
  if(FAILED(hr) && trackMip && pointRequested && value==D3DTEXF_LINEAR) {
    const HRESULT forcedHr=hr;
    hr=realSampler(dev,sampler,type,D3DTEXF_POINT);
    if(SUCCEEDED(hr))
      Log("[D3D9] trilinear rejected stage=%lu hr=0x%08lX; restored POINT\r\n",
          (unsigned long)sampler,(unsigned long)(unsigned int)forcedHr);
  }
  if(SUCCEEDED(hr) && (trackMip || trackMin)) {
    std::lock_guard lock(mipMutex);
    if(trackMip)samplerStates[dev].mipPointRequested[sampler]=pointRequested;
    if(trackMin)samplerStates[dev].minLinearRequested[sampler]=linearRequested;
  }
  // An earlier texture may have used our anisotropic MIN override. When the
  // game next requests LINEAR but the new binding does not support AF, the
  // normal SetSamplerState succeeds without entering the AF path above.
  // Retire our MAX override here as well, not just on non-LINEAR requests.
  // Otherwise an old forced maximum leaks into the new texture's sampler.
  if(SUCCEEDED(hr) && trackMin && linearRequested) {
    bool overridden=false;
    DWORD originalMaximum=0;
    {
      std::lock_guard lock(mipMutex);
      overridden=samplerStates[dev].afMaximumOverridden[sampler];
      originalMaximum=samplerStates[dev].afOriginalMaximum[sampler];
    }
    if(overridden) {
      const HRESULT restoreHr=realSampler(
          dev,sampler,D3DSAMP_MAXANISOTROPY,originalMaximum);
      if(SUCCEEDED(restoreHr)) {
        std::lock_guard lock(mipMutex);
        samplerStates[dev].afMaximumOverridden[sampler]=false;
      } else {
        Log("[D3D9] AF maximum restore on unsupported LINEAR failed stage=%lu hr=0x%08lX\r\n",
            (unsigned long)sampler,(unsigned long)(unsigned int)restoreHr);
      }
    }
  }
  return hr;
}
 } // namespace

// Explicit initialization for the bundled dinput8 proxy. False on foreign
// executables or when the D3D9 import cannot safely be hooked yet. The
// compatibility worker may still retry. No wait for the worker is required.
extern "C" __declspec(dllexport) BOOL WINAPI HulkPCInitialize() {
  try {return InitializePCOutsideLoaderLock()?TRUE:FALSE;}
  catch(...) {return FALSE;}
}
// Standard Ultimate ASI Loader callback (cdecl, void). Use its default
// deferred loading mode; do not call this under the loader lock.
extern "C" void __cdecl InitializeASI() {
  (void)HulkPCInitialize();
}

BOOL APIENTRY DllMain(HMODULE,DWORD reason,LPVOID) {
  if(reason==DLL_PROCESS_ATTACH) {
    // /MT uses the static CRT. Do not suppress its thread notifications.
    if(OriginalHulk()) {
      // Keep the existing immediate D3D9 thunk hook for LoadLibrary-only
      // loaders. All archive I/O, config and camera setup run outside DllMain.
      HookIat();
      // A loader may release its ASI reference before this worker runs.
      // Acquire a module reference before publishing the entry point.
      HMODULE self=nullptr;
      if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCWSTR>(&TryLateHook),&self)) {
        HANDLE worker=CreateThread(nullptr,0,TryLateHook,nullptr,0,nullptr);
        if(worker)CloseHandle(worker);
      }
    }
  }
  return TRUE;
}
