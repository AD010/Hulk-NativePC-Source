#pragma once
#include "Sm3NativeBank.h"
#include "Sm3GeometryUpload.h"
#include <d3dcompiler.h>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <vector>

namespace sm3probe {
using namespace hulkpc::sm3;
template<class T> struct Ref{
    T* p{};~Ref(){if(p)p->Release();}
    Ref()=default;Ref(const Ref&)=delete;Ref& operator=(const Ref&)=delete;
};
inline bool Table(const std::filesystem::path& path){
    const auto n=std::filesystem::file_size(path);
    if(n<24||n>64u*1024u*1024u)return false;
    std::vector<uint8_t> data(static_cast<size_t>(n));
    std::ifstream file(path,std::ios::binary);
    if(!file.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(n)))return false;
    BindingTable t;
    if(!t.Parse(data)||t.ProgramCount()!=7791||t.PassCount()!=2597)return false;
    const auto operations=t.OperationCount();
    size_t np=t.ProgramCount();
    auto check=[&](size_t at){
        data[at]^=0xff;bool rejected=!t.Parse(data);data[at]^=0xff;
        return rejected&&t.ProgramCount()==np&&t.OperationCount()==operations;
    };
    const size_t passStart=24+7791*80;
    const size_t opStart=passStart+2597*20;
    if(!check(0)||!check(12)||!check(24+64)||!check(passStart+8)||!check(opStart))return false;
    std::cout<<"SM3_ABI_TABLE programs="<<np<<" passes="<<t.PassCount()<<" operations="<<operations<<" corruptions_rejected=5\n";
    return true;
}

inline bool TextureWitness(IDirect3DDevice9* dev);
inline bool NativeBank(IDirect3DDevice9* dev,const std::filesystem::path& programs,const std::filesystem::path& abi){
    NativeShaderBank bank;
    if(!bank.Open(programs,abi))return false;
    // The test executable must never be mistaken for the pinned game.
    if(bank.OpenOriginalGlobalReader())return false;
    OriginalGlobalSnapshot global;
    if(bank.CaptureOriginalGlobal(global))return false;
    bool attempted=true,restored=false;
    std::array<MaterialBlock,4> blocks{};
    PassInputs input;
    const HRESULT absent=bank.ExecuteFromOriginalGlobal(dev,0,0,false,true,blocks,input,
        [](){return E_FAIL;},attempted,restored);
    if(absent!=D3DERR_INVALIDCALL||attempted||!restored)return false;
    SharedMaterialSnapshot shared;
    const auto& known=SharedPasses[0];
    if(bank.CaptureOriginalSharedMaterial(dev,known.effect,known.ordinal,0,0,shared))return false;
    attempted=true;restored=false;
    const HRESULT missingShared=bank.ExecuteFromSharedOriginalMaterial(dev,known.effect,known.ordinal,0,0,false,true,
        MaterialBlock{},input,[](){return E_FAIL;},attempted,restored);
    if(missingShared!=D3DERR_INVALIDCALL||attempted||!restored)return false;
    std::cout<<"SM3_SHARED_MATERIAL foreign_executable_rejected=1 no_draw=1\n";
    std::cout<<"SM3_ORIGINAL_GLOBAL foreign_executable_rejected=1 no_draw=1\n";
    std::vector<DWORD> code;
    if(bank.ReadProgram(7791,code)||!bank.ReadProgram(0,code))return false;
    for(uint32_t i=0;i<7791;++i){
        if(FAILED(bank.Warm(dev,i))||bank.CacheSize()>128)return false;
    }
    // Reopen a deliberately damaged copy of the authenticated ABI. The
    // failed Open must not destroy the already authenticated generation.
    const auto damaged=abi.parent_path()/L"HSM3ABI1.corruption-test.bin";
    if(std::filesystem::exists(damaged))return false;
    std::vector<uint8_t> bytes;
    if(!ReadPrivate(abi,1162204,bytes))return false;
    bytes.back()^=1;
    {std::ofstream f(damaged,std::ios::binary);if(!f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()))return false;}
    const bool rejected=!bank.Open(programs,damaged);
    std::filesystem::remove(damaged);
    if(!rejected||bank.Table().ProgramCount()!=7791||FAILED(bank.Warm(dev,0)))return false;
    // Exercise the actual bytecode hash gate on an isolated copy of one
    // program. Source files and original consolidated bank stay untouched.
    const auto dir=abi.parent_path()/L"SM3-corruption-test";
    if(!std::filesystem::create_directory(dir))return false;
    const auto* p=bank.Table().Program(0);
    auto name=Hex(p->source)+(p->stage==1?L".vs_3_0.bin":p->variant==1?L".alpha0.ps_3_0.bin":L".alpha1.ps_3_0.bin");
    const auto file=dir/name;
    if(!ReadPrivate(programs/name,524288,bytes)){std::filesystem::remove_all(dir);return false;}
    bytes[4]^=1;
    {std::ofstream f(file,std::ios::binary);if(!f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size())){std::filesystem::remove_all(dir);return false;}}
    NativeShaderBank invalid;
    const bool bad=invalid.Open(dir,abi)&&!invalid.ReadProgram(0,code)&&FAILED(invalid.Warm(dev,0));
    std::filesystem::remove_all(dir);
    if(!bad)return false;
    bank.Clear();
    if(bank.CacheSize()!=0)return false;
    if(!TextureWitness(dev))return false;
    std::cout<<"SM3_AUTH_BANK verified_programs=7791 cache_limit=128 corrupt_abi_rejected=1 corrupt_shader_rejected=1\n";
    return true;
}
inline bool TextureWitness(IDirect3DDevice9* dev){
    if(sizeof(void*)!=4)return false;
    Ref<IDirect3DStateBlock9> saved;
    if(FAILED(dev->CreateStateBlock(D3DSBT_ALL,&saved.p))||!saved.p)return false;
    const auto run=[&](){
        Ref<IDirect3DTexture9> a,b;
        if(FAILED(dev->CreateTexture(4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&a.p,nullptr))||
           FAILED(dev->CreateTexture(4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&b.p,nullptr)))return false;
        if(FAILED(dev->SetTexture(2,a.p))||
           FAILED(dev->SetSamplerState(2,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP)))return false;
        OriginalTextureWitness w;
        w.native=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(static_cast<IDirect3DBaseTexture9*>(a.p)));
        TextureInput input;ComPtr<IDirect3DBaseTexture9> retained;
        if(!CaptureMatchingBoundTexture(dev,2,2,w,input,retained)||!input.valid||
           input.texture!=a.p||retained.get()!=a.p||input.sampler[0]!=D3DTADDRESS_CLAMP)return false;
        auto wrong=w;wrong.native=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(static_cast<IDirect3DBaseTexture9*>(b.p)));
        if(CaptureMatchingBoundTexture(dev,2,2,wrong,input,retained)||
           CaptureMatchingBoundTexture(dev,2,16,w,input,retained)||retained.get()!=a.p||input.texture!=a.p)return false;
        if(FAILED(dev->SetTexture(2,b.p)))return false;
        if(CaptureMatchingBoundTexture(dev,2,2,w,input,retained)||retained.get()!=a.p)return false;
        return true;
    };
    const bool ok=run();
    const HRESULT hr=saved.p->Apply();
    if(ok&&SUCCEEDED(hr))std::cout<<"SM3_TEXTURE_WITNESS actual_texture=1 sampler_state=1 wrong_pointer_rejected=1 stale_binding_rejected=1\n";
    return ok&&SUCCEEDED(hr);
}
inline HRESULT Compile(const char* text,const char* profile,Ref<ID3DBlob>& result){
    Ref<ID3DBlob> errors;
    return D3DCompile(text,std::strlen(text),nullptr,nullptr,nullptr,"main",profile,0,0,&result.p,&errors.p);
}
inline HRESULT Draw(IDirect3DDevice9* dev){
    Ref<ID3DBlob> vsCode,psCode;
    HRESULT hr=Compile("float4 Shift:register(c0); float4 main(float4 p:POSITION0):POSITION0{return p+Shift;}","vs_3_0",vsCode);
    if(FAILED(hr))return hr;
    hr=Compile("float4 Tint:register(c1); float4 main():COLOR0{return Tint;}","ps_3_0",psCode);
    if(FAILED(hr))return hr;
    Ref<IDirect3DVertexShader9> vs;Ref<IDirect3DPixelShader9> ps;
    hr=dev->CreateVertexShader(static_cast<const DWORD*>(vsCode.p->GetBufferPointer()),&vs.p);if(FAILED(hr))return hr;
    hr=dev->CreatePixelShader(static_cast<const DWORD*>(psCode.p->GetBufferPointer()),&ps.p);if(FAILED(hr))return hr;
    // Validate that GetFunction returns the exact original D3D9 bytecode,
    // including CTAB, on the native device. No assumed digest equivalence.
    auto matches=[&](auto* shader,ID3DBlob* source){
        std::array<uint8_t,32> digest{};
        if(!Digest(std::span<const uint8_t>(static_cast<const uint8_t*>(source->GetBufferPointer()),source->GetBufferSize()),digest))return false;
        const auto wide=Hex(digest);std::string expected(wide.begin(),wide.end());
        if(!MatchesOriginalShader(shader,expected))return false;
        expected[0]=expected[0]=='0'?'1':'0';
        return !MatchesOriginalShader(shader,expected);
    };
    if(!matches(vs.p,vsCode.p)||!matches(ps.p,psCode.p))return E_FAIL;
    std::cout<<"SM3_GETFUNCTION exact_bytecode=1 wrong_digest_rejected=1\n";
    Ref<IDirect3DSurface9> target,readback,oldTarget;
    hr=dev->GetRenderTarget(0,&oldTarget.p);if(FAILED(hr))return hr;
    hr=dev->CreateRenderTarget(4,4,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target.p,nullptr);
    if(FAILED(hr))return hr;
    hr=dev->CreateOffscreenPlainSurface(4,4,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&readback.p,nullptr);
    if(FAILED(hr))return hr;
    // This runs on a dedicated device, never the game. Explicitly configure
    // a small render target and restore the old target before returning.
    hr=dev->SetRenderTarget(0,target.p);if(FAILED(hr))return hr;
    auto run=[&]()->HRESULT{
        D3DVIEWPORT9 vp{0,0,4,4,0,1};
        HRESULT r=dev->SetViewport(&vp);if(FAILED(r))return r;
        for(auto s:std::array<std::pair<D3DRENDERSTATETYPE,DWORD>,7>{{
            {D3DRS_ZENABLE,FALSE},{D3DRS_ZWRITEENABLE,FALSE},
            {D3DRS_ALPHABLENDENABLE,FALSE},{D3DRS_ALPHATESTENABLE,FALSE},
            {D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_SRGBWRITEENABLE,FALSE},
            {D3DRS_COLORWRITEENABLE,15}}}){
            r=dev->SetRenderState(s.first,s.second);if(FAILED(r))return r;
        }
        r=dev->SetFVF(D3DFVF_XYZ);if(FAILED(r))return r;
        r=dev->SetVertexShader(nullptr);if(FAILED(r))return r;
        r=dev->SetPixelShader(nullptr);if(FAILED(r))return r;
        const Float4 originalVS{0.125f,0.25f,0.5f,1},originalPS{0.5f,0.25f,0.125f,1};
        r=dev->SetVertexShaderConstantF(0,originalVS.data(),1);if(FAILED(r))return r;
        r=dev->SetPixelShaderConstantF(1,originalPS.data(),1);if(FAILED(r))return r;
        PassInputs in;in.vs[0]={0,0,0,0};in.ps[0]={1,0,0,1};in.vsValid.set(0);in.psValid.set(0);
        const std::array<BindingOp,2> ops{{
            {BindingKind::FloatBank,1,0,1,0},{BindingKind::FloatBank,2,1,1,0}}};
        bool attempted=false,restored=false;
        PassInputs missing=in;missing.psValid.reset(0);
        r=ExecuteBoundPass(dev,vs.p,ps.p,ops,missing,[](){return E_FAIL;},attempted,restored);
        if(SUCCEEDED(r)||attempted||!restored)return E_FAIL;
        r=dev->Clear(0,nullptr,D3DCLEAR_TARGET,0xff000000,1,0);if(FAILED(r))return r;
        r=dev->BeginScene();if(FAILED(r))return r;
        // Synthetic fixture with the same native geometry record ABI.
        // The 17,140 original-derived records are validated separately
        // offline, without distributing owner assets to a public runner.
        const std::array<float,24> vertices{
            -1,-1,0.5f,1,0,0,1,0,
            -1, 3,0.5f,1,0,0,1,1,
             3,-1,0.5f,1,0,0,1,2};
        const std::array<uint16_t,3> index{0,1,2};
        GeometryIdentity id;id.model=1;id.sourceOffset=100;id.source[0]=1;
        std::vector<uint8_t> record(64+12+sizeof(vertices)+sizeof(index));
        std::memcpy(record.data(),"HSM3GEO1",8);
        std::memcpy(record.data()+8,id.source.data(),32);
        const uint32_t fields[]{id.model,id.sourceOffset,3,3,32,3};
        const uint8_t sourceDecl[]{2,0,0,12,16,10,0,16,0,5,0,0};
        std::memcpy(record.data()+40,fields,sizeof(fields));
        std::memcpy(record.data()+64,sourceDecl,sizeof(sourceDecl));
        std::memcpy(record.data()+76,vertices.data(),sizeof(vertices));
        std::memcpy(record.data()+76+sizeof(vertices),index.data(),sizeof(index));
        NativeGeometry geometry;
        if(!Digest(record,id.payload)){dev->EndScene();return E_FAIL;}
        const std::span<const DWORD> code(static_cast<const DWORD*>(vsCode.p->GetBufferPointer()),
                                         vsCode.p->GetBufferSize()/4);
        auto wrong=id;wrong.payload[0]^=1;
        if(SUCCEEDED(geometry.Upload(dev,record,wrong,code,false))){dev->EndScene();return E_FAIL;}
        r=geometry.Upload(dev,record,id,code,false);
        if(FAILED(r)){dev->EndScene();return r;}
        // Use a distinct, non-null baseline. Offsets/stride queried on
        // a null stream are not a useful witness of stream restoration.
        Ref<IDirect3DVertexBuffer9> baselineVB;Ref<IDirect3DIndexBuffer9> baselineIB;
        r=dev->CreateVertexBuffer(128,D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&baselineVB.p,nullptr);
        if(SUCCEEDED(r))r=dev->CreateIndexBuffer(16,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_MANAGED,&baselineIB.p,nullptr);
        if(SUCCEEDED(r))r=dev->SetStreamSource(0,baselineVB.p,0,12);
        if(SUCCEEDED(r))r=dev->SetIndices(baselineIB.p);
        if(SUCCEEDED(r))r=dev->SetStreamSourceFreq(0,1);
        if(FAILED(r)){std::cout<<"SM3_GEOMETRY_BASELINE hr="<<std::hex<<r<<std::dec<<"\n";dev->EndScene();return r;}
        Ref<IDirect3DVertexDeclaration9> oldDeclaration;
        Ref<IDirect3DVertexBuffer9> oldVB;Ref<IDirect3DIndexBuffer9> oldIB;
        UINT oldOffset=0,oldStride=0,oldFreq=0;
        r=dev->GetVertexDeclaration(&oldDeclaration.p);
        if(SUCCEEDED(r))r=dev->GetStreamSource(0,&oldVB.p,&oldOffset,&oldStride);
        if(SUCCEEDED(r))r=dev->GetStreamSourceFreq(0,&oldFreq);
        if(SUCCEEDED(r))r=dev->GetIndices(&oldIB.p);
        if(FAILED(r)){dev->EndScene();return r;}
        HRESULT drawHr=E_PENDING;
        r=ExecuteBoundPass(dev,vs.p,ps.p,ops,in,[&](){drawHr=geometry.Draw(dev,id);return drawHr;},attempted,restored);
        std::cout<<"SM3_GEOMETRY_EXEC hr="<<std::hex<<r<<" draw_hr="<<drawHr<<std::dec
                 <<" attempted="<<attempted<<" restored="<<restored<<"\n";
        if(SUCCEEDED(r)){
            Ref<IDirect3DVertexDeclaration9> afterDecl;Ref<IDirect3DVertexBuffer9> afterVB;
            Ref<IDirect3DIndexBuffer9> afterIB;UINT offset=0,stride=0,freq=0;
            r=dev->GetVertexDeclaration(&afterDecl.p);
            if(SUCCEEDED(r))r=dev->GetStreamSource(0,&afterVB.p,&offset,&stride);
            if(SUCCEEDED(r))r=dev->GetStreamSourceFreq(0,&freq);
            if(SUCCEEDED(r))r=dev->GetIndices(&afterIB.p);
            if(SUCCEEDED(r)&&(afterDecl.p!=oldDeclaration.p||afterVB.p!=oldVB.p||
               afterIB.p!=oldIB.p||offset!=oldOffset||stride!=oldStride||freq!=oldFreq)){
                std::cout<<"SM3_GEOMETRY_RESTORE_MISMATCH decl="<<(afterDecl.p==oldDeclaration.p)
                         <<" vb="<<(afterVB.p==oldVB.p)<<" ib="<<(afterIB.p==oldIB.p)
                         <<" offset="<<oldOffset<<"/"<<offset<<" stride="<<oldStride<<"/"<<stride
                         <<" freq="<<oldFreq<<"/"<<freq<<"\n";r=E_FAIL;
            }
        }
        const HRESULT end=dev->EndScene();
        if(FAILED(r)||FAILED(end)||!attempted||!restored)return FAILED(r)?r:FAILED(end)?end:E_FAIL;
        Float4 checkVS{},checkPS{};
        r=dev->GetVertexShaderConstantF(0,checkVS.data(),1);if(FAILED(r))return r;
        r=dev->GetPixelShaderConstantF(1,checkPS.data(),1);if(FAILED(r))return r;
        Ref<IDirect3DVertexShader9> afterVS;Ref<IDirect3DPixelShader9> afterPS;
        r=dev->GetVertexShader(&afterVS.p);if(FAILED(r))return r;
        r=dev->GetPixelShader(&afterPS.p);if(FAILED(r))return r;
        if(checkVS!=originalVS||checkPS!=originalPS||afterVS.p||afterPS.p){
            std::cout<<"SM3_GEOMETRY_SHADER_RESTORE_MISMATCH vs="<<(checkVS==originalVS)<<" ps="<<(checkPS==originalPS)
                     <<" vs_unbound="<<(!afterVS.p)<<" ps_unbound="<<(!afterPS.p)<<"\n";return E_FAIL;
        }
        r=dev->GetRenderTargetData(target.p,readback.p);if(FAILED(r))return r;
        D3DLOCKED_RECT lock{};r=readback.p->LockRect(&lock,nullptr,D3DLOCK_READONLY);if(FAILED(r))return r;
        DWORD pixel=0;
        if(lock.pBits&&lock.Pitch>=16)std::memcpy(&pixel,static_cast<const char*>(lock.pBits)+2*lock.Pitch+8,4);
        const HRESULT unlock=readback.p->UnlockRect();
        if(FAILED(unlock)||pixel!=0xffff0000u){
            std::cout<<"SM3_GEOMETRY_PIXEL_MISMATCH pixel="<<std::hex<<pixel<<" unlock="<<unlock<<std::dec<<"\n";
            return FAILED(unlock)?unlock:E_FAIL;
        }
        std::cout<<"SM3_GEOMETRY_DRAW pixel=0xffff0000 indexed=1 stream_state_restored=1 wrong_digest_rejected=1\n";
        std::cout<<"SM3_PASS_DRAW pixel=0xffff0000 constants_restored=1 shaders_restored=1 missing_input_rejected=1 game_verified=0\n";
        return S_OK;
    };
    hr=run();const HRESULT restore=dev->SetRenderTarget(0,oldTarget.p);
    return FAILED(restore)?restore:hr;
}
}
