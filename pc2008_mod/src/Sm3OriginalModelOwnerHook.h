#pragma once
#include "Sm3NativeBank.h"
#include "Sm3OriginalModelCrosswalk.h"
#include "Sm3OriginalMeshCrosswalk.h"
#include "Sm3OriginalDrawScope.h"
#include "Sm3OriginalPcRoutes.h"
#include "Sm3PcLightDrawWitness.h"
#include "Sm3OriginalPcMaterial.h"
#include "Sm3OriginalBoneDrawWitness.h"
#include "Sm3GeometryCatalog.h"
#include "Sm3GeometryUpload.h"
#include "Sm3RigidGeometryGate.h"
#include "Sm3OwnerGeneration.h"
#include <set>
#include <tuple>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <cstdio>
#include <array>
#include <vector>
#include <limits>

namespace hulkpc::sm3::originalowner {
#if defined(_MSC_VER) && defined(_M_IX86)
inline std::atomic<bool> active{false};
inline std::recursive_mutex mutex;
inline OriginalSurfaceCrosswalk crosswalk;
inline OriginalMeshCrosswalk meshCrosswalk;
inline AuthoredMaterialCatalog rigidMaterials;
inline GeometryArchive rigidArchive;
inline bool rigidMaterialsReady=false;
inline std::atomic<bool> rigidGeometryReady{false};
struct RigidGeometryCacheEntry {
    IDirect3DDevice9* device{};
    OriginalMeshPair pair{};
    GeometryIdentity identity{};
    std::array<uint8_t,32> vertexShader{};
    uint64_t lastUse{};
    bool valid=false,reported=false;
    NativeGeometry geometry;
};
inline std::array<RigidGeometryCacheEntry,8> rigidGeometryCache{};
inline uint64_t rigidGeometryUseClock=0;
inline std::unordered_set<uint64_t> reportedMeshes;
inline bool pcRoutesVerified=false;
inline bool pcBoneCodeVerified=false;
inline GeometryCatalog boneGeometry;
inline std::set<std::tuple<uint32_t,uint32_t,uint32_t,uint32_t,uint32_t>> reportedBoneDraws;
inline std::set<std::tuple<uint32_t,uint32_t,uint32_t>> reportedRoutes,reportedMaterials;
inline std::unordered_map<uint32_t,std::vector<OriginalModelMeshOwner>> byMesh;
inline std::unordered_map<uint32_t,std::vector<uint32_t>> byModel;
inline std::unordered_set<uint64_t> reported,reportedLights;
inline std::set<std::tuple<uint32_t,uint32_t,uint32_t,uint32_t>> reportedLightDraws;
inline size_t total=0;
inline bool Read(uint32_t a,void* p,size_t n)noexcept {
    SIZE_T count=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),p,n,&count)!=FALSE&&count==n;
}
template<size_t N> bool CodeIs(uint32_t va,const std::array<uint8_t,N>& want)noexcept {
    std::array<uint8_t,N> got{};return Read(va,got.data(),N)&&got==want;
}
inline void Erase(uint32_t model) {
    const auto found=byModel.find(model);
    if(found==byModel.end())return;
    for(auto mesh:found->second){
        auto i=byMesh.find(mesh);
        if(i==byMesh.end())continue;
        auto& owners=i->second;
        const auto old=owners.size();
        owners.erase(std::remove_if(owners.begin(),owners.end(),[&](const auto& o){return o.model==model;}),owners.end());
        total-=old-owners.size();
        if(owners.empty())byMesh.erase(i);
    }
    byModel.erase(found);
}
inline void ClearRigidGeometryCacheLocked() noexcept {
    // Detach every entry before releasing any COM reference. D3D9 resource
    // Release may re-enter the device Release hook on the same thread.
    for(auto& entry:rigidGeometryCache) {
        entry.device=nullptr;
        entry.valid=false;
    }
    for(auto& entry:rigidGeometryCache) {
        entry.geometry.Clear();
        entry.pair={};entry.identity={};
        entry.vertexShader={};entry.lastUse=0;entry.reported=false;
    }
}
inline void Disable()noexcept {
    active.store(false,std::memory_order_release);
    rigidGeometryReady.store(false,std::memory_order_release);
    try {
        std::lock_guard lock(mutex);
        ClearRigidGeometryCacheLocked();
        rigidArchive.Close();
        rigidMaterialsReady=false;
    } catch(...) {}
}
inline void ReleaseDevice(IDirect3DDevice9* device) noexcept {
    if(!device)return;
    try {
        std::lock_guard lock(mutex);
        std::array<bool,8> retire{};
        for(std::size_t i=0;i<rigidGeometryCache.size();++i) {
            auto& entry=rigidGeometryCache[i];
            if(entry.device==device) {
                retire[i]=true;
                entry.device=nullptr;
                entry.valid=false;
            }
        }
        // Nested Release hooks see detached entries and cannot clear a COM
        // resource that is already being released.
        for(std::size_t i=0;i<rigidGeometryCache.size();++i)if(retire[i]) {
            auto& entry=rigidGeometryCache[i];
            entry.geometry.Clear();
            entry.pair={};entry.identity={};
            entry.vertexShader={};entry.lastUse=0;entry.reported=false;
        }
    } catch(...) { rigidGeometryReady.store(false,std::memory_order_release); }
}
inline void Forget(void* self)noexcept {
    if(!active.load(std::memory_order_acquire))return;
    try {std::lock_guard lock(mutex);Erase(reinterpret_cast<uint32_t>(self));}
    catch(...){Disable();}
}
inline void Register(void* self)noexcept {
    if(!active.load(std::memory_order_acquire))return;
    try{
        const uint32_t model=reinterpret_cast<uint32_t>(self);
        auto read=&Read;OriginalModelReader reader(read);
        std::vector<OriginalModelMeshOwner> rows;
        if(!reader.Capture(model,rows))return;
        // Only maintain model ownership for the explicitly staged crosswalk.
        // No shader/material pointer is manufactured or written to the game.
        rows.erase(std::remove_if(rows.begin(),rows.end(),[](const auto& row){
            return !crosswalk.Find(row,row.materialObject)&&!meshCrosswalk.Find(row,row.materialObject);
        }),rows.end());
        if(rows.empty())return;
        std::lock_guard lock(mutex);
        Erase(model);
        if(total+rows.size()>200000) {
            active.store(false,std::memory_order_release);
            rigidGeometryReady.store(false,std::memory_order_release);
            ClearRigidGeometryCacheLocked();
            rigidArchive.Close();
            rigidMaterialsReady=false;
            return;
        }
        auto& keys=byModel[model];keys.reserve(rows.size());
        for(const auto& row:rows){byMesh[row.mesh].push_back(row);keys.push_back(row.mesh);++total;}
    }catch(...){Disable();}
}
using NativeCall=uint32_t(__thiscall*)(void*,void*);
static uint32_t __fastcall Load(void* self,void*,void* stream){
    Forget(self);
    const auto result=reinterpret_cast<NativeCall>(0x005b3706u)(self,stream);
    Register(self);
    return result;
}
using NativeDestroy=uint32_t(__thiscall*)(void*,uint32_t);
static uint32_t __fastcall Destroy(void* self,void*,uint32_t flags){
    Forget(self);
    return reinterpret_cast<NativeDestroy>(0x005b34cfu)(self,flags);
}
inline bool ReplaceSlot(uint32_t addr,void* expected,void* replacement)noexcept {
    auto slot=reinterpret_cast<void* volatile*>(uintptr_t(addr));
    DWORD old=0;
    if(!VirtualProtect(const_cast<void**>(slot),sizeof(void*),PAGE_READWRITE,&old))return false;
    const bool replaced=InterlockedCompareExchangePointer(slot,replacement,expected)==expected;
    DWORD ignored=0;
    const bool protectedAgain=VirtualProtect(const_cast<void**>(slot),sizeof(void*),old,&ignored)!=FALSE;
    return replaced&&protectedAgain;
}
// Only published before device creation, after the original image SHA gate.
// If installation fails, any already-published callback still forwards to
// the native implementation with capture disabled.
inline bool Install(const wchar_t* ini,const std::filesystem::path& sm3Root,
                    bool requestRigidGeometry=false){
    if(!ini||(!requestRigidGeometry&&
       GetPrivateProfileIntW(L"Graphics",L"ExperimentalWorldOwnerCapture",0,ini)!=1))return false;
    rigidGeometryReady.store(false,std::memory_order_release);
    rigidMaterialsReady=false;
    {
        std::lock_guard lock(mutex);
        ClearRigidGeometryCacheLocked();
        rigidArchive.Close();
    }
    const bool redirected=GetPrivateProfileIntW(L"ResourceBridge",L"EnableResourceBridge",0,ini)==1;
    const auto direct=GetPrivateProfileIntW(L"ResourceBridge",L"DirectDataGeneration",0,ini);
    if(direct&&(direct<10||direct>17))return false;
    const auto category=redirected?GetPrivateProfileIntW(L"ResourceBridge",L"Category",0,ini):direct;
    OwnerGeneration generation{};
    if(!SelectOwnerGeneration(redirected,direct!=0,category,generation))return false;
    if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
    try {
        // Category 10 appends new model IDs without changing any prior
        // model payload or offset. The legacy surface table authenticates
        // only its original 39 rows; the expanded mesh table is separate.
        // Authenticate the actual files, not only the selected INI category.
        std::vector<uint8_t> resource;std::array<uint8_t,32> resourceHash{};
        const auto gameRoot=sm3Root.parent_path().parent_path();
        const auto dataRoot=redirected?sm3Root.parent_path()/L"Data":gameRoot/L"Data";
        // Direct Data uses the unredirected retail loader. Do not
        // authenticate a different directory than the actual game cwd.
        if(!redirected){
            std::wstring image(32768,L'\0');
            const DWORD n=GetModuleFileNameW(nullptr,image.data(),static_cast<DWORD>(image.size()));
            if(!n||n>=image.size())return false;
            image.resize(n);
            if(!std::filesystem::equivalent(std::filesystem::path(image).parent_path(),gameRoot)||
               !std::filesystem::equivalent(std::filesystem::current_path()/L"Data",dataRoot))return false;
        }
        if(!ReadPrivate(dataRoot/L"index.ind",generation.indexBytes,resource)||
           resource.size()!=generation.indexBytes||!Digest(resource,resourceHash))return false;
        const auto indexSize=resource.size();const auto indexSha=Hex(resourceHash);
        if(!ReadPrivate(dataRoot/L"MODELS.ARC",generation.modelBytes,resource)||!Digest(resource,resourceHash)||
           !MatchesOwnerGeneration(generation,indexSize,indexSha,resource.size(),Hex(resourceHash)))return false;
        if(category>=11){
            const auto verifyAux=[&](const wchar_t* name,OwnerAuxiliaryPin pin){
                return ReadPrivate(dataRoot/name,pin.bytes,resource)&&Digest(resource,resourceHash)&&
                    MatchesOwnerAuxiliary(pin,resource.size(),Hex(resourceHash));
            };
            if(!verifyAux(L"QUICKDAT.ARC",category==17?Destruction338QuickData:category==16?Destruction336QuickData:category==15?Destruction334QuickData:category==14?Destruction326QuickData:category==13?Destruction273QuickData:category==12?Destruction258QuickData:StagePairQuickData)||!verifyAux(L"HAVOKS.ARC",StagePairHavoks))return false;
        }
        if(!CodeIs(0x005b3706u,std::array<uint8_t,30>{0x55,0x8b,0xec,0x81,0xec,0x10,0x02,0x00,0x00,0x53,0x56,0x57,0x8b,0xf9,0xe8,0xfe,0xfb,0xff,0xff,0x8b,0x5d,0x08,0x53,0x8b,0xcf,0xe8,0x53,0x9c,0xfd,0xff}))return false;
        if(!CodeIs(0x005b34cfu,std::array<uint8_t,28>{0x56,0x8b,0xf1,0xe8,0xfc,0xfe,0xff,0xff,0xf6,0x44,0x24,0x08,0x01,0x74,0x07,0x56,0xe8,0xee,0xfd,0xff,0xff,0x59,0x8b,0xc6,0x5e,0xc2,0x04,0x00}))return false;
        if(!CodeIs(0x005b365du,std::array<uint8_t,70>{0x55,0x8b,0xec,0x56,0x8b,0x75,0x08,0x8b,0x06,0x57,0x6a,0x04,0x8d,0x4d,0x08,0x51,0x8b,0xce,0xff,0x50,0x0c,0x8b,0x4d,0x0c,0x33,0xff,0x57,0xff,0x75,0x08,0xe8,0x6b,0xfe,0xff,0xff,0x39,0x7d,0x08,0x7e,0x18,0x8b,0x4d,0x0c,0x57,0xe8,0x40,0x2a,0x03,0x00,0x50,0x56,0xe8,0x55,0x31,0x03,0x00,0x47,0x3b,0x7d,0x08,0x59,0x59,0x7c,0xe8,0x5f,0x8b,0xc6,0x5e,0x5d,0xc3}))return false;
        if(!CodeIs(0x005e68b9u,std::array<uint8_t,49>{0x55,0x8b,0xec,0x56,0x8b,0xf1,0x57,0x8b,0x7d,0x08,0x8d,0x46,0x08,0x50,0x57,0xe8,0x8c,0x9b,0xf9,0xff,0x59,0x59,0x8b,0x0e,0x57,0xe8,0xbb,0x40,0xff,0xff,0x8b,0x07,0x6a,0x04,0x8d,0x4d,0x08,0x51,0x8b,0xcf,0xff,0x50,0x0c,0x5f,0x5e,0x5d,0xc2,0x04,0x00}))return false;
        if(!CodeIs(0x005e67eau,std::array<uint8_t,116>{0x55,0x8b,0xec,0x53,0x56,0x8b,0x75,0x0c,0x57,0x8b,0x7d,0x08,0x8d,0x46,0x0c,0x50,0x8d,0x46,0x34,0x50,0x8d,0x46,0x1c,0x50,0x8d,0x46,0x18,0x50,0x57,0xe8,0x4d,0x9c,0xf9,0xff,0x59,0x59,0x50,0xe8,0x1c,0x00,0x02,0x00,0x59,0x59,0x50,0xe8,0xaf,0x69,0xfc,0xff,0x59,0x59,0x50,0xe8,0x62,0x7a,0xff,0xff,0x8b,0x07,0x59,0x59,0x6a,0x04,0x8d,0x4d,0x0c,0x51,0x8b,0xcf,0xff,0x50,0x0c,0x33,0xdb,0x53,0xff,0x75,0x0c,0x8b,0xce,0xe8,0xa5,0xc7,0xfc,0xff,0x39,0x5d,0x0c,0x7e,0x16,0x57,0x53,0x8b,0xce,0xe8,0x2e,0x6e,0xff,0xff,0x8b,0xc8,0xe8,0x64,0x00,0x00,0x00,0x43,0x3b,0x5d,0x0c,0x7c,0xea,0x8b,0xc7,0x5f}))return false;
        if(!CodeIs(0x005e60ceu,std::array<uint8_t,27>{0x8b,0x01,0xa8,0x01,0x74,0x07,0x83,0xe0,0xfe,0x8b,0xc8,0xeb,0x02,0x8b,0x08,0x8b,0x44,0x24,0x04,0x6b,0xc0,0x38,0x03,0xc1,0xc2,0x04,0x00}))return false;
        if(!CodeIs(0x005dd67cu,std::array<uint8_t,25>{0x8b,0x01,0xa8,0x01,0x74,0x07,0x83,0xe0,0xfe,0x8b,0xc8,0xeb,0x02,0x8b,0x08,0x8b,0x44,0x24,0x04,0x6b,0xc0,0x0c,0x03,0xc1,0xc2}))return false;
        if(!CodeIs(0x00604530u,std::array<uint8_t,26>{0x8b,0x01,0x8b,0xd0,0x83,0xe2,0x02,0x74,0x04,0x8b,0xc8,0xeb,0x0d,0xa8,0x01,0x74,0x07,0x8b,0xc8,0x83,0xe1,0xfe,0xeb,0x02,0x8b,0x08}))return false;
        uint32_t loader=0,dtor=0;
        if(!Read(0x007fd094u,&loader,4)||loader!=0x005b3706u||
           !Read(0x007fd090u,&dtor,4)||dtor!=0x005b34cfu)return false;
        std::vector<uint8_t> b;std::array<uint8_t,32> sha{};
        if(category>=11){
            // Each private destruction generation has its own bank. Never
            // fall back to an earlier table or require legacy WIR1.
            AuthoredMaterialCatalog authored;
            OriginalMeshCrosswalk table;
            if(!ReadPrivate(sm3Root/L"HSM3WIR2.bin",AuthoredMaterialBankBytes,b)||!Digest(b,sha)||
               Hex(sha)!=AuthoredMaterialBankSha||!authored.Parse(b)||
               !ReadPrivate(sm3Root/(category==17?L"HSM3OW10.bin":category==16?L"HSM3OWN9.bin":category==15?L"HSM3OWN8.bin":category==14?L"HSM3OWN7.bin":category==13?L"HSM3OWN6.bin":category==12?L"HSM3OWN5.bin":L"HSM3OWN4.bin"),
                    category==17?Destruction338MeshCrosswalkBytes:category==16?Destruction336MeshCrosswalkBytes:category==15?Destruction334MeshCrosswalkBytes:category==14?Destruction326MeshCrosswalkBytes:category==13?Destruction273MeshCrosswalkBytes:category==12?Destruction258MeshCrosswalkBytes:StagePairMeshCrosswalkBytes,b)||!Digest(b,sha)||
               Hex(sha)!=(category==17?Destruction338MeshCrosswalkSha:category==16?Destruction336MeshCrosswalkSha:category==15?Destruction334MeshCrosswalkSha:category==14?Destruction326MeshCrosswalkSha:category==13?Destruction273MeshCrosswalkSha:category==12?Destruction258MeshCrosswalkSha:StagePairMeshCrosswalkSha)||
               !table.ParseBank(b,authored,category==17?10:category==16?9:category==15?8:category==14?7:category==13?6:category==12?5:4))return false;
            meshCrosswalk=std::move(table);
            rigidMaterials=std::move(authored);
            rigidMaterialsReady=true;
        }else{
            WorldMaterialCatalog materials;
            if(!ReadPrivate(sm3Root/L"HSM3WIR1.bin",238892,b)||!Digest(b,sha)||
               Hex(sha)!=L"0a6e9d2c4f125402abd47450a83ae843c5d0735554e7d4dc6cdc76c93454ea56"||!materials.Parse(b))return false;
            OriginalSurfaceCrosswalk table;
            if(!ReadPrivate(sm3Root/L"HSM3OWN1.bin",1420,b)||!Digest(b,sha)||
               Hex(sha)!=L"bacbe040efe19332e2cb30100911b4bc3ae4491577c393270a58596e095d0410"||!table.Parse(b,materials))return false;
            crosswalk=std::move(table);
            // Supplemental source-mesh candidates are independent of the legacy
            // surface table and are only admitted against the exact authored bank.
            // Category 9/10 retain all Category 8 model bytes and offsets.
            AuthoredMaterialCatalog authored;
            OriginalMeshCrosswalk meshTable;
            if(ReadPrivate(sm3Root/L"HSM3WIR2.bin",AuthoredMaterialBankBytes,b)&&Digest(b,sha)&&
               Hex(sha)==AuthoredMaterialBankSha&&authored.Parse(b)){
                // The expanded table was built against the exact rigid-model
                // payload already authenticated by Category 10, never 8/9.
                bool loaded=category==10&&
                    ReadPrivate(sm3Root/L"HSM3OWN3.bin",ExpandedMeshCrosswalkBytes,b)&&Digest(b,sha)&&
                    Hex(sha)==ExpandedMeshCrosswalkSha&&meshTable.ParseBank(b,authored,3);
                if(!loaded)
                    loaded=ReadPrivate(sm3Root/L"HSM3OWN2.bin",OriginalMeshCrosswalkBytes,b)&&Digest(b,sha)&&
                        Hex(sha)==OriginalMeshCrosswalkSha&&meshTable.ParseBank(b,authored);
                if(loaded) {
                    meshCrosswalk=std::move(meshTable);
                    rigidMaterials=std::move(authored);
                    rigidMaterialsReady=true;
                }
            }
        }
        if(!ReplaceSlot(0x007fd090u,reinterpret_cast<void*>(uintptr_t(dtor)),reinterpret_cast<void*>(&Destroy)))return false;
        if(!ReplaceSlot(0x007fd094u,reinterpret_cast<void*>(uintptr_t(loader)),reinterpret_cast<void*>(&Load)))return false;
        // The optional PC route reader is tied to the two complete original
        // run-consumer functions, not just a matching effect object layout.
        std::array<uint8_t,565> bindCode{};std::array<uint8_t,202> samplerCode{};
        pcRoutesVerified=Read(0x005a3e05u,bindCode.data(),bindCode.size())&&Digest(bindCode,sha)&&
            Hex(sha)==L"e986f4dba2039a3be5cda76b4483de4570ab7b49b005a718250eeaf055dc28ff"&&
            Read(0x005a3d3bu,samplerCode.data(),samplerCode.size())&&Digest(samplerCode,sha)&&
            Hex(sha)==L"cbfddd1ecbd328be50f1c292cb3d1e4bdc106d0c128c4e221cccee206ad22e8e";
        // Optional palette observation: authenticate the original mesh loader,
        // matrix setters, allocation and exact source geometry metadata.
        // Missing optional data must not disable existing owner observation.
        pcBoneCodeVerified=false;
        try {
            auto code=[&](uint32_t va,size_t n,std::wstring_view pin){
                std::vector<uint8_t> bytes(n);
                return Read(va,bytes.data(),bytes.size())&&Digest(bytes,sha)&&Hex(sha)==pin;
            };
            pcBoneCodeVerified=pcRoutesVerified&&
                code(0x005da992u,0xa8,L"57263cfebea3a7b2281179d3ec4b2bc3eaa1621333d09bc2c71df13a2728666e")&&
                code(0x005c01c9u,0xa2,L"1ec754c3c0ca0d21283c6a2ad13a2a261309b6538cb6995ccd4be2cd22c38735")&&
                code(0x005a35b8u,0x41,L"373d3e0018f4c70fde1207eebdf61cfd02240f9896fac806e82bea344ea0e45e")&&
                code(0x005a3301u,0x67,L"0978c1df2cdfc2bcd274a33c87fbe06b24c285227774c8242497c4c419b451cc")&&
                code(0x005c5f90u,0x18,L"058790d66c29860de40e547296191f1a87a2d259225a2584768ce59348c11406")&&
                ReadPrivate(sm3Root/L"HSM3GIX1.bin",GeometryCatalogBytes,b)&&Digest(b,sha)&&
                Hex(sha)==GeometryCatalogSha&&boneGeometry.Parse(b,GeometryBankBytes);
        }catch(...){pcBoneCodeVerified=false;}
        if(requestRigidGeometry) {
            const bool opened=rigidMaterialsReady&&pcRoutesVerified&&
                !crosswalk.Rows().empty()&&!meshCrosswalk.Rows().empty()&&
                rigidArchive.Open(sm3Root,rigidMaterials);
            if(opened) {
                rigidGeometryReady.store(true,std::memory_order_release);
                OutputDebugStringA("[HulkPC] experimental rigid geometry archive authenticated; replacement remains opt-in\n");
            } else {
                rigidGeometryReady.store(false,std::memory_order_release);
                OutputDebugStringA("[HulkPC] rigid geometry archive unavailable; original PC Draw retained\n");
            }
        }
        active.store(true,std::memory_order_release);return true;
    }catch(...){Disable();return false;}
}
enum class RigidGeometryDrawResult : uint8_t { NotHandled, Drawn, Fatal };

inline bool ReadCurrentVertexShader(IDirect3DDevice9* device,
    std::vector<DWORD>& words,std::array<uint8_t,32>& digest) {
    IDirect3DVertexShader9* shader=nullptr;
    const HRESULT getHr=device->GetVertexShader(&shader);
    if(FAILED(getHr)||!shader) {
        if(shader)shader->Release();
        return false;
    }
    UINT bytes=0;
    HRESULT hr=shader->GetFunction(nullptr,&bytes);
    if(FAILED(hr)||bytes<12u||bytes>524288u||(bytes&3u)) {
        shader->Release();
        return false;
    }
    try { words.resize(bytes/sizeof(DWORD)); }
    catch(...) { shader->Release();throw; }
    UINT written=bytes;
    hr=shader->GetFunction(words.data(),&written);
    shader->Release();
    if(FAILED(hr)||written!=bytes)return false;
    return Digest(std::span<const uint8_t>(
        reinterpret_cast<const uint8_t*>(words.data()),written),digest);
}

struct RigidGeometryStateBlock {
    IDirect3DStateBlock9* block{};
    bool captured=false;
    ~RigidGeometryStateBlock() {
        if(block) {
            if(captured)(void)block->Apply();
            block->Release();
        }
    }
    bool Begin(IDirect3DDevice9* device) noexcept {
        if(FAILED(device->CreateStateBlock(D3DSBT_ALL,&block))||!block)return false;
        if(FAILED(block->Capture()))return false;
        captured=true;
        return true;
    }
    HRESULT Restore() noexcept {
        if(!block||!captured)return E_FAIL;
        const HRESULT hr=block->Apply();
        block->Release();
        block=nullptr;
        captured=false;
        return hr;
    }
};

inline RigidGeometryDrawResult TryDrawRigidGeometry(
    const OriginalDrawContext& ctx,const RigidIndexedDrawContract& drawContract,
    IDirect3DDevice9* device,HRESULT& result) noexcept {
    if(!AllowsRigidIndexedDraw(drawContract))
        return RigidGeometryDrawResult::NotHandled;
    const uint32_t triangles=drawContract.triangle_count;
    const uint32_t vertices=drawContract.vertex_count;
    if(!active.load(std::memory_order_acquire)||
       !rigidGeometryReady.load(std::memory_order_acquire)||!device)
        return RigidGeometryDrawResult::NotHandled;
    try {
        std::lock_guard lock(mutex);
        if(!active.load(std::memory_order_acquire)||
           !rigidGeometryReady.load(std::memory_order_acquire))
            return RigidGeometryDrawResult::NotHandled;
        const auto found=byMesh.find(ctx.mesh);
        if(found==byMesh.end()||found->second.size()!=1u)
            return RigidGeometryDrawResult::NotHandled;
        const OriginalModelMeshOwner& row=found->second.front();
        if(row.triangles!=triangles||row.vertices!=vertices||
           row.materialObject!=ctx.item)
            return RigidGeometryDrawResult::NotHandled;
        const auto* surface=crosswalk.Find(row,ctx.item);
        const auto* mesh=meshCrosswalk.Find(row,ctx.item);
        if(!surface||!mesh)return RigidGeometryDrawResult::NotHandled;
        if(surface->model!=mesh->model||surface->model!=row.modelId||
           surface->pcOrdinal!=mesh->pcOrdinal||surface->pcOrdinal!=row.surfaceOrdinal||
           surface->xboxOrdinal!=mesh->xboxOrdinal||
           surface->nameHash!=mesh->nameHash||surface->nameHash!=row.surfaceNameHash||
           surface->pcKey!=mesh->pcKey||surface->xboxKey!=mesh->xboxKey||
           surface->pcClass!=mesh->pcClass||surface->xboxClass!=mesh->xboxClass||
           mesh->pcGroup!=row.group||mesh->pcMesh!=row.meshOrdinal||
           mesh->vertices!=vertices||mesh->triangles!=triangles)
            return RigidGeometryDrawResult::NotHandled;
        auto read=&Read;
        OriginalModelReader reader(read);
        if(!reader.Verify(row)||!HasEmptyOriginalMeshPalette(read,ctx.mesh))
            return RigidGeometryDrawResult::NotHandled;
        const uint32_t deviceAddress=static_cast<uint32_t>(
            reinterpret_cast<uintptr_t>(device));
        uint32_t effect=0,wrapper=0;
        OriginalFactoryWitness factory{};
        if(!ReadOriginalFactoryWitness(read,ctx.item,ctx.shader,mesh->pcClass,factory)||
           factory.factory!=ctx.shader||factory.classId!=mesh->pcClass||
           !OriginalDrawMaterial(read,ctx,deviceAddress,triangles,effect,wrapper)||
           factory.effect!=effect)
            return RigidGeometryDrawResult::NotHandled;
        const auto hash=[](std::span<const uint8_t> bytes) {
            std::array<uint8_t,32> sha{};
            if(!Digest(bytes,sha))return std::string{};
            const auto wide=Hex(sha);
            return std::string(wide.begin(),wide.end());
        };
        OriginalPcMaterialSnapshot material{};
        OriginalPcRoutes routes{};
        if(!ReadOriginalPcMaterial(read,hash,effect,wrapper,material)||
           material.effect!=effect||material.wrapper!=wrapper||
           !ReadOriginalPcRoutes(read,effect,routes)||
           routes.effect!=effect||routes.ordinal!=material.ordinal||
           routes.passes==0||routes.rows.empty()||!reader.Verify(row))
            return RigidGeometryDrawResult::NotHandled;
        const auto* authored=rigidMaterials.Find(mesh->model,mesh->xboxOrdinal);
        if(!authored||authored->classId!=mesh->xboxClass||
           authored->key!=mesh->xboxKey)
            return RigidGeometryDrawResult::NotHandled;

        std::vector<DWORD> shaderWords;
        std::array<uint8_t,32> shaderDigest{};
        if(!ReadCurrentVertexShader(device,shaderWords,shaderDigest))
            return RigidGeometryDrawResult::NotHandled;
        uint32_t evidence=RigidTriangleList|RigidZeroBaseAndMin|
            RigidUniqueLiveOwner|RigidOwnerStillValid|RigidPcSurfaceCrosswalk|
            RigidPcMeshCrosswalk|RigidCrosswalksAgree|RigidFactoryWitness|
            RigidPcMaterialSnapshot|RigidPcRouteSnapshot|RigidOriginalPcMeshHasNoBones;

        RigidGeometryCacheEntry* selected=nullptr;
        RigidGeometryCacheEntry* replacement=nullptr;
        for(auto& entry:rigidGeometryCache) {
            if(entry.valid&&entry.device==device&&entry.pair==*mesh&&
               entry.vertexShader==shaderDigest) {
                selected=&entry;
                break;
            }
            if(!entry.valid) {
                if(!replacement)replacement=&entry;
            } else if(!replacement||(replacement->valid&&entry.lastUse<replacement->lastUse)) {
                replacement=&entry;
            }
        }
        if(!selected) {
            if(!replacement)return RigidGeometryDrawResult::NotHandled;
            replacement->valid=false;
            replacement->device=nullptr;
            replacement->geometry.Clear();
            GeometryIdentity identity{};
            const HRESULT upload=rigidArchive.UploadRigid(device,*mesh,rigidMaterials,
                shaderWords,false,replacement->geometry,identity);
            if(FAILED(upload)) {
                replacement->geometry.Clear();
                return RigidGeometryDrawResult::NotHandled;
            }
            // UploadRigid rejects every palette-backed record, validates its
            // exact source class/key/topology and proves a compatible
            // declaration from the live original PC vertex shader.
            evidence|=RigidXboxRecordIsRigid|RigidPcVertexInputMatches;
            if(!AllowsRigidGeometryReplacement(evidence)) {
                replacement->geometry.Clear();
                return RigidGeometryDrawResult::NotHandled;
            }
            replacement->device=device;
            replacement->pair=*mesh;
            replacement->identity=identity;
            replacement->vertexShader=shaderDigest;
            replacement->valid=true;
            selected=replacement;
        } else {
            evidence|=RigidXboxRecordIsRigid|RigidPcVertexInputMatches;
            if(!AllowsRigidGeometryReplacement(evidence))
                return RigidGeometryDrawResult::NotHandled;
        }

        // Revalidate the native PC palette immediately before touching the
        // D3D9 draw. A skinned PC mesh must never enter the rigid substitute.
        if(!reader.Verify(row)||!HasEmptyOriginalMeshPalette(read,ctx.mesh))
            return RigidGeometryDrawResult::NotHandled;
        RigidGeometryStateBlock state;
        if(!state.Begin(device))return RigidGeometryDrawResult::NotHandled;
        if(!reader.Verify(row)||!HasEmptyOriginalMeshPalette(read,ctx.mesh)) {
            const HRESULT restore=state.Restore();
            if(FAILED(restore)) {
                rigidGeometryReady.store(false,std::memory_order_release);
                ClearRigidGeometryCacheLocked();
                result=restore;
                return RigidGeometryDrawResult::Fatal;
            }
            return RigidGeometryDrawResult::NotHandled;
        }
        HRESULT drawHr=E_FAIL;
        try { drawHr=selected->geometry.Draw(device,selected->identity); }
        catch(...) { drawHr=E_FAIL; }
        const HRESULT restoreHr=state.Restore();
        if(FAILED(restoreHr)) {
            rigidGeometryReady.store(false,std::memory_order_release);
            ClearRigidGeometryCacheLocked();
            result=restoreHr;
            return RigidGeometryDrawResult::Fatal;
        }
        if(FAILED(drawHr))return RigidGeometryDrawResult::NotHandled;
        selected->lastUse=++rigidGeometryUseClock;
        if(!selected->reported) {
            char message[256]{};
            std::snprintf(message,sizeof(message),
                "[HulkPC] rigid Xbox geometry substituted model=%08x PC=%u/%u Xbox=%u/%u vertices=%u triangles=%u; original PC shaders/material retained\n",
                mesh->model,mesh->pcGroup,mesh->pcMesh,mesh->xboxGroup,mesh->xboxMesh,
                vertices,triangles);
            OutputDebugStringA(message);
            selected->reported=true;
        }
        result=S_OK;
        return RigidGeometryDrawResult::Drawn;
    } catch(...) {
        return RigidGeometryDrawResult::NotHandled;
    }
}

// Read-only live observation from the already authenticated one-use draw
// context. No render substitution: source pass, geometry and dynamic light
// blocks are not interchangeable yet. Pointer and count revalidation rejects
// stale/reused objects and multiple possible model owners.
inline void Observe(const OriginalDrawContext& ctx,uint32_t triangles,IDirect3DDevice9* dev=nullptr)noexcept {
    if(!active.load(std::memory_order_acquire))return;
    try {
        std::lock_guard lock(mutex);
        const auto i=byMesh.find(ctx.mesh);
        if(i==byMesh.end()||i->second.size()!=1)return;
        const auto& row=i->second.front();
        if(row.triangles!=triangles)return;
        const auto* p=crosswalk.Find(row,ctx.item);
        const auto* mesh=meshCrosswalk.Find(row,ctx.item);
        if(!p&&!mesh)return;
        auto read=&Read;OriginalModelReader reader(read);
        if(!reader.Verify(row))return;
        if(mesh){
            // All six native class IDs in OWN2/3/4 have the original
            // generic factory path. Reject a fallback or different shader
            // class even when geometry and surface name happen to match.
            OriginalFactoryWitness witness;
            if(!ReadOriginalFactoryWitness(read,ctx.item,ctx.shader,mesh->pcClass,witness)||
               (p&&p->pcClass!=mesh->pcClass))return;
            const uint64_t meshKey=(uint64_t(mesh->model)<<32)|(uint64_t(mesh->pcGroup)<<16)|mesh->pcMesh;
            if(reportedMeshes.insert(meshKey).second){
                char message[256]{};
                std::snprintf(message,sizeof(message),
                    "[HulkPC] SM3 mesh owner model=%08x PC=%u/%u Xbox=%u/%u source_surface=%u source_key=%08x (no replacement)\n",
                    mesh->model,mesh->pcGroup,mesh->pcMesh,mesh->xboxGroup,mesh->xboxMesh,mesh->xboxOrdinal,mesh->xboxKey);
                OutputDebugStringA(message);
            }
        }
        // Observe only the exact current PC bone upload. The independent
        // USA palette establishes index order, not animation equivalence.
        // No shader substitution or previous-frame matrix synthesis.
        if(dev&&mesh&&pcBoneCodeVerified&&reportedBoneDraws.size()<200000){
            const auto* geo=boneGeometry.Find(mesh->model,mesh->xboxGroup,mesh->xboxMesh);
            if(geo&&geo->paletteCount&&geo->paletteCount<=BoneMatrixCapacity&&
               geo->surface==mesh->xboxOrdinal&&geo->classId==mesh->xboxClass&&
               geo->vertices==mesh->vertices&&geo->indices==mesh->triangles*3u){
                uint32_t effect=0,wrapper=0;
                const uint32_t device=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(dev));
                if(OriginalDrawMaterial(read,ctx,device,triangles,effect,wrapper)&&effect<=0xfffffd33u){
                    uint32_t ordinal=0;
                    if(Read(effect+0x2c8,&ordinal,4)&&ordinal==2){
                        const auto boneKey=std::tuple{mesh->model,mesh->pcGroup,mesh->pcMesh,effect,ordinal};
                        if(!reportedBoneDraws.contains(boneKey)){
                            const auto hash=[](std::span<const uint8_t> bytes){
                                std::array<uint8_t,32> sha{};
                                if(!Digest(bytes,sha))return std::string{};
                                const auto w=Hex(sha);return std::string(w.begin(),w.end());
                            };
                            auto readGpu=[&](unsigned reg,std::span<BoneSlot> target){
                                if(reg!=21u||target.size()!=BoneArraySlots)return false;
                                std::array<float,BoneArraySlots*4> words{};
                                if(FAILED(dev->GetVertexShaderConstantF(reg,words.data(),static_cast<UINT>(target.size()))))return false;
                                std::memcpy(target.data(),words.data(),target.size_bytes());return true;
                            };
                            OriginalMeshPalette palette,afterPalette;
                            OriginalPcMaterialSnapshot material,afterMaterial;
                            OriginalPcRoutes routes,afterRoutes;
                            OriginalBoneDrawWitness first,second;
                            IDirect3DVertexShader9* rawShader=nullptr;
                            const auto hr=dev->GetVertexShader(&rawShader);
                            ComPtr<IDirect3DVertexShader9> shader(rawShader);
                            // The five original pass-2 PC effects share this exact MainVS.
                            constexpr std::string_view boneVS="074bb1340d58b6d638105acb480decdb685574dcd0327d6d20f12250f8585d02";
                            if(SUCCEEDED(hr)&&shader&&
                               ReadOriginalMeshPalette(read,ctx.mesh,palette)&&
                               MatchesOriginalPalette(palette,std::span<const uint16_t>(geo->palette).first(geo->paletteCount))&&
                               ReadOriginalPcMaterial(read,hash,effect,wrapper,material)&&
                               ReadOriginalPcRoutes(read,effect,routes)&&
                               WitnessOriginalBoneDraw(material,routes,palette.count,readGpu,first)&&
                               MatchesOriginalShader(shader.get(),boneVS)&&
                               ReadOriginalMeshPalette(read,ctx.mesh,afterPalette)&&afterPalette==palette&&
                               ReadOriginalPcMaterial(read,hash,effect,wrapper,afterMaterial)&&afterMaterial==material&&
                               ReadOriginalPcRoutes(read,effect,afterRoutes)&&afterRoutes==routes&&
                               WitnessOriginalBoneDraw(afterMaterial,afterRoutes,afterPalette.count,readGpu,second)&&
                               first==second&&reader.Verify(row)){
                                uint32_t againEffect=0,againWrapper=0;
                                IDirect3DVertexShader9* afterShaderRaw=nullptr;
                                const auto afterHr=dev->GetVertexShader(&afterShaderRaw);
                                ComPtr<IDirect3DVertexShader9> afterShader(afterShaderRaw);
                                if(SUCCEEDED(afterHr)&&afterShader.get()==shader.get()&&
                                   OriginalDrawMaterial(read,ctx,device,triangles,againEffect,againWrapper)&&
                                   againEffect==effect&&againWrapper==wrapper&&reportedBoneDraws.insert(boneKey).second){
                                    for(unsigned j=0;j<first.count;++j)for(unsigned k=0;k<4;++k){
                                        const auto& v=first.matrices[j][k];char message[256]{};
                                        std::snprintf(message,sizeof(message),
                                            "[HulkPC] SM3 PC bone upload model=%08x group=%u mesh=%u pass=%u palette=%u bone=%u row=%u bits=%08x,%08x,%08x,%08x (PC only)\n",
                                            mesh->model,mesh->pcGroup,mesh->pcMesh,ordinal,j,
                                            unsigned(palette.bones[j]),k,v[0],v[1],v[2],v[3]);
                                        OutputDebugStringA(message);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        // A verified mesh owner is sufficient for a PC-only lighting
        // observation, even if the older 39-surface crosswalk has no row.
        const uint32_t model=p?p->model:mesh->model;
        const uint32_t pcOrdinal=p?p->pcOrdinal:mesh->pcOrdinal;
        const uint64_t key=(uint64_t(model)<<32)|pcOrdinal;
        if(p&&reported.insert(key).second){
            char message[256]{};
            std::snprintf(message,sizeof(message),
                "[HulkPC] SM3 live owner candidate model=%08x pc_surface=%u xbox_surface=%u xbox_key=%08x (no replacement)\n",
                p->model,p->pcOrdinal,p->xboxOrdinal,p->xboxKey);
            OutputDebugStringA(message);
        }
        // Capture the selected PC route only for a verified original owner.
        // Report source slots/physical PC registers, not Xbox equivalents.
        if(pcRoutesVerified&&reportedRoutes.size()<200000&&ctx.shader>=0x10000u&&ctx.shader<=0xffffffcbu){
            uint32_t effect=0,ordinal=0;
            if(Read(ctx.shader+0x30,&effect,4)&&effect>=0x10000u&&effect<=0xfffffd33u&&
               Read(effect+0x2c8,&ordinal,4)){
                const auto routeKey=std::tuple{model,pcOrdinal,ordinal};
                if(!reportedRoutes.contains(routeKey)){
                    OriginalPcRoutes routes;
                    if(ReadOriginalPcRoutes(read,effect,routes)&&routes.ordinal==ordinal&&
                       reportedRoutes.insert(routeKey).second){
                        for(const auto& route:routes.rows){
                            char message[256]{};
                            std::snprintf(message,sizeof(message),
                                "[HulkPC] SM3 PC route model=%08x surface=%u pass=%u stage=%u kind=%u group=%u slot=%u register=%u count=%u (PC only)\n",
                                model,pcOrdinal,ordinal,route.stage,route.kind,route.group,route.slot,route.reg,route.count);
                            OutputDebugStringA(message);
                        }
                    }
                }
            }
        }
        // Recover the actual original group-1 parameter names and values
        // for this verified owner. Only float runs are emitted; raw texture
        // objects and boolean words are not interpreted as numeric vectors.
        if(pcRoutesVerified&&reportedMaterials.size()<200000){
            uint32_t device=0,effect=0,wrapper=0;
            if(Read(ctx.renderer,&device,4)&&OriginalDrawMaterial(read,ctx,device,triangles,effect,wrapper)){
                uint32_t ordinal=0;
                if(effect<=0xfffffd33u&&Read(effect+0x2c8,&ordinal,4)){
                    const auto materialKey=std::tuple{model,pcOrdinal,ordinal};
                    if(!reportedMaterials.contains(materialKey)){
                        auto hash=[](std::span<const uint8_t> bytes){
                            std::array<uint8_t,32> sha{};
                            if(!Digest(bytes,sha))return std::string{};
                            const auto w=Hex(sha);return std::string(w.begin(),w.end());
                        };
                        OriginalPcMaterialSnapshot material;OriginalPcRoutes routes;
                        if(ReadOriginalPcMaterial(read,hash,effect,wrapper,material)&&
                           ReadOriginalPcRoutes(read,effect,routes)&&material.ordinal==ordinal&&routes.ordinal==ordinal&&
                           reportedMaterials.insert(materialKey).second){
                            for(const auto& field:material.parameters){
                                const auto slot=field.Slot();
                                bool used=false;
                                for(const auto& route:routes.rows)
                                    if(route.group==1&&route.kind==0&&slot>=route.slot&&slot-route.slot<route.count){used=true;break;}
                                if(!used)continue;
                                const auto& v=material.slots[slot];char message[256]{};
                                std::snprintf(message,sizeof(message),
                                    "[HulkPC] SM3 PC material model=%08x surface=%u pass=%u name=%08x encoded=%08x bits=%08x,%08x,%08x,%08x (PC only)\n",
                                    model,pcOrdinal,ordinal,field.name,field.encoded,v[0],v[1],v[2],v[3]);
                                OutputDebugStringA(message);
                            }
                        }
                    }
                }
            }
        }
        // Verify the active group's physical VS/PS uploads, not merely its
        // CPU descriptor. A different effect/pass on the same mesh can use
        // a different route. Do not mark unwritten Xbox lanes as available.
        if(dev&&pcRoutesVerified&&ctx.lightBlock&&reportedLightDraws.size()<200000&&
           ctx.shader>=0x10000u&&ctx.shader<=0xffffffcbu){
            uint32_t effect=0,ordinal=0;
            if(Read(ctx.shader+0x30,&effect,4)&&effect>=0x10000u&&effect<=0xfffffd33u&&
               Read(effect+0x2c8,&ordinal,4)){
                const auto lightKey=std::tuple{model,pcOrdinal,effect,ordinal};
                if(!reportedLightDraws.contains(lightKey)){
                    OriginalPcLightSnapshot light,after;
                    OriginalPcRoutes routes,again;
                    auto getFloat=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& bits){
                        std::array<float,4> value{};
                        const HRESULT hr=stage==1?dev->GetVertexShaderConstantF(reg,value.data(),1):
                            dev->GetPixelShaderConstantF(reg,value.data(),1);
                        if(FAILED(hr))return false;
                        std::memcpy(bits.data(),value.data(),sizeof(bits));return true;
                    };
                    PcLightDrawWitness witness;
                    if(ReadOriginalPcLighting(read,ctx,light)&&light.effect==effect&&
                       ReadOriginalPcRoutes(read,effect,routes)&&routes.ordinal==ordinal&&
                       WitnessPcLightDraw(light,routes,getFloat,witness)&&
                       ReadOriginalPcLighting(read,ctx,after)&&after==light&&
                       ReadOriginalPcRoutes(read,effect,again)&&again==routes&&
                       reportedLightDraws.insert(lightKey).second){
                        for(const auto& route:routes.rows){
                            if(route.kind!=0||route.group!=2)continue;
                            for(unsigned j=0;j<route.count;++j){
                                const auto& v=light.slots[route.slot+j];char message[256]{};
                                std::snprintf(message,sizeof(message),
                                    "[HulkPC] SM3 PC light upload model=%08x surface=%u pass=%u stage=%u slot=%u register=%u bits=%08x,%08x,%08x,%08x (PC only)\n",
                                    model,pcOrdinal,routes.ordinal,route.stage,route.slot+j,route.reg+j,v[0],v[1],v[2],v[3]);
                                OutputDebugStringA(message);
                            }
                        }
                    }
                }
            }
        }
        // Keep the light capture independently retryable: the first draw of
        // a surface may have no group-2 upload. Log actual PC vector bits
        // once per verified owner, never bind them to an Xbox light slot.
        if(reportedLights.find(key)==reportedLights.end()){
            OriginalPcLightSnapshot light;
            if(ReadOriginalPcLighting(read,ctx,light)&&reportedLights.insert(key).second){
                for(unsigned i=0;i<light.slots.size();++i){
                    const auto& v=light.slots[i];char message[256]{};
                    std::snprintf(message,sizeof(message),
                        "[HulkPC] SM3 PC light model=%08x surface=%u slot=%u bits=%08x,%08x,%08x,%08x (PC only)\n",
                        model,pcOrdinal,i,v[0],v[1],v[2],v[3]);
                    OutputDebugStringA(message);
                }
            }
        }
    }catch(...){Disable();}
}
#endif
} // namespace hulkpc::sm3::originalowner
