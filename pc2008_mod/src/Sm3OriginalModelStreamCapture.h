#pragma once
#include "Sm3OriginalModelReadTrace.h"
#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3NativeBank.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <mutex>

namespace hulkpc::sm3::originalstream {
#if defined(_MSC_VER) && defined(_M_IX86)
// Experimental, capture only. These three original vtable entries are
// authenticated before any publication. Native calls always run exactly once.
// No ARC reread, replacement draw, or retained game pointer is authorized.
inline std::atomic<bool> enabled{false};
inline std::once_flag once;
inline AliasOwnerCrosswalk owners;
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
    std::array<uint8_t,96> bytes{};std::array<uint8_t,32> hash{};
    return count<=bytes.size()&&Read(address,bytes.data(),count)&&Digest(std::span<const uint8_t>(bytes).first(count),hash)&&Hex(hash)==expected;
}
inline bool Install(const wchar_t* ini,Sink observer=&Report){
    if(!ini||!observer||GetPrivateProfileIntW(L"Graphics",L"ExperimentalOriginalModelStreamCapture",0,ini)!=1)return false;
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
        sink=observer;
        // Publish the manager hook last. On partial failure all published
        // stream callbacks still call their original target unchanged.
        if(!ReplaceSlot(0x8059acu,0x60fb10u,reinterpret_cast<void*>(&ReadString))||
           !ReplaceSlot(0x8059b4u,0x60fac0u,reinterpret_cast<void*>(&ReadBytes))||
           !ReplaceSlot(0x7fb09cu,0x583328u,reinterpret_cast<void*>(&Load)))return;
        enabled.store(true,std::memory_order_release);
    }catch(...){}});
    return enabled.load(std::memory_order_acquire);
}
#else
inline bool Install(const wchar_t*){return false;}
#endif
}
