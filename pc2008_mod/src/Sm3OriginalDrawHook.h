#pragma once
#include "Sm3OriginalDrawScope.h"
#include "Sm3DrawSites.h"
#include "Sm3RetailPacketShim.h"
#include <cstdio>
#include "Sm3ScreenRectRoute.h"
#include <cmath>
#include "Sm3NativeBank.h"
#include "Sm3OriginalModelOwnerHook.h"
#include "Sm3OriginalModelStreamCapture.h"
#include <atomic>
#include <mutex>

namespace hulkpc::sm3::originaldraw {
#if defined(_MSC_VER) && defined(_M_IX86)
inline std::atomic<bool> enabled{false};
inline std::atomic<bool> replacementEnabled{false};
inline std::atomic<bool> screenRectInstalled{false};
inline std::once_flag installOnce;
inline std::atomic<unsigned> retailPacketAttempts{0};
inline constexpr unsigned RetailPacketAttemptLimit=64;
inline std::filesystem::path bankRoot;
using GeometryFn=uint32_t (__thiscall*)(void*,void*);
static uint32_t __stdcall CallGeometry(void* mesh,void* renderer,void* shader,void* item,void* lightBlock){
    OriginalDrawScope scope({reinterpret_cast<uint32_t>(mesh),reinterpret_cast<uint32_t>(renderer),
                             reinterpret_cast<uint32_t>(shader),reinterpret_cast<uint32_t>(item),
                             reinterpret_cast<uint32_t>(lightBlock)});
    return reinterpret_cast<GeometryFn>(0x005da7a5u)(mesh,renderer);
}
// Capture the original CALL frame before entering the geometry wrapper.
// All arguments are forwarded unchanged even if observation fails.
static uint32_t __stdcall CallGeometry2(void* mesh,void* renderer,void* shader,void* item,void* lightBlock,
                                       uint32_t entryEsp,uint32_t frame,uint32_t iterator,uint32_t packet){
    OriginalDrawContext context{reinterpret_cast<uint32_t>(mesh),reinterpret_cast<uint32_t>(renderer),
                                reinterpret_cast<uint32_t>(shader),reinterpret_cast<uint32_t>(item),
                                reinterpret_cast<uint32_t>(lightBlock)};
    if(enabled.load(std::memory_order_acquire)&&
       retailPacketAttempts.load(std::memory_order_relaxed)<RetailPacketAttemptLimit&&
       retailPacketAttempts.fetch_add(1,std::memory_order_relaxed)<RetailPacketAttemptLimit){
        originalstream::RestoreError restore;
        context.retailPacketChecked=true;
        auto read=[](uint32_t a,void* p,size_t n){SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),p,n,&done)&&done==n;};
        if(!ReadRetailPacketEntry(read,entryEsp,frame,iterator,packet,context.mesh,context.shader,context.retailPacket))
            OutputDebugStringA("[HulkPC] retail packet entry rejected (original draw retained)\n");
    }
    OriginalDrawScope scope(context);
    return reinterpret_cast<GeometryFn>(0x005da7a5u)(mesh,renderer);
}
static __declspec(naked) void DrawPacketShim2(){ HULKPC_RETAIL_PACKET_SHIM(CallGeometry2) }
// The five-argument stdcall helper preserves the original renderer stack slot.
// Group 2 pointer source is witnessed by the preceding original material call.
// Original call 005d6f53: ECX=mesh, [ESP+4]=renderer, ESI=shader,
// EBX=render item. The original callee consumes one stack argument.
static __declspec(naked) void DrawShim(){
    __asm {
        push 0
        push ebx
        push esi
        push dword ptr [esp+16]
        push ecx
        call CallGeometry
        ret 4
    }
}
// 005d6fe9: shader=EDI, item=[EBP+14h], group 2 data=[ESI+0Ch].
static __declspec(naked) void DrawShim2(){
    __asm {
        push dword ptr [esi+0ch]
        push dword ptr [ebp+14h]
        push edi
        push dword ptr [esp+16]
        push ecx
        call CallGeometry
        ret 4
    }
}
// 005d7102 and 005d7179: shader=EBX, item=[EBP+7Ch].
static __declspec(naked) void DrawShim34(){
    __asm {
        push dword ptr [esi+0ch]
        push dword ptr [ebp+7ch]
        push ebx
        push dword ptr [esp+16]
        push ecx
        call CallGeometry
        ret 4
    }
}
// The final two sites enter via JMP before the original MOV ECX. At entry
// [ESP] is the renderer, without a CALL return address. Restore that stack
// slot after the stdcall helper and resume after the original geometry CALL.
inline const uint32_t resume5=0x005d7291u,resume6=0x005d73abu;
static __declspec(naked) void DrawShim5(){
    __asm {
        mov ecx,[edi+14h]
        push 0
        push dword ptr [ebp-8]
        push esi
        push dword ptr [esp+12]
        push ecx
        call CallGeometry
        lea esp,[esp+4]
        jmp dword ptr [resume5]
    }
}
static __declspec(naked) void DrawShim6(){
    __asm {
        mov ecx,[esi+14h]
        push dword ptr [esi+0ch]
        push edi
        push ebx
        push dword ptr [esp+12]
        push ecx
        call CallGeometry
        lea esp,[esp+4]
        jmp dword ptr [resume6]
    }
}
// Retail ScreenRect factory loop calls a thiscall function with one stack
// argument. Keep the original body and its list/cleanup semantics intact.
using ScreenRectFn=void (__thiscall*)(void*,void*);
static void __fastcall CallScreenRect(void* factory,void*,void* list){
    ScreenRectScope scope({reinterpret_cast<uint32_t>(factory),reinterpret_cast<uint32_t>(list)});
    reinterpret_cast<ScreenRectFn>(ScreenRectOriginal)(factory,list);
}
inline bool InstallScreenRectRoute(){
    struct Pin {uint32_t address,size;const wchar_t* sha;};
    constexpr Pin pins[]={
        {0x005dbb4d,97,L"39f4b7b28887caca1205fd9619c2dca45f33196cfbc0eab3058d808892a42f5e"},
        {0x005dba46,235,L"4333edec57fec0bca15cccd721742de392e9b439fa25dc75acac5d67381b85af"},
        {0x005df005,76,L"0b13cd49bcc0fe60a4eb5be5dc30063403da1d92d3b0c39ba05c4315983c6959"},
        {0x005db8dd,52,L"e25af5b5fb798b4c1f4fcc4307cd07b4e487fb53ac37e1e9fd011831769f8d39"},
        {0x005db872,64,L"b683593767ef6dd4a5b7aad73563aa10443c4bbab019194cbd5b976b20a2bdbe"},
        {0x005def97,110,L"8adf74fb24349ecb6208e51f1665cb006ba5c1d73e43c8deeaec23f65a7c31b9"},
        {0x005dea25,92,L"fffbb1e5cb6871001af566b3d9f78a9041858ef31504e404841e31c9e74bb402"},
        {0x005deef8,36,L"4bf869aa11418e8ef0c54e9729a8d3c4415ff57eabf18c8d05210480350ad598"}
    };
    for(const auto& pin:pins){
        std::array<uint8_t,235> bytes{};
        std::array<uint8_t,32> digest{};
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(pin.address),
                              bytes.data(),pin.size,&got)||got!=pin.size||
           !Digest(std::span<const uint8_t>(bytes.data(),pin.size),digest)||Hex(digest)!=pin.sha)return false;
    }
    auto* site=reinterpret_cast<unsigned char*>(ScreenRectCallBlock);
    std::array<uint8_t,8> patch{};
    if(!BuildScreenRectPatch(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&CallScreenRect)),patch))return false;
    LONG64 before=0,after=0;
    std::memcpy(&before,ScreenRectCallBytes.data(),8);std::memcpy(&after,patch.data(),8);
    DWORD protect=0;if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&protect))return false;
    const bool ok=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),after,before)==before;
    const bool flushed=ok&&FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
    DWORD ignored=0;const bool restored=VirtualProtect(site,8,protect,&ignored)!=FALSE;
    return ok&&flushed&&restored;
}
// In-memory code proof for the opt-in pre-shim packet observation.
// Must run before installing any of the six original Draw patches.
inline bool VerifyRetailPacketCode(){
    struct Pin{uint32_t address,size;const wchar_t* sha;};
    constexpr Pin pins[]={
        {0x005d6f8d,120,L"b9af9a79d5e135913d9c12ae3b3ff525d18a09633af57270b20fab291e8f7fab"},
        {0x005ea1c3,192,L"024c8d1df5f21f8c76c07d5e651dec6f347e7c85e2ea25786a6ef55d6d4ad4e4"},
        {0x005c6412,100,L"35fce752414221ef33417923fcc35dc18237e30f6b1fc67e9c40d2cbd26ee83b"},
        {0x005da7a5,69,L"112631e519ac4e1d0eab7b52bf7946d4aec21f73d1f53183f5d7125f3cd22ed7"},
        {0x005deeda,163,L"203ac0b1833741ba62e632f1f57e526ea28dcdfcb15d462dd929060d0e4be6ff"}
    };
    for(const auto& pin:pins){
        std::array<uint8_t,192> bytes{};
        std::array<uint8_t,32> digest{};
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(pin.address),bytes.data(),pin.size,&got)||
           got!=pin.size||!Digest(std::span<const uint8_t>(bytes.data(),pin.size),digest)||Hex(digest)!=pin.sha)return false;
    }
    return true;
}
// Caller has already authenticated the complete original on-disk HULK.EXE.
inline bool Install(const wchar_t* ini){
    if(!ini)return false;
    const bool lifetimeReady=originalstream::LifetimeEnabled();
    const bool requestRigidGeometry=!lifetimeReady&&
        GetPrivateProfileIntW(L"Graphics",L"ExperimentalRigidGeometryReplacement",0,ini)==1;
    const bool requestCapture=!lifetimeReady&&
        (GetPrivateProfileIntW(L"Graphics",L"ExperimentalWorldOwnerCapture",0,ini)==1||requestRigidGeometry);
    const bool requestReplace=!lifetimeReady&&GetPrivateProfileIntW(L"Graphics",L"ExperimentalSharedSM3Draw",0,ini)==1;
    const unsigned directGeneration=GetPrivateProfileIntW(L"ResourceBridge",L"DirectDataGeneration",0,ini);
    const bool requestPacketCapture=GetPrivateProfileIntW(L"Graphics",L"ExperimentalRetailPacketCapture",0,ini)==1;
    if(!lifetimeReady&&!requestCapture&&!requestPacketCapture&&(!requestReplace||directGeneration>=11))return false;
    std::call_once(installOnce,[&]{
        if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return;
        for(size_t i=0;i<DrawSites.size();++i){
            const auto& site=DrawSites[i];
            if(std::memcmp(reinterpret_cast<const void*>(site.material-8u),DrawPairBytes[i].data(),32)||
               std::memcmp(reinterpret_cast<const void*>(site.block),site.original.data(),8))return;
        }
        bankRoot=std::filesystem::path(ini).parent_path()/L"HulkBridge"/L"SM3";
        // Capture-only operation does not need the compiled shader bank.
        // Replacement still requires the original executable and bank gates.
        bool shaderReady=false;
        if(requestReplace&&directGeneration<11){
            try{
                NativeShaderBank check;
                shaderReady=check.Open(bankRoot/L"programs",bankRoot/L"HSM3ABI1.bin")&&
                    check.OpenMaterialSources(bankRoot/L"HSM3MAT1.bin")&&check.OpenOriginalGlobalReader();
            }catch(...){shaderReady=false;}
        }
        const bool packetReady=requestPacketCapture&&VerifyRetailPacketCode();
        if(requestPacketCapture&&!packetReady)OutputDebugStringA("[HulkPC] retail packet code identity rejected\n");
        if(!lifetimeReady&&!requestCapture&&!shaderReady&&!packetReady)return;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCWSTR>(&DrawShim),&module))return;
        using Shim=void(*)();
        const std::array<Shim,6> shims{&DrawShim,packetReady?&DrawPacketShim2:&DrawShim2,&DrawShim34,&DrawShim34,&DrawShim5,&DrawShim6};
        // Initialization occurs before the first D3D9 API creation. If a
        // publication fails, any installed routes remain pass-through;
        // replacement is enabled only after all six sites have succeeded.
        for(size_t i=0;i<DrawSites.size();++i){
            const auto& desc=DrawSites[i];auto* site=reinterpret_cast<unsigned char*>(desc.block);
            std::array<uint8_t,8> patch{};
            if(!BuildDrawPatch(desc,static_cast<uint32_t>(reinterpret_cast<uintptr_t>(shims[i])),patch))return;
            LONG64 before,after;std::memcpy(&before,desc.original.data(),8);std::memcpy(&after,patch.data(),8);
            DWORD protection=0;if(!VirtualProtect(site,8,PAGE_EXECUTE_READWRITE,&protection))return;
            const bool ok=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(site),after,before)==before;
            const bool flushed=ok&&FlushInstructionCache(GetCurrentProcess(),site,8)!=FALSE;
            DWORD ignored=0;const bool protectedAgain=VirtualProtect(site,8,protection,&ignored)!=FALSE;
            if(!ok||!flushed||!protectedAgain)return;
        }
        const bool ownerReady=requestCapture&&originalowner::Install(ini,bankRoot,requestRigidGeometry);
        const auto modes=SelectOriginalDrawModes(requestCapture,requestReplace,ownerReady,shaderReady,directGeneration);
        if(modes.replace)screenRectInstalled.store(InstallScreenRectRoute(),std::memory_order_release);
        replacementEnabled.store(modes.replace,std::memory_order_release);
        enabled.store(modes.Any()||lifetimeReady||packetReady,std::memory_order_release);
    });
    return enabled.load(std::memory_order_acquire);
}
inline bool Enabled()noexcept{return enabled.load(std::memory_order_acquire);}
inline bool ReplacementEnabled()noexcept{return Enabled()&&replacementEnabled.load(std::memory_order_acquire);}
inline bool ScreenRectEnabled()noexcept{return ReplacementEnabled()&&screenRectInstalled.load(std::memory_order_acquire);}
// Compare the original embedded descriptors with real D3D9 COM references.
// Never dereference the addresses recovered from game memory.
inline bool VerifyBoundGeometry(IDirect3DDevice9* dev,const OriginalDrawGeometry& g){
    IDirect3DVertexDeclaration9* d=nullptr;
    HRESULT hr=dev->GetVertexDeclaration(&d);ComPtr<IDirect3DVertexDeclaration9> decl(d);
    if(FAILED(hr)||!decl||reinterpret_cast<uintptr_t>(decl.get())!=g.declaration)return false;
    IDirect3DVertexBuffer9* v=nullptr;UINT offset=0,stride=0,freq=0;
    hr=dev->GetStreamSource(0,&v,&offset,&stride);ComPtr<IDirect3DVertexBuffer9> vb(v);
    if(FAILED(hr)||!vb||reinterpret_cast<uintptr_t>(vb.get())!=g.vertexBuffer||
       offset||stride!=g.stride||FAILED(dev->GetStreamSourceFreq(0,&freq))||freq!=1)return false;
    D3DVERTEXBUFFER_DESC vdesc{};
    if(FAILED(vb->GetDesc(&vdesc))||vdesc.Size<g.vertexBytes)return false;
    IDirect3DIndexBuffer9* i=nullptr;
    hr=dev->GetIndices(&i);ComPtr<IDirect3DIndexBuffer9> ib(i);
    if(FAILED(hr)||!ib||reinterpret_cast<uintptr_t>(ib.get())!=g.indexBuffer)return false;
    D3DINDEXBUFFER_DESC idesc{};
    if(FAILED(ib->GetDesc(&idesc)))return false;
    const unsigned bytes=idesc.Format==D3DFMT_INDEX16?2u:idesc.Format==D3DFMT_INDEX32?4u:0u;
    return bytes&&uint64_t(g.indices)*bytes<=idesc.Size;
}
inline bool PositionOnlyInput(IDirect3DDevice9* dev){
    IDirect3DVertexDeclaration9* raw=nullptr;
    const HRESULT hr=dev->GetVertexDeclaration(&raw);ComPtr<IDirect3DVertexDeclaration9> decl(raw);
    if(FAILED(hr)||!decl)return false;
    D3DVERTEXELEMENT9 elements[65]{};UINT count=65;
    if(FAILED(decl->GetDeclaration(elements,&count))||count<2||count>65||elements[count-1].Stream!=0xff)return false;
    unsigned found=0,extent=0;
    for(unsigned i=0;i+1<count;++i){
        const auto& v=elements[i];
        if(v.Usage!=D3DDECLUSAGE_POSITION||v.UsageIndex!=0)continue;
        if(v.Stream!=0||v.Method!=D3DDECLMETHOD_DEFAULT||
           (v.Type!=D3DDECLTYPE_FLOAT3&&v.Type!=D3DDECLTYPE_FLOAT4))return false;
        ++found;extent=unsigned(v.Offset)+(v.Type==D3DDECLTYPE_FLOAT3?12:16);
    }
    UINT freq=0,offset=0,stride=0;IDirect3DVertexBuffer9* buffer=nullptr;
    if(found!=1||FAILED(dev->GetStreamSourceFreq(0,&freq))||freq!=1)return false;
    const HRESULT stream=dev->GetStreamSource(0,&buffer,&offset,&stride);
    ComPtr<IDirect3DVertexBuffer9> vb(buffer);
    return SUCCEEDED(stream)&&vb&&stride>=extent;
}
struct ThreadBank {NativeShaderBank bank;bool initialized=false,ready=false;};
inline bool VerifyScreenRectStream(IDirect3DDevice9* dev,const ScreenRectWitness& w){
    IDirect3DVertexDeclaration9* rawDecl=nullptr;
    const HRESULT dhr=dev->GetVertexDeclaration(&rawDecl);ComPtr<IDirect3DVertexDeclaration9> decl(rawDecl);
    if(FAILED(dhr)||!decl||reinterpret_cast<uintptr_t>(decl.get())!=w.declaration)return false;
    D3DVERTEXELEMENT9 elements[65]{};UINT n=65;
    if(FAILED(decl->GetDeclaration(elements,&n))||n!=2||elements[1].Stream!=0xff)return false;
    const auto& e=elements[0];
    if(e.Stream!=0||e.Offset!=0||e.Type!=D3DDECLTYPE_FLOAT3||
       e.Method!=D3DDECLMETHOD_DEFAULT||e.Usage!=D3DDECLUSAGE_POSITION||e.UsageIndex!=0)return false;
    IDirect3DVertexBuffer9* rawBuffer=nullptr;UINT offset=0,stride=0,freq=0;
    const HRESULT bhr=dev->GetStreamSource(0,&rawBuffer,&offset,&stride);ComPtr<IDirect3DVertexBuffer9> buffer(rawBuffer);
    D3DVERTEXBUFFER_DESC desc{};
    return SUCCEEDED(bhr)&&buffer&&reinterpret_cast<uintptr_t>(buffer.get())==w.buffer&&
           offset==w.offset&&stride==w.stride&&SUCCEEDED(dev->GetStreamSourceFreq(0,&freq))&&freq==1&&
           SUCCEEDED(buffer->GetDesc(&desc))&&uint64_t(offset)+48<=desc.Size;
}
// Actual retail ScreenRect is a non-indexed dynamic-buffer strip. The
// earlier six indexed sites cannot cover this specialized factory.
template<class Draw>
bool TryScreenRect(IDirect3DDevice9* dev,uint32_t caller,D3DPRIMITIVETYPE type,UINT start,UINT count,
                   Draw&& draw,HRESULT& result)noexcept{
    if(!ScreenRectEnabled()||!dev||type!=D3DPT_TRIANGLESTRIP||start||count!=2)return false;
    ScreenRectContext ctx{};if(!ScreenRectScope::Get(caller,ctx))return false;
    auto read=[](uint32_t a,void* p,size_t n){SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),p,n,&done)&&done==n;};
    bool attempted=false,restored=true;
    try{
        ScreenRectWitness witness;
        if(!ReadScreenRectWitness(read,ctx,reinterpret_cast<uint32_t>(dev),type,start,count,witness)||
           !VerifyScreenRectStream(dev,witness))return false;
        const auto* selected=FindSharedPass(0x4fd7b844u,0);
        if(!selected||!MatchesOriginalPair(dev,*selected))return false;
        DWORD alpha=0;if(FAILED(dev->GetRenderState(D3DRS_ALPHATESTENABLE,&alpha))||alpha)return false;
        static thread_local ThreadBank owner;
        if(!owner.initialized){
            owner.initialized=true;
            owner.ready=owner.bank.Open(bankRoot/L"programs",bankRoot/L"HSM3ABI1.bin")&&
                owner.bank.OpenMaterialSources(bankRoot/L"HSM3MAT1.bin")&&owner.bank.OpenOriginalGlobalReader();
        }
        if(!owner.ready)return false;
        struct ClearBank{NativeShaderBank& b;~ClearBank(){b.Clear();}} clear{owner.bank};
        const auto* pair=owner.bank.Table().Find(selected->effect,selected->ordinal);if(!pair)return false;
        const auto* vs=owner.bank.Table().Program(pair->vs);if(!vs)return false;
        const auto* ps=owner.bank.Table().Program(pair->alpha0);if(!ps)return false;
        if(Hex(vs->source)!=L"104f1c91de53808d052f8d3c71458413754542b3c7a04bd9ff0c8abcefffab5a"||
           Hex(ps->source)!=L"96fb263a163fb14c51a502c776fef12db2a0e13e89a1b0c08f9ee2fa1d85a2ca")return false;
        std::vector<BindingOp> ops;
        if(!owner.bank.Table().PairOperations(selected->effect,selected->ordinal,false,ops))return false;
        for(const auto& op:ops)if(op.kind!=BindingKind::FloatBank&&op.kind!=BindingKind::XenosHalfPixel&&
             op.kind!=BindingKind::CrossHalfPixel&&op.kind!=BindingKind::FloatMaxBits)return false;
        PassInputs in;
        if(FAILED(dev->GetVertexShaderConstantF(0,in.xenosHalfPixel.data(),1))||
           !std::isfinite(in.xenosHalfPixel[0])||!std::isfinite(in.xenosHalfPixel[1]))return false;
        in.xenosHalfPixel[2]=in.xenosHalfPixel[3]=0;in.xenosHalfPixelValid=true;
        in.crossHalfPixel={0,0,0,0};in.crossHalfPixelValid=true;
        result=owner.bank.ExecuteFromSharedOriginalMaterial(dev,selected->effect,selected->ordinal,witness.effect,witness.wrapper,
            false,true,MaterialBlock{},in,std::forward<Draw>(draw),attempted,restored);
        if(!restored){enabled.store(false,std::memory_order_release);return true;}
        return attempted;
    }catch(...){if(attempted||!restored){result=E_FAIL;enabled.store(false,std::memory_order_release);return true;}return false;}
}
// Only two untextured original shared passes whose actual Xbox VS source
// uses POSITION0 and the same screen-space affine transform as PC VS2.
// All other passes stay on the original path. Never synthesize missing
// logical float registers. The two half-pixel terms compose to the exact
// already-applied native PC RenderPixelOffset (net x/y), not a second offset.
template<class Draw>
bool TryDraw(IDirect3DDevice9* dev,uint32_t caller,D3DPRIMITIVETYPE type,INT base,UINT min,UINT start,UINT triangles,
             Draw&& draw,HRESULT& result,UINT vertices=0)noexcept{
    const RigidIndexedDrawContract rigidDraw{
        true, type==D3DPT_TRIANGLELIST, static_cast<std::int32_t>(base),
        min, start, triangles, vertices
    };
    if(!Enabled()||!dev||!AllowsRigidIndexedDraw(rigidDraw))return false;
    OriginalDrawContext ctx{};if(!OriginalDrawScope::Take(caller,ctx))return false;
    auto read=[](uint32_t a,void* p,size_t n){SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),p,n,&done)&&done==n;};
    bool attempted=false,restored=true;
    try{
        // Legacy callers without NumVertices cannot authenticate geometry.
        // The live hook passes the exact DrawIndexedPrimitive argument.
        OriginalDrawGeometry geometry;
        if(!ReadOriginalDrawGeometry(read,ctx,reinterpret_cast<uint32_t>(dev),vertices,triangles,geometry)||
           !VerifyBoundGeometry(dev,geometry))return false;
        if(ctx.retailPacketChecked){
            originalstream::RestoreError restore;
            if(!VerifyRetailPacketEntry(read,ctx.retailPacket,ctx.mesh,ctx.renderer,ctx.shader,ctx.item,
                                        ctx.lightBlock,reinterpret_cast<uint32_t>(dev),vertices,triangles)){
                OutputDebugStringA("[HulkPC] retail packet Draw association rejected (original draw retained)\n");
                return false;
            }
            char message[256]{};
            std::snprintf(message,sizeof(message),
                "[HulkPC] retail packet Draw association mesh=%08x material=%08x effect=%08x key=%08x vertices=%u triangles=%u (diagnostic)\n",
                ctx.mesh,ctx.item,ctx.retailPacket.effect,ctx.retailPacket.entry[0],vertices,triangles);
            OutputDebugStringA(message);
        }
        originalstream::Observe(ctx.mesh,ctx.item,ctx.shader,triangles,vertices);
        originalowner::Observe(ctx,triangles,dev);
        const auto rigid=originalowner::TryDrawRigidGeometry(ctx,rigidDraw,dev,result);
        if(rigid==originalowner::RigidGeometryDrawResult::Drawn||
           rigid==originalowner::RigidGeometryDrawResult::Fatal)return true;
        // Capture-only never opens shader programs, changes state or submits a draw.
        if(!ReplacementEnabled())return false;
        uint32_t effect=0,wrapper=0;
        if(!OriginalDrawMaterial(read,ctx,reinterpret_cast<uint32_t>(dev),triangles,effect,wrapper))return false;
        const SharedPass* selected=nullptr;
        for(const auto& pass:SharedPasses){
            if(pass.effect!=0x37aa3dd0u&&pass.effect!=0x4fd7b844u)continue;
            if(MatchesOriginalPair(dev,pass)){if(selected)return false;selected=&pass;}
        }
        if(!selected||!PositionOnlyInput(dev))return false;
        DWORD alpha=0;if(FAILED(dev->GetRenderState(D3DRS_ALPHATESTENABLE,&alpha))||alpha)return false;
        static thread_local ThreadBank owner;
        if(!owner.initialized){
            owner.initialized=true;
            owner.ready=owner.bank.Open(bankRoot/L"programs",bankRoot/L"HSM3ABI1.bin")&&
                owner.bank.OpenMaterialSources(bankRoot/L"HSM3MAT1.bin")&&owner.bank.OpenOriginalGlobalReader();
        }
        if(!owner.ready)return false;
        struct ClearBank{NativeShaderBank& b;~ClearBank(){b.Clear();}} clear{owner.bank};
        const auto* pair=owner.bank.Table().Find(selected->effect,selected->ordinal);if(!pair)return false;
        const auto* vs=owner.bank.Table().Program(pair->vs);if(!vs)return false;
        const auto* ps=owner.bank.Table().Program(pair->alpha0);if(!ps)return false;
        const bool first=selected->effect==0x37aa3dd0u;
        if(Hex(vs->source)!=(first?L"44b9134f765bafe39fe890fae1560c797ca8705f84547dfba26de33dbd250d1b":L"104f1c91de53808d052f8d3c71458413754542b3c7a04bd9ff0c8abcefffab5a")||
           Hex(ps->source)!=(first?L"6138600cef66bfa50d35cc62758cc6ea01961ae8ae845da5636169c47ec3f70a":L"96fb263a163fb14c51a502c776fef12db2a0e13e89a1b0c08f9ee2fa1d85a2ca"))return false;
        std::vector<BindingOp> ops;
        if(!owner.bank.Table().PairOperations(selected->effect,selected->ordinal,false,ops))return false;
        for(const auto& op:ops)if(op.kind!=BindingKind::FloatBank&&op.kind!=BindingKind::XenosHalfPixel&&
             op.kind!=BindingKind::CrossHalfPixel&&op.kind!=BindingKind::FloatMaxBits)return false;
        PassInputs in;
        if(FAILED(dev->GetVertexShaderConstantF(0,in.xenosHalfPixel.data(),1))||
           !std::isfinite(in.xenosHalfPixel[0])||!std::isfinite(in.xenosHalfPixel[1]))return false;
        in.xenosHalfPixel[2]=in.xenosHalfPixel[3]=0;in.xenosHalfPixelValid=true;
        in.crossHalfPixel={0,0,0,0};in.crossHalfPixelValid=true;
        result=owner.bank.ExecuteFromSharedOriginalMaterial(dev,selected->effect,selected->ordinal,effect,wrapper,
            false,true,MaterialBlock{},in,std::forward<Draw>(draw),attempted,restored);
        if(!restored){enabled.store(false,std::memory_order_release);return true;}
        return attempted;
    }catch(...){if(attempted||!restored){result=E_FAIL;enabled.store(false,std::memory_order_release);return true;}return false;}
}
#endif
}
