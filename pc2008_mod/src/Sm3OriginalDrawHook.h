#pragma once
#include "Sm3OriginalDrawScope.h"
#include "Sm3DrawSites.h"
#include <cmath>
#include "Sm3NativeBank.h"
#include "Sm3OriginalModelOwnerHook.h"
#include <atomic>
#include <mutex>

namespace hulkpc::sm3::originaldraw {
#if defined(_MSC_VER) && defined(_M_IX86)
inline std::atomic<bool> enabled{false};
inline std::atomic<bool> replacementEnabled{false};
inline std::once_flag installOnce;
inline std::filesystem::path bankRoot;
using GeometryFn=uint32_t (__thiscall*)(void*,void*);
static uint32_t __stdcall CallGeometry(void* mesh,void* renderer,void* shader,void* item,void* lightBlock){
    OriginalDrawScope scope({reinterpret_cast<uint32_t>(mesh),reinterpret_cast<uint32_t>(renderer),
                             reinterpret_cast<uint32_t>(shader),reinterpret_cast<uint32_t>(item),
                             reinterpret_cast<uint32_t>(lightBlock)});
    return reinterpret_cast<GeometryFn>(0x005da7a5u)(mesh,renderer);
}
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
// Caller has already authenticated the complete original on-disk HULK.EXE.
inline bool Install(const wchar_t* ini){
    if(!ini)return false;
    const bool requestCapture=GetPrivateProfileIntW(L"Graphics",L"ExperimentalWorldOwnerCapture",0,ini)==1;
    const bool requestReplace=GetPrivateProfileIntW(L"Graphics",L"ExperimentalSharedSM3Draw",0,ini)==1;
    const unsigned directGeneration=GetPrivateProfileIntW(L"ResourceBridge",L"DirectDataGeneration",0,ini);
    if(!requestCapture&&(!requestReplace||directGeneration==11))return false;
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
        if(requestReplace&&directGeneration!=11){
            try{
                NativeShaderBank check;
                shaderReady=check.Open(bankRoot/L"programs",bankRoot/L"HSM3ABI1.bin")&&
                    check.OpenMaterialSources(bankRoot/L"HSM3MAT1.bin")&&check.OpenOriginalGlobalReader();
            }catch(...){shaderReady=false;}
        }
        if(!requestCapture&&!shaderReady)return;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCWSTR>(&DrawShim),&module))return;
        using Shim=void(*)();
        const std::array<Shim,6> shims{&DrawShim,&DrawShim2,&DrawShim34,&DrawShim34,&DrawShim5,&DrawShim6};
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
        const bool ownerReady=requestCapture&&originalowner::Install(ini,bankRoot);
        const auto modes=SelectOriginalDrawModes(requestCapture,requestReplace,ownerReady,shaderReady,directGeneration);
        replacementEnabled.store(modes.replace,std::memory_order_release);
        enabled.store(modes.Any(),std::memory_order_release);
    });
    return enabled.load(std::memory_order_acquire);
}
inline bool Enabled()noexcept{return enabled.load(std::memory_order_acquire);}
inline bool ReplacementEnabled()noexcept{return Enabled()&&replacementEnabled.load(std::memory_order_acquire);}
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
// Only two untextured original shared passes whose actual Xbox VS source
// uses POSITION0 and the same screen-space affine transform as PC VS2.
// All other passes stay on the original path. Never synthesize missing
// logical float registers. The two half-pixel terms compose to the exact
// already-applied native PC RenderPixelOffset (net x/y), not a second offset.
template<class Draw>
bool TryDraw(IDirect3DDevice9* dev,uint32_t caller,D3DPRIMITIVETYPE type,INT base,UINT min,UINT start,UINT triangles,
             Draw&& draw,HRESULT& result,UINT vertices=0)noexcept{
    if(!Enabled()||!dev||type!=D3DPT_TRIANGLELIST||base||min||start||!triangles)return false;
    OriginalDrawContext ctx{};if(!OriginalDrawScope::Take(caller,ctx))return false;
    auto read=[](uint32_t a,void* p,size_t n){SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(a)),p,n,&done)&&done==n;};
    bool attempted=false,restored=true;
    try{
        // Legacy callers without NumVertices cannot authenticate geometry.
        // The live hook passes the exact DrawIndexedPrimitive argument.
        OriginalDrawGeometry geometry;
        if(!ReadOriginalDrawGeometry(read,ctx,reinterpret_cast<uint32_t>(dev),vertices,triangles,geometry)||
           !VerifyBoundGeometry(dev,geometry))return false;
        originalowner::Observe(ctx,triangles);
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
