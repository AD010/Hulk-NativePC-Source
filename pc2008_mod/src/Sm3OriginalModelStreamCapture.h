#pragma once
#include "Sm3OriginalModelReadTrace.h"
#include "Sm3OriginalModelLifetime.h"
#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3NativeBank.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <mutex>

namespace hulkpc::sm3::originalstream {
#if defined(_MSC_VER) && defined(_M_IX86)
// Experimental, capture only. Original code and slots are authenticated
// before publication. Native calls run exactly once. The optional lifetime
// registry retains only verified records and invalidates witnessed owners
// before cleanup/reload. No ARC reread or replacement Draw is authorized.
inline std::atomic<bool> enabled{false};
inline std::once_flag once;
inline AliasOwnerCrosswalk owners;
inline std::atomic<bool> lifetimeEnabled{false};
inline std::mutex lifetimeMutex;
inline OriginalModelLifetime lifetime;
inline OriginalTechniqueCatalog techniques;
inline std::atomic<bool> techniqueEnabled{false};
inline bool LifetimeEnabled()noexcept{return lifetimeEnabled.load(std::memory_order_acquire);}
inline thread_local OriginalModelReadTrace* current=nullptr;
using ReadFn=uint32_t(__thiscall*)(void*,void*,uint32_t);
using TellFn=uint32_t(__thiscall*)(void*);
using LoadFn=uint32_t(__thiscall*)(void*,void*,uint32_t);
inline bool Read(uint32_t a,void* dst,size_t n)noexcept{
    SIZE_T got=0;
    return a>=0x10000u&&n&&n-1<=0xffffffffu-a&&
        ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),dst,n,&got)!=FALSE&&got==n;
}
inline bool Word(uint32_t a,uint32_t off,uint32_t& value)noexcept{
    return off<=0xffffffffu-a&&Read(a+off,&value,sizeof(value));
}
struct FileRoute{uint32_t vtable,read,tell;};
inline constexpr FileRoute files[]={{0x8063c8u,0x61cc50u,0x61cd10u},
    {0x806418u,0x61ce40u,0x61cf00u},{0x804198u,0x5f14b1u,0x5f112du}};
inline bool Position(uint32_t file,uint32_t& pos)noexcept{
    uint32_t vt=0,rd=0,tell=0,string=0;
    if(!Word(file,0,vt))return false;
    for(const auto& f:files)if(vt==f.vtable){
        if(!Word(vt,4,rd)||rd!=f.read||!Word(vt,0x10,tell)||tell!=f.tell||
           !Word(vt,0x40,string)||string!=0x619580u)return false;
        pos=reinterpret_cast<TellFn>(uintptr_t(tell))(reinterpret_cast<void*>(uintptr_t(file)));
        return pos<=0x7fffffffu;
    }
    return false;
}
inline bool StreamFile(void* stream,uint32_t& file)noexcept{
    const auto a=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(stream));
    uint32_t vt=0;
    return Word(a,0,vt)&&vt==0x8059a8u&&Word(a,8,file)&&file>=0x10000u;
}
// Preserve the original call's thread error state across diagnostic I/O.
struct ErrorState {
    DWORD win32=GetLastError();
    int crt=errno;
    void Restore()const noexcept {errno=crt;SetLastError(win32);}
};
struct RestoreError {ErrorState state;~RestoreError(){state.Restore();}};
// The registry lock is shared by capture, draw observation and both
// invalidation paths. No native Draw is issued while it is held.
inline void ForgetModel(void* self)noexcept{
    if(!LifetimeEnabled())return;
    try{std::lock_guard lock(lifetimeMutex);lifetime.Forget(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self)));}
    catch(...){lifetimeEnabled.store(false,std::memory_order_release);}
}
using ReloadFn=uint32_t(__thiscall*)(void*,void*);
static uint32_t __fastcall Reload(void* self,void*,void* stream){
    const ErrorState entry;ForgetModel(self);entry.Restore();
    return reinterpret_cast<ReloadFn>(uintptr_t(0x005b3706u))(self,stream);
}
// Covers the allocator's direct destructor callback 005B349E as well
// as the scalar deleting destructor and secondary-base thunks.
using CleanupFn=void(__thiscall*)(void*);
static void __fastcall BeforeCleanup(void* self,void*){
    const ErrorState entry;ForgetModel(self);entry.Restore();
    reinterpret_cast<CleanupFn>(uintptr_t(0x005b3317u))(self);
}
inline void Remember(std::span<const uint8_t> record,std::span<const OriginalModelMeshOwner> rows)noexcept{
    if(!LifetimeEnabled())return;
    try{std::lock_guard lock(lifetimeMutex);
        if(LifetimeEnabled())lifetime.Register(owners,record,rows,[](auto b,auto& d){return Digest(b,d);});
    }catch(...){lifetimeEnabled.store(false,std::memory_order_release);}
}
// Only called from the authenticated original Draw scope, AFTER the D3D9
// descriptor/COM binding checks. Output is a value copy; no pointer escapes.
inline void Observe(uint32_t mesh,uint32_t item,uint32_t shader,uint32_t triangles,uint32_t vertices)noexcept{
    if(!LifetimeEnabled())return;
    const RestoreError error{};
    try{
        if(techniqueEnabled.load(std::memory_order_acquire)){
            OriginalTechniqueObservation result{};
            {
                // The native manager may already hold its lock while calling
                // a loader. Never wait for either lock on this path.
                std::unique_lock guard(lifetimeMutex,std::try_to_lock);
                if(!guard.owns_lock()||!LifetimeEnabled())return;
                uint32_t vt=0;
                if(!Word(0x877860u,0,vt)||vt!=0x7fb084u)return;
                static_assert(sizeof(CRITICAL_SECTION)==24);
                auto* critical=reinterpret_cast<CRITICAL_SECTION*>(uintptr_t(0x877864u));
                auto reader=&Read;
                if(!WithModelManagerSnapshot([&]{return TryEnterCriticalSection(critical)!=FALSE;},
                    [&]()noexcept{LeaveCriticalSection(critical);},[&]{
                    return Word(0x877860u,0,vt)&&vt==0x7fb084u&&
                        lifetime.ObserveTechnique(owners,techniques,reader,[](auto b,auto& d){return Digest(b,d);},
                            mesh,item,shader,triangles,vertices,result);
                    }))return;
            }
            // The native lock and registry mutex are released before logging
            // or the original draw. No reference count or render state change.
            char message[256]{};
            std::snprintf(message,sizeof(message),"[SM3] native=%08x source=%08x group=%u mesh=%u PC effect=%08x pass=%u label=%08x source effect=%08x role=%u (capture only; 4294967295=unmatched)\n",
                static_cast<unsigned>(result.source.native),static_cast<unsigned>(result.source.source),
                static_cast<unsigned>(result.source.group),static_cast<unsigned>(result.source.mesh),
                static_cast<unsigned>(result.pcEffect),static_cast<unsigned>(result.pcOrdinal),
                static_cast<unsigned>(result.nameCrc),static_cast<unsigned>(result.source.effect),static_cast<unsigned>(result.sourceOrdinal));
            OutputDebugStringA(message);return;
        }
        AliasOwnerMesh source{};
        {
            std::lock_guard lock(lifetimeMutex);
            if(!LifetimeEnabled())return;
            auto reader=&Read;
            if(!lifetime.Observe(owners,reader,[](auto b,auto& d){return Digest(b,d);},
                [](auto& r,uint32_t i,uint32_t s,uint32_t cls){OriginalFactoryWitness w{};return ReadOriginalFactoryWitness(r,i,s,cls,w);},
                mesh,item,shader,triangles,vertices,source))return;
        }
        char message[224]{};
        std::snprintf(message,sizeof(message),"[SM3] verified loaded draw owner native=%08x source=%08x group=%u mesh=%u material=%08x effect=%08x (capture only)\n",
            static_cast<unsigned>(source.native),static_cast<unsigned>(source.source),static_cast<unsigned>(source.group),
            static_cast<unsigned>(source.mesh),static_cast<unsigned>(source.sourceKey),static_cast<unsigned>(source.effect));
        OutputDebugStringA(message);
    }catch(...){lifetimeEnabled.store(false,std::memory_order_release);}
}

inline uint32_t ReadThrough(void* stream,void* dst,uint32_t requested,bool stringRead){
    auto* trace=current;
    const auto original=reinterpret_cast<ReadFn>(uintptr_t(stringRead?0x60fb10u:0x60fac0u));
    if(!trace||!trace->Valid())return original(stream,dst,requested);
    const ErrorState entry;
    uint32_t file=0,before=0;
    if(!StreamFile(stream,file))trace->Invalidate();
    else if(file!=trace->File()){entry.Restore();return original(stream,dst,requested);}
    else if(!Position(file,before))trace->Invalidate();
    entry.Restore();
    const uint32_t returned=original(stream,dst,requested);
    const RestoreError resultError{};
    if(trace->Valid()){
        uint32_t after=0,sameFile=0;
        if(!StreamFile(stream,sameFile)||sameFile!=file||!Position(file,after))trace->Invalidate();
        else trace->Observe(file,before,after,requested,returned,stringRead,dst!=nullptr,
            [&](std::span<uint8_t> target){return Read(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(dst)),target.data(),target.size());});
    }
    return returned;
}
static uint32_t __fastcall ReadBytes(void* self,void*,void* dst,uint32_t count){return ReadThrough(self,dst,count,false);}
static uint32_t __fastcall ReadString(void* self,void*,void* dst,uint32_t capacity){return ReadThrough(self,dst,capacity,true);}
// A sink is synchronous. Record bytes and model rows are borrowed only for
// the duration of the call; the resource manager has not published +8/+0C
// yet. Never retain a game pointer without a separate lifecycle witness.
using Sink=void(*)(std::span<const uint8_t>,std::span<const OriginalModelMeshOwner>)noexcept;
inline void Report(std::span<const uint8_t> record,std::span<const OriginalModelMeshOwner> rows)noexcept{
    if(rows.empty())return;
    char message[160]{};
    std::snprintf(message,sizeof(message),"[SM3] verified original model stream id=%08x model=%08x bytes=%u meshes=%u\n",
        static_cast<unsigned>(rows.front().modelId),static_cast<unsigned>(rows.front().model),
        static_cast<unsigned>(record.size()),static_cast<unsigned>(rows.size()));
    OutputDebugStringA(message);
}
inline Sink sink=&Report;
static uint32_t __fastcall Load(void* self,void*,void* raw,uint32_t length){
    const auto original=reinterpret_cast<LoadFn>(uintptr_t(0x583328u));
    if(current){current->Invalidate();return original(self,raw,length);}
    if(!enabled.load(std::memory_order_acquire)||reinterpret_cast<uintptr_t>(self)!=0x877860u)
        return original(self,raw,length);
    const auto file=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(raw));
    const ErrorState entry;
    uint32_t begin=0;
    OriginalModelReadTrace trace;
    if(!Position(file,begin)||!trace.Begin(file,begin,length)){entry.Restore();return original(self,raw,length);}
    uint32_t model=0;
    {
        current=&trace;
        struct Reset{~Reset(){current=nullptr;}} reset;
        entry.Restore();
        model=original(self,raw,length);
    }
    const RestoreError resultError{};
    try{
        uint32_t final=0;
        if(!model||!trace.Valid()||!Position(file,final))return model;
        const AliasOwnerModel* matched=nullptr;
        auto loaded=trace.Finish(file,final,[&](uint32_t id){matched=owners.Model(id);return matched;},
            [](std::span<const uint8_t> b,std::array<uint8_t,32>& h){return Digest(b,h);});
        if(loaded.empty()||!matched)return model;
        auto reader=&Read;
        OriginalModelReader<decltype(reader)> inspect(reader);
        std::vector<OriginalModelMeshOwner> rows;
        if(!inspect.Capture(model,rows)||rows.size()!=matched->count)return model;
        for(const auto& row:rows)if(row.modelId!=matched->native||!owners.Find(row,row.materialObject)||!inspect.Verify(row))return model;
        Remember(loaded,rows);
        sink(loaded,rows);
    }catch(...){/* Diagnostic failures never change the original return. */}
    return model;
}
inline bool ReplaceSlot(uint32_t addr,uint32_t expected,void* replacement)noexcept{
    auto slot=reinterpret_cast<void* volatile*>(uintptr_t(addr));DWORD protection=0;
    if(!VirtualProtect(const_cast<void**>(slot),sizeof(void*),PAGE_READWRITE,&protection))return false;
    const bool changed=InterlockedCompareExchangePointer(slot,replacement,reinterpret_cast<void*>(uintptr_t(expected)))==reinterpret_cast<void*>(uintptr_t(expected));
    DWORD ignored=0;return VirtualProtect(const_cast<void**>(slot),sizeof(void*),protection,&ignored)!=FALSE&&changed;
}
inline bool CodeMatches(uint32_t address,size_t count,const wchar_t* expected){
    std::array<uint8_t,512> bytes{};std::array<uint8_t,32> hash{};
    return count<=bytes.size()&&Read(address,bytes.data(),count)&&Digest(std::span<const uint8_t>(bytes).first(count),hash)&&Hex(hash)==expected;
}
// These are the original manager lock constructor, acquire/release,
// reference-count paths, and the native effect header/technique readers.
// Verify code and actual imported API identities, not merely offsets.
inline bool VerifyTechniqueCaptureCode(){
    struct Pin{uint32_t va;size_t n;const wchar_t* hash;};
    constexpr Pin pins[]={
        {0x5a384b,107,L"ca0c3e086f4096140a700b7eea757e38e55f1b9f3a46a9691e97472afb5d5aa7"},
        {0x5a361c,128,L"5d8c972d871dc0bb71fa4fed385a4af8500478e2ff162d35435005c284c18ef1"},
        {0x5a3b93,60,L"1ccf7a6832c0a32baca824ead58fe1785ae71755f10118c9fe51329f74dd944c"},
        {0x5a3bcf,275,L"9c18e23dc10785e41cbf436640a31ad3e0cb17cc25ab2a62d3cdf0d40c2548dd"},
        {0x5a48ef,262,L"9056c2951ee13bc04583989bf9e34326c1381c88a5c26707cef945ac90fd2d81"},
        {0x5a428a,45,L"bdbc55798aa44f84a21b87eac1ede3a03609d5db48afd3cd2d3307f2321ce2c3"},
        {0x5a4e23,32,L"e2701272f3afda348f51643292ecd1abb9d8fc7230d389eaba143e67ac6bab70"},
        {0x5fc630,21,L"58c3c3e74afcfb82fb895c2bc44b609e15435fe4dbf29b02f18aecc2821b156e"},
        {0x5834bb,17,L"10bd28471f21fcdbebcf2af29d739eef318c781e2b9d2a5ba98cb1cb32115d42"},
        {0x610360,14,L"c68bb02ea2b9e9e2059c361204befec7ef1c02542068fedefeccade485c5319f"},
        {0x610370,8,L"c1c2e1471ee0a8ad8fa848fcefd0dba31ef1fb1c8bcc657636a539be067c47c4"},
        {0x610380,12,L"726f7240db28951c6e3b289390c64f7c735669fa6c25d32f7d7babd26856e56d"},
        {0x610390,10,L"078bfd2aa30ccbebf024b45845e1e32a085638f03148b84d25fdea57662c2b12"},
        {0x5832cd,33,L"4f464e2875f6570fef2dfc610e34dd504915e853e923826f5da7083f9a0696cc"},
        {0x58367e,74,L"3ebf30baba62a395b8e01f1d57dd700d843154ba53a7ea56d979647ec336850f"},
        {0x58d3b9,4,L"3a03b20c65cf6f6bfb456b862a080b241d9c7c4c104baae730b4ecac1b03e1a3"}};
    for(const auto& p:pins)if(!CodeMatches(p.va,p.n,p.hash))return false;
    const HMODULE kernel=GetModuleHandleW(L"kernel32.dll");if(!kernel)return false;
    struct Import{uint32_t slot;const char* name;};
    constexpr Import imports[]={{0x7cc178u,"InitializeCriticalSection"},{0x7cc1ccu,"LeaveCriticalSection"},
        {0x7cc1d0u,"EnterCriticalSection"},{0x7cc1d4u,"TryEnterCriticalSection"},{0x7cc1dcu,"DeleteCriticalSection"}};
    for(const auto& i:imports){uint32_t actual=0;const auto proc=GetProcAddress(kernel,i.name);
        if(!proc||!Word(i.slot,0,actual)||actual!=reinterpret_cast<uintptr_t>(proc))return false;}
    return true;
}
inline bool InstallLifetime(){
    struct Pin{uint32_t va;size_t n;const wchar_t* hash;};
    constexpr Pin pins[]={
        {0x5b33d3,140,L"023c2c7dd0953155eaa9674595016beef10917aaf1450ea67e9b3f00d2d921df"},
        {0x5b3317,89,L"927dfea7227758d9998f8ac6275c40471f4945ea8839f024db9f99958f8b50dc"},
        {0x5b349e,9,L"18c290730ecb5eec60c2d4ec6ddeaad964d8b1ed1ed14cde9411dd9e68fc9e16"},
        {0x5b34a7,40,L"e4215056cc254c147ab1bea79a31a1ba5ea5c2c70b5d1ea3e8e8680ef92abcfa"},
        {0x5b3706,30,L"b5e5c98d19cb00edb64068a9644a172fc961aea662e5e7d2797222c4de194ec4"},
        {0x583c94,361,L"03332534ce5feb1dbfeec7e1a76af1dc8a39dac8f437818500d9ff28f0a301ba"},
        {0x5b3301,22,L"c801e0573f51f887a2225890e07146422f6ecb3c44e7c98150925a804afe4efd"},
        {0x5fcc80,55,L"bc6b95973063dcd6517199bb787e411a796cd87c41ef58f909a513832dfda6fe"},
        {0x5fd600,78,L"3a61338740bfaa2f421afa51c2a48e3722b4046a87507337a7215d7ad0a4ea8f"},
        {0x58379b,83,L"ec4bbf63f97fe9b2cc3e24adf21d6b61b7326eeabb2674e72e780d4889e17fb4"}};
    for(const auto& p:pins)if(!CodeMatches(p.va,p.n,p.hash))return false;
    uint32_t loader=0;
    if(!Word(0x7fd078u,0x1c,loader)||loader!=0x5b3706u)return false;
    std::array<uint8_t,8> patch{},original{};
    if(!Read(ModelCleanupBlock,original.data(),original.size())||original!=ModelCleanupOriginal||
       !ModelCleanupPatch(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&BeforeCleanup)),patch))return false;
    auto* site=reinterpret_cast<unsigned char*>(uintptr_t(ModelCleanupBlock));
    LONG64 before=0,after=0;std::memcpy(&before,original.data(),8);std::memcpy(&after,patch.data(),8);
    DWORD protection=0;
    if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&protection))return false;
    const bool ok=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),after,before)==before;
    const bool flushed=ok&&FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
    DWORD ignored=0;const bool restored=VirtualProtect(site,8,protection,&ignored)!=FALSE;
    if(!ok||!flushed||!restored)return false;
    return ReplaceSlot(0x7fd094u,0x5b3706u,reinterpret_cast<void*>(&Reload));
}
inline bool Install(const wchar_t* ini,Sink observer=&Report){
    if(!ini||!observer||GetPrivateProfileIntW(L"Graphics",L"ExperimentalOriginalModelStreamCapture",0,ini)!=1)return false;
    const bool requestLifetime=GetPrivateProfileIntW(L"Graphics",L"ExperimentalOriginalModelLifetimeCapture",0,ini)==1;
    const bool requestTechnique=GetPrivateProfileIntW(L"Graphics",L"ExperimentalOriginalTechniqueCapture",0,ini)==1;
    if(requestTechnique&&!requestLifetime)return false;
    // The legacy owner hook also replaces the loader slot. Never compete
    // with it or enable a replacement renderer in this new capture mode.
    if(requestLifetime&&(GetPrivateProfileIntW(L"Graphics",L"ExperimentalWorldOwnerCapture",0,ini)==1||
        GetPrivateProfileIntW(L"Graphics",L"ExperimentalSharedSM3Draw",0,ini)==1))return false;
    std::call_once(once,[&]{try{
        if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return;
        std::array<wchar_t,32768> exe{};const auto n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
        if(!n||n>=exe.size())return;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> hash{};
        if(!ReadPrivate(exe.data(),4709888,bytes)||bytes.size()!=4709888||!Digest(bytes,hash)||Hex(hash)!=L"6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233")return;
        const auto root=std::filesystem::path(ini).parent_path()/L"HulkBridge"/L"SM3";
        GeometryCatalog geometry;AuthoredMaterialCatalog materials;
        if(!ReadPrivate(root/L"HSM3GIX1.bin",GeometryCatalogBytes,bytes)||!Digest(bytes,hash)||Hex(hash)!=GeometryCatalogSha||!geometry.Parse(bytes,GeometryBankBytes)||
           !ReadPrivate(root/L"HSM3WIR2.bin",AuthoredMaterialBankBytes,bytes)||!Digest(bytes,hash)||Hex(hash)!=AuthoredMaterialBankSha||!materials.Parse(bytes)||
           !ReadPrivate(root/L"HSM3AOW1.bin",AliasOwnerBankBytes,bytes)||!owners.Load(bytes,geometry,materials,[](auto b,auto& h){return Digest(b,h);}))return;
        struct Pin{uint32_t va;size_t n;const wchar_t* hash;};
        constexpr Pin pins[]={
            {0x583328,76,L"92f7fb3dc224f14729d119b71cdcd203fbd42ed1522f02d2016614e212032763"},
            {0x58f156,62,L"cc913d9d4d50a314834722121963887a4e239caa0996ef6705259970ec43233b"},
            {0x604b90,70,L"5905602ad57fde0f1c863612a4d903540e44cb69f3fb11a8974228c7d9f258c9"},
            {0x60fac0,75,L"84b2040d22d64c8fef2811404f1b5544713a280c6810cc21e604af7eb95a2991"},
            {0x60fb10,21,L"ff7d4d148f3b52bec164add62e2bdca2e2c218863ee16cdcd8be6491f11b05aa"},
            {0x60fb50,92,L"d9b66a8567fbc6ba765e17c1f75b17724d6a264e0c7ce644a0137d771ef05d0e"},
            {0x60fbb0,19,L"8728bb6ab3505907d7c944277c59bddd39247bc37f10aa43d8f0f3cb8de76ebe"},
            {0x619580,88,L"df5d04d9bf34efbd522c628f0042199525c4915b46b072058ff855e3dcfb60b9"},
            {0x61cd10,16,L"513e7f6275fd2f1628f672ac7449f505d5f1d7e25c90b725503c71c9115b1322"},
            {0x61cf00,20,L"08c977fd04a24d85e5861cba8cd6b5376867e5717923b292791a4b3e43a55f00"},
            {0x5f112d,4,L"916ae10aa3fd76a4d5b25b2fb66e9df0fd04957c7ab10930268d1ed7808be689"},
            {0x5f14b1,46,L"51c28989bc81323a718140c641d0c21d525e316739465d03f78a71abd014468c"},
            {0x61cc50,32,L"9d38bfaffeaf27a13c92f8de7fb0a9758bcf76de7a18cf8618d2f88b5f69071a"},
            {0x61ce40,48,L"8d5c76689fd99f9da0c6e57936c9b56f84ed70ebdb6e5168b8c170458e85fe63"},
            {0x60fa70,80,L"000886af7ae2e879116c62ce3050dc819964f9d167f028041c9d3f132ac98aba"}};
        for(const auto& p:pins)if(!CodeMatches(p.va,p.n,p.hash))return;
        uint32_t value=0;
        if(!Word(0x7fb084u,0x14,value)||value!=0x58f156u||!Word(0x7fb084u,0x18,value)||value!=0x583328u||
           !Word(0x8059a8u,4,value)||value!=0x60fb10u||!Word(0x8059a8u,8,value)||value!=0x60fbb0u||
           !Word(0x8059a8u,0xc,value)||value!=0x60fac0u)return;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&Load),&module))return;
        if(requestTechnique){
            MaterialRuns runs;
            if(!VerifyTechniqueCaptureCode()||!ReadPrivate(root/L"HSM3MAT1.bin",832432,bytes)||bytes.size()!=832432||
               !Digest(bytes,hash)||Hex(hash)!=L"d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92"||!runs.Parse(bytes)||
               !ReadPrivate(root/L"HSM3TEC1.bin",OriginalTechniqueBankBytes,bytes)||!Digest(bytes,hash)||Hex(hash)!=OriginalTechniqueBankSha||
               !techniques.Parse(bytes,runs))return;
        }
        sink=observer;
        if(requestLifetime&&!InstallLifetime())return;
        // Publish the manager hook last. On partial failure all published
        // stream callbacks still call their original target unchanged.
        if(!ReplaceSlot(0x8059acu,0x60fb10u,reinterpret_cast<void*>(&ReadString))||
           !ReplaceSlot(0x8059b4u,0x60fac0u,reinterpret_cast<void*>(&ReadBytes))||
           !ReplaceSlot(0x7fb09cu,0x583328u,reinterpret_cast<void*>(&Load)))return;
        techniqueEnabled.store(requestTechnique,std::memory_order_release);
        lifetimeEnabled.store(requestLifetime,std::memory_order_release);
        enabled.store(true,std::memory_order_release);
    }catch(...){}});
    return enabled.load(std::memory_order_acquire);
}
#else
inline bool Install(const wchar_t*){return false;}
inline bool LifetimeEnabled()noexcept{return false;}
#endif
}
