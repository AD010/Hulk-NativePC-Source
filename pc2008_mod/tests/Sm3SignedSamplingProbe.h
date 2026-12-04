#pragma once
// Isolated D3D9 HAL sampling test. No retail game state is changed.
// All four source FP16 lanes have distinct signs/values. Encode them
// into an ordinary UNORM target so a clamped or swapped lane fails.
#include <d3dcompiler.h>
namespace hulkpc::sm3 {
inline bool ProbeSignedFp16Sampling(IDirect3DDevice9* d,unsigned& samples){
    samples=0;if(!d)return false;
    IDirect3DTexture9* t=nullptr;
    HRESULT hr=d->CreateTexture(2,1,1,0,D3DFMT_A16B16G16R16F,D3DPOOL_MANAGED,&t,nullptr);
    ComPtr<IDirect3DTexture9> tex(t);if(FAILED(hr)||!tex)return false;
    D3DLOCKED_RECT lock{};
    if(FAILED(tex->LockRect(0,&lock,nullptr,0)))return false;
    const std::array<uint16_t,8> bits{{0xbc00,0xb800,0x3800,0x3c00,
                                     0x3800,0x3c00,0xbc00,0xb800}};
    const bool writable=lock.pBits&&lock.Pitch>=16;
    if(writable)std::memcpy(lock.pBits,bits.data(),sizeof(bits));
    if(FAILED(tex->UnlockRect(0))||!writable)return false;
    IDirect3DSurface9* s=nullptr;hr=d->CreateRenderTarget(1,1,D3DFMT_A8R8G8B8,
        D3DMULTISAMPLE_NONE,0,FALSE,&s,nullptr);
    ComPtr<IDirect3DSurface9> target(s);if(FAILED(hr)||!target)return false;
    s=nullptr;hr=d->CreateOffscreenPlainSurface(1,1,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&s,nullptr);
    ComPtr<IDirect3DSurface9> readback(s);if(FAILED(hr)||!readback)return false;
    static constexpr char hlsl[]=
        "sampler2D src:register(s0);"
        "float4 main(float2 uv:TEXCOORD0):COLOR0 {return tex2D(src,uv)*0.25+0.5;}";
    ID3DBlob* binary=nullptr;ID3DBlob* errors=nullptr;
    hr=D3DCompile(hlsl,sizeof(hlsl)-1,nullptr,nullptr,nullptr,"main","ps_3_0",
                  D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&binary,&errors);
    ComPtr<ID3DBlob> code(binary),error(errors);
    if(FAILED(hr)||!code||code->GetBufferSize()%4)return false;
    IDirect3DPixelShader9* p=nullptr;hr=d->CreatePixelShader(
        static_cast<const DWORD*>(code->GetBufferPointer()),&p);
    ComPtr<IDirect3DPixelShader9> ps(p);if(FAILED(hr)||!ps)return false;
    // Use the native SM3 programmable vertex pipeline as in world rendering.
    static constexpr char vertexSource[]=
        "struct O {float4 p:POSITION0;float2 uv:TEXCOORD0;};"
        "O main(float3 p:POSITION0,float2 uv:TEXCOORD0){O o;o.p=float4(p,1);o.uv=uv;return o;}";
    binary=nullptr;errors=nullptr;
    hr=D3DCompile(vertexSource,sizeof(vertexSource)-1,nullptr,nullptr,nullptr,"main","vs_3_0",
                  D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&binary,&errors);
    code.reset(binary);error.reset(errors);
    if(FAILED(hr)||!code||code->GetBufferSize()%4)return false;
    IDirect3DVertexShader9* v=nullptr;hr=d->CreateVertexShader(
        static_cast<const DWORD*>(code->GetBufferPointer()),&v);
    ComPtr<IDirect3DVertexShader9> vs(v);if(FAILED(hr)||!vs)return false;
    // The caller owns a fresh isolated probe device, not a game device.
    if(FAILED(d->SetDepthStencilSurface(nullptr))||FAILED(d->SetRenderTarget(0,target.get())))return false;
    const D3DVIEWPORT9 vp{0,0,1,1,0.f,1.f};
    if(FAILED(d->SetViewport(&vp))||FAILED(d->SetVertexShader(vs.get()))||
       FAILED(d->SetFVF(D3DFVF_XYZ|D3DFVF_TEX1))||FAILED(d->SetPixelShader(ps.get()))||
       FAILED(d->SetTexture(0,tex.get())))return false;
    for(const auto state:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,
                          D3DRS_ALPHATESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_SCISSORTESTENABLE,
                          D3DRS_DITHERENABLE})
        if(FAILED(d->SetRenderState(state,0)))return false;
    if(FAILED(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE))||
       FAILED(d->SetRenderState(D3DRS_COLORWRITEENABLE,15))||
       FAILED(d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP))||
       FAILED(d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP))||
       FAILED(d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,0))||
       FAILED(d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE)))return false;
    const std::array<float,3> u{{0.25f,0.75f,0.5f}};
    const std::array<std::array<float,4>,3> expected{{{{-1,-0.5f,0.5f,1}},
        {{0.5f,1,-1,-0.5f}},{{-0.25f,0.25f,-0.25f,0.25f}}}};
    struct Vertex{float x,y,z,u,v;};
    for(unsigned i=0;i<u.size();++i){
        const DWORD filter=i==2?D3DTEXF_LINEAR:D3DTEXF_POINT;
        if(FAILED(d->SetSamplerState(0,D3DSAMP_MINFILTER,filter))||
           FAILED(d->SetSamplerState(0,D3DSAMP_MAGFILTER,filter)))return false;
        const Vertex quad[]{{-3,-3,.5f,u[i],.5f},{3,-3,.5f,u[i],.5f},
                            {-3,3,.5f,u[i],.5f},{3,3,.5f,u[i],.5f}};
        if(FAILED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0))||FAILED(d->BeginScene()))return false;
        hr=d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
        const HRESULT end=d->EndScene();if(FAILED(hr)||FAILED(end))return false;
        if(FAILED(d->GetRenderTargetData(target.get(),readback.get()))||
           FAILED(readback->LockRect(&lock,nullptr,D3DLOCK_READONLY)))return false;
        DWORD pixel=0;const bool readable=lock.pBits&&lock.Pitch>=4;
        if(readable)std::memcpy(&pixel,lock.pBits,4);
        if(FAILED(readback->UnlockRect())||!readable)return false;
        const std::array<unsigned,4> shifts{{16,8,0,24}};
        for(unsigned lane=0;lane<4;++lane){
            const float want=(expected[i][lane]*.25f+.5f)*255.f;
            if(std::fabs(float((pixel>>shifts[lane])&255)-want)>1.5f)return false;
        }
        ++samples;
    }
    return true;
}
}
