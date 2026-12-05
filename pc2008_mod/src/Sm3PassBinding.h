#pragma once
// Native SM3 pass binding executor. Caller must authenticate the pass and
// supply original engine values, texture/sampler state and converted streams.
// Never substitutes a missing input with zero; never hooks a draw by itself.
#include <windows.h>
#include "Sm3VertexBank.h"
#include "Sm3DrawTransaction.h"
#include "Sm3DriverStateScope.h"
#include <bitset>
#include <span>
#include <vector>
#include <cmath>
#include <utility>

namespace hulkpc::sm3 {
enum class BindingKind : uint32_t {
    FloatBank=1, VertexBankTexture=2, BoolBit=3, SwapBit=4, SpecBit=5,
    TextureDimensions=6, FloatMaxBits=7, AlphaThreshold=8,
    XenosHalfPixel=9, CrossHalfPixel=10, Texture1D=11, Texture2D=12, TextureCube=13
};
struct BindingOp {
    BindingKind kind;
    uint32_t stage; // 1=VS, 2=PS
    uint32_t reg;   // physical register or stage-local sampler
    uint32_t count;
    uint32_t source; // logical register, source sampler or bit
};
struct TextureInput {
    IDirect3DBaseTexture9* texture{};
    // All native sampler states are explicit witnesses supplied by the
    // caller. Index 0 corresponds to D3DSAMP_ADDRESSU (1).
    std::array<DWORD,13> sampler{};
    bool valid{};
};
struct PassInputs {
    VertexBank vs{},ps{};
    std::bitset<256> vsValid,psValid;
    std::array<TextureInput,4> vertexTextures{};
    std::array<TextureInput,16> pixelTextures{};
    uint32_t booleans{},swap{},spec{};
    bool booleansValid{},swapValid{},specValid{};
    Float4 xenosHalfPixel{},crossHalfPixel{};
    bool xenosHalfPixelValid{},crossHalfPixelValid{};
    float alphaThreshold{};
    bool alphaThresholdValid{};
    // Optional caller-owned scratch texture, never an original game asset.
    // If absent, the executor creates a private draw-local managed texture.
    IDirect3DTexture9* vertexBankTexture{};
};
inline bool Range(unsigned start,unsigned count,unsigned limit) noexcept {
    return count&&start<limit&&count<=limit-start;
}
inline bool HasRange(const std::bitset<256>& valid,unsigned start,unsigned count) noexcept {
    if(!Range(start,count,256))return false;
    for(unsigned i=start;i<start+count;++i)if(!valid.test(i))return false;
    return true;
}
inline const TextureInput* Texture(const PassInputs& p,unsigned stage,unsigned slot) noexcept {
    if(stage==1)return slot<p.vertexTextures.size()?&p.vertexTextures[slot]:nullptr;
    if(stage==2)return slot<p.pixelTextures.size()?&p.pixelTextures[slot]:nullptr;
    return nullptr;
}
inline HRESULT Level0(const TextureInput* t,D3DSURFACE_DESC& desc) noexcept {
    if(!t||!t->valid||!t->texture||t->texture->GetType()!=D3DRTYPE_TEXTURE)return D3DERR_INVALIDCALL;
    return static_cast<IDirect3DTexture9*>(t->texture)->GetLevelDesc(0,&desc);
}
inline bool IsTexture(BindingKind k) noexcept {
    return k==BindingKind::Texture1D||k==BindingKind::Texture2D||k==BindingKind::TextureCube;
}
inline HRESULT ValidateBindings(std::span<const BindingOp> ops,const PassInputs& in) noexcept {
    if(ops.empty()||ops.size()>512)return D3DERR_INVALIDCALL;
    std::bitset<256> vs,ps;
    std::bitset<16> vtex,ptex;
    for(const auto& op:ops){
        const auto k=op.kind;
        if(op.stage!=1&&op.stage!=2)return D3DERR_INVALIDCALL;
        const bool vertex=op.stage==1;
        const bool texture=IsTexture(k)||k==BindingKind::VertexBankTexture;
        const unsigned limit=texture?(vertex?4u:16u):(vertex?256u:224u);
        if(!Range(op.reg,op.count,limit))return D3DERR_INVALIDCALL;
        for(unsigned i=op.reg;i<op.reg+op.count;++i){
            if(texture){auto& used=vertex?vtex:ptex;if(used.test(i))return D3DERR_INVALIDCALL;used.set(i);}
            else {auto& used=vertex?vs:ps;if(used.test(i))return D3DERR_INVALIDCALL;used.set(i);}
        }
        if(k==BindingKind::FloatBank){
            if(!HasRange(vertex?in.vsValid:in.psValid,op.source,op.count))return D3DERR_INVALIDCALL;
            continue;
        }
        if(op.count!=1)return D3DERR_INVALIDCALL;
        switch(k){
        case BindingKind::VertexBankTexture:
            if(!vertex||op.reg!=3||op.source||!in.vsValid.all())return D3DERR_INVALIDCALL;
            break;
        case BindingKind::BoolBit:case BindingKind::SwapBit:case BindingKind::SpecBit:
            if(op.source>=32||!(k==BindingKind::BoolBit?in.booleansValid:k==BindingKind::SwapBit?in.swapValid:in.specValid))return D3DERR_INVALIDCALL;
            break;
        case BindingKind::AlphaThreshold:
            if(vertex||!in.alphaThresholdValid||!std::isfinite(in.alphaThreshold))return D3DERR_INVALIDCALL;
            break;
        case BindingKind::XenosHalfPixel:case BindingKind::CrossHalfPixel:
            if(!vertex||!(k==BindingKind::XenosHalfPixel?in.xenosHalfPixelValid:in.crossHalfPixelValid))return D3DERR_INVALIDCALL;
            break;
        case BindingKind::FloatMaxBits:if(vertex)return D3DERR_INVALIDCALL;break;
        case BindingKind::TextureDimensions:{
            D3DSURFACE_DESC d{};
            if(FAILED(Level0(Texture(in,op.stage,op.source),d))||!d.Width||!d.Height)return D3DERR_INVALIDCALL;
            break;}
        case BindingKind::Texture1D:case BindingKind::Texture2D:case BindingKind::TextureCube:{
            const auto* t=Texture(in,op.stage,op.source);
            if(!t||!t->valid||!t->texture)return D3DERR_INVALIDCALL;
            if(k==BindingKind::TextureCube){
                if(t->texture->GetType()!=D3DRTYPE_CUBETEXTURE)return D3DERR_INVALIDCALL;
            }else{
                D3DSURFACE_DESC d{};
                if(FAILED(Level0(t,d))||(k==BindingKind::Texture1D&&d.Height!=1))return D3DERR_INVALIDCALL;
            }
            break;}
        default:return D3DERR_INVALIDCALL;
        }
    }
    return S_OK;
}
inline HRESULT SetFloat(IDirect3DDevice9* d,unsigned stage,unsigned reg,const Float4* values,unsigned count) noexcept {
    return stage==1?d->SetVertexShaderConstantF(reg,values->data(),count):
                    d->SetPixelShaderConstantF(reg,values->data(),count);
}
// Caller excludes state-block recording and holds the device and all inputs
// alive. Execute only once per verified pass; a failed rollback is fatal to
// the experimental route. No fallback draw after an attempted draw.
template<class Draw>
HRESULT ExecuteBoundPass(IDirect3DDevice9* d,IDirect3DVertexShader9* vs,IDirect3DPixelShader9* ps,
                         std::span<const BindingOp> ops,const PassInputs& in,
                         Draw&& draw,bool& drawAttempted,bool& restored) noexcept {
    drawAttempted=false;restored=false;
    if(!d||!vs||!ps){restored=true;return E_POINTER;}
    HRESULT hr=ValidateBindings(ops,in);if(FAILED(hr)){restored=true;return hr;}
    // Keep the real snapshot, temporary bindings, submission and
    // restoration isolated from all original-PC enhancement hooks.
    DriverStateScope driverScope(d);
    VertexBankResource bankResource;
    IDirect3DTexture9* bankTexture=nullptr;
    for(const auto& op:ops)if(op.kind==BindingKind::VertexBankTexture){
        hr=bankResource.Acquire(d,in.vertexBankTexture,bankTexture);
        if(FAILED(hr)){restored=true;return hr;}
        break;
    }
    IDirect3DStateBlock9* state=nullptr;
    hr=d->CreateStateBlock(D3DSBT_ALL,&state);
    if(FAILED(hr)||!state){if(state)state->Release();restored=true;return FAILED(hr)?hr:E_FAIL;}
    ScopedVertexBank bank;
    auto prepare=[&]() -> HRESULT {
        hr=d->SetVertexShader(vs);
        if(SUCCEEDED(hr))hr=d->SetPixelShader(ps);
        for(const auto& op:ops){
            if(FAILED(hr))break;
            const auto k=op.kind;const bool vertex=op.stage==1;
            Float4 value{};
            if(k==BindingKind::FloatBank){
                hr=SetFloat(d,op.stage,op.reg,(vertex?in.vs:in.ps).data()+op.source,op.count);
                continue;
            }
            if(k==BindingKind::VertexBankTexture){
                hr=UploadVertexBank(bankTexture,in.vs);
                if(SUCCEEDED(hr))hr=bank.Bind(d,bankTexture);
                continue;
            }
            if(IsTexture(k)){
                const auto* t=Texture(in,op.stage,op.source);
                const DWORD sampler=op.reg+(vertex?D3DVERTEXTEXTURESAMPLER0:0);
                hr=d->SetTexture(sampler,t->texture);
                for(unsigned i=0;SUCCEEDED(hr)&&i<t->sampler.size();++i)
                    hr=d->SetSamplerState(sampler,static_cast<D3DSAMPLERSTATETYPE>(i+1),t->sampler[i]);
                continue;
            }
            switch(k){
            case BindingKind::BoolBit:value[0]=Flag(in.booleans,op.source);break;
            case BindingKind::SwapBit:value[0]=Flag(in.swap,op.source);break;
            case BindingKind::SpecBit:value[0]=Flag(in.spec,op.source);break;
            case BindingKind::FloatMaxBits:value[0]=FloatMax();break;
            case BindingKind::AlphaThreshold:value[0]=in.alphaThreshold;break;
            case BindingKind::XenosHalfPixel:value=in.xenosHalfPixel;break;
            case BindingKind::CrossHalfPixel:value=in.crossHalfPixel;break;
            case BindingKind::TextureDimensions:{
                D3DSURFACE_DESC desc{};hr=Level0(Texture(in,op.stage,op.source),desc);
                value={float(desc.Width),float(desc.Height),0,0};break;}
            default:hr=D3DERR_INVALIDCALL;break;
            }
            if(SUCCEEDED(hr))hr=SetFloat(d,op.stage,op.reg,&value,1);
        }
        return hr;
    };
    // The callback may allocate while authenticating/rebinding geometry.
    // Catch before crossing this noexcept boundary and always restore.
    return RunDrawTransaction(static_cast<HRESULT>(E_FAIL),[](HRESULT x)noexcept{return FAILED(x);},
        prepare,std::forward<Draw>(draw),[&]()noexcept{return bank.Restore();},
        [&]()noexcept{const HRESULT result=state->Apply();state->Release();return result;},
        drawAttempted,restored);
}
}
