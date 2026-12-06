#pragma once
#include "Sm3PhysicsSelectedMainCall.h"
#include "Sm3OriginalModelStreamCapture.h"
#include "Sm3PhysicsMainShim.h"

namespace hulkpc::sm3::physicsmain {
#if defined(_MSC_VER) && defined(_M_IX86)
inline std::atomic<bool> enabled{false};
inline std::atomic<unsigned> attempts{0};
inline std::once_flag once;
// This is a bounded, opt-in diagnostic, NOT a lifetime guarantee. The
// original caller/record are live here; frontend allocation can still
// race the read. A matching snapshot is a candidate only and must never
// authorize a later Draw or retain model pointers. Never take game locks.
static void __stdcall Observe(unsigned stack,unsigned frame,unsigned record) noexcept{
    if(!enabled.load(std::memory_order_acquire)||attempts.load(std::memory_order_relaxed)>=32)return;
    const originalstream::RestoreError error{};
    const unsigned attempt=attempts.fetch_add(1,std::memory_order_relaxed);
    if(attempt>=32)return;
    try{
        unsigned budget=4096;
        auto read=[&](uint32_t addr,void* dst,size_t n)noexcept{
            if(!budget)return false;
            --budget;return originalstream::Read(addr,dst,n);
        };
        PhysicsSelectedGroupWitness result{};
        const bool matched=ReadPhysicsSelectedMainCall(read,stack,frame,record,result);
        if(matched){
            char message[192]{};
            std::snprintf(message,sizeof(message),"[SM3] selected group main candidate handle=%08x model=%08x group=%u mesh=%u surface=%u (capture only)\n",
                result.pool.handle,result.model,result.group,result.meshOrdinal,result.ordinal);
            OutputDebugStringA(message);
        }else if(attempt==31)OutputDebugStringA("[SM3] selected group main capture sample exhausted; last observation rejected\n");
    }catch(...){enabled.store(false,std::memory_order_release);}
}
// Caller is the original EXE SHA-256 gated OnCreate9, before D3D9 device
// creation. Opt-in only. The patch covers an aligned eight-byte block;
// preserve the previous function's RET immediate byte. Partial install
// leaves a native pass-through shim, never an enabled observer.
inline bool Install(const wchar_t* ini){
    if(!ini||GetPrivateProfileIntW(L"Graphics",L"ExperimentalPhysicsMainCapture",0,ini)!=1)return false;
    std::call_once(once,[&]{try{
        if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return;
        struct Pin{uint32_t va;size_t n;const wchar_t* sha;};
        constexpr Pin pins[]={
            {0x587c87,288,L"0e4b92ead20980939e7f152a21a7735eb6521291f69a4f20f499243fec3e0b19"},
            {0x5c3d61,414,L"8f14bcb99d51214812ef4fb50e82d75630183a78429fba7661d481f92a66bd0f"},
            {0x58c157,372,L"bd5b484ced40809a286907476b48a5e4b656fd09012a58f1a8bc2270795c2920"},
            {0x601ba0,37,L"1d332a6cea1bd97aed1703c79ffdb070e6276598840b1f2e7850ae9665e9f150"},
        };
        for(const auto& p:pins)if(!originalstream::CodeMatches(p.va,p.n,p.sha))return;
        std::array<uint8_t,8> bytes{},patch{};
        if(!originalstream::Read(PhysicsMainPatchBlock,bytes.data(),bytes.size())||bytes!=PhysicsMainOriginal||
           !BuildPhysicsMainPatch(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&Shim)),patch))return;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&Shim),&module))return;
        auto* site=reinterpret_cast<unsigned char*>(uintptr_t(PhysicsMainPatchBlock));
        LONG64 before=0,after=0;std::memcpy(&before,bytes.data(),8);std::memcpy(&after,patch.data(),8);
        DWORD protection=0;
        if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&protection))return;
        const bool changed=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),after,before)==before;
        const bool flushed=changed&&FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
        DWORD ignored=0;const bool restored=VirtualProtect(site,8,protection,&ignored)!=FALSE;
        if(changed&&flushed&&restored)enabled.store(true,std::memory_order_release);
    }catch(...){}});
    return enabled.load(std::memory_order_acquire);
}
#else
inline bool Install(const wchar_t*){return false;}
#endif
}
