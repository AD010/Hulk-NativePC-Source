#pragma once
// Explicit logical Xenos bank -> native D3D9 vertex texture.
// Does not guess original engine registers or hook a draw. The caller owns
// the proven logical register image and must not mutate it during a draw.
#include <d3d9.h>
#include <array>
#include <cstdint>
#include <cstring>

namespace hulkpc::sm3 {
using Float4=std::array<float,4>;
using VertexBank=std::array<Float4,256>;
static_assert(sizeof(VertexBank)==4096);
inline constexpr DWORD BankSampler=D3DVERTEXTEXTURESAMPLER3;

inline Float4 DecodeSigned111110(uint32_t word) noexcept {
    const auto lane=[](uint32_t v,uint32_t sign)->float {
        const int32_t s=(v&sign)?int32_t(v)-int32_t(sign*2):int32_t(v);
        return float(s)/float(sign);
    };
    return {lane(word&2047u,1024u),lane((word>>11)&2047u,1024u),
            lane((word>>22)&1023u,512u),0.0f};
}
inline float Flag(uint32_t bits,unsigned bit) noexcept {
    return bit<32 && ((bits>>bit)&1u)?1.0f:0.0f;
}
inline float FloatMax() noexcept {
    const uint32_t bits=0x7f7fffffu;float v;
    std::memcpy(&v,&bits,sizeof(v));return v;
}

inline HRESULT SupportsVertexBank(IDirect3DDevice9* device) noexcept {
    if(!device)return E_POINTER;
    D3DCAPS9 caps{};D3DDEVICE_CREATION_PARAMETERS create{};
    HRESULT hr=device->GetDeviceCaps(&caps);
    if(FAILED(hr))return hr;
    if(caps.VertexShaderVersion<D3DVS_VERSION(3,0) || caps.MaxTextureWidth<256 ||
       !(caps.VertexTextureFilterCaps&D3DPTFILTERCAPS_MINFPOINT) ||
       !(caps.VertexTextureFilterCaps&D3DPTFILTERCAPS_MAGFPOINT))
        return D3DERR_NOTAVAILABLE;
    hr=device->GetCreationParameters(&create);if(FAILED(hr))return hr;
    IDirect3D9* api=nullptr;hr=device->GetDirect3D(&api);
    if(FAILED(hr)||!api){if(api)api->Release();return FAILED(hr)?hr:E_FAIL;}
    D3DDISPLAYMODE mode{};
    hr=api->GetAdapterDisplayMode(create.AdapterOrdinal,&mode);
    if(SUCCEEDED(hr))hr=api->CheckDeviceFormat(create.AdapterOrdinal,create.DeviceType,
         mode.Format,D3DUSAGE_QUERY_VERTEXTEXTURE,D3DRTYPE_TEXTURE,D3DFMT_A32B32G32R32F);
    api->Release();return hr;
}

// Managed resource for original non-Ex Direct3D9; no DEFAULT-pool Reset
// resource is retained. No GPU bind happens until the caller has all inputs.
inline HRESULT CreateVertexBankTexture(IDirect3DDevice9* device,IDirect3DTexture9** out) noexcept {
    if(!out)return E_POINTER;
    *out=nullptr;HRESULT hr=SupportsVertexBank(device);
    if(FAILED(hr))return hr;
    hr=device->CreateTexture(256,1,1,0,D3DFMT_A32B32G32R32F,D3DPOOL_MANAGED,out,nullptr);
    if(FAILED(hr)||!*out){if(*out){(*out)->Release();*out=nullptr;}return FAILED(hr)?hr:E_FAIL;}
    return hr;
}
inline HRESULT ValidateVertexBankTexture(IDirect3DDevice9* device,IDirect3DTexture9* texture) noexcept {
    if(!device||!texture)return E_POINTER;
    D3DSURFACE_DESC d{};HRESULT hr=texture->GetLevelDesc(0,&d);
    if(FAILED(hr))return hr;
    if(d.Width!=256||d.Height!=1||d.Format!=D3DFMT_A32B32G32R32F||texture->GetLevelCount()!=1)
        return D3DERR_INVALIDCALL;
    IDirect3DDevice9* owner=nullptr;hr=texture->GetDevice(&owner);
    const bool same=owner==device;
    if(owner)owner->Release();
    if(FAILED(hr))return hr;
    return same?S_OK:D3DERR_INVALIDCALL;
}
// Draw-local fallback resource, never aliases a texture from the game.
// Explicit caller-provided scratch resources must still be device-owned.
class VertexBankResource {
    IDirect3DTexture9* owned_{};
public:
    VertexBankResource()=default;
    VertexBankResource(const VertexBankResource&)=delete;
    VertexBankResource& operator=(const VertexBankResource&)=delete;
    ~VertexBankResource(){if(owned_)owned_->Release();}
    HRESULT Acquire(IDirect3DDevice9* device,IDirect3DTexture9* provided,
                    IDirect3DTexture9*& result) noexcept {
        result=nullptr;
        if(owned_)return D3DERR_INVALIDCALL;
        if(!provided){
            const HRESULT hr=CreateVertexBankTexture(device,&owned_);
            if(FAILED(hr))return hr;
            provided=owned_;
        }
        const HRESULT hr=ValidateVertexBankTexture(device,provided);
        if(SUCCEEDED(hr))result=provided;
        return hr;
    }
};
inline HRESULT UploadVertexBank(IDirect3DTexture9* texture,const VertexBank& bank) noexcept {
    if(!texture)return E_POINTER;
    D3DSURFACE_DESC desc{};HRESULT hr=texture->GetLevelDesc(0,&desc);
    if(FAILED(hr))return hr;
    if(desc.Width!=256||desc.Height!=1||desc.Format!=D3DFMT_A32B32G32R32F||
       texture->GetLevelCount()!=1)return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT rect{};hr=texture->LockRect(0,&rect,nullptr,0);
    if(FAILED(hr))return hr;
    if(!rect.pBits||rect.Pitch<int(sizeof(bank))) {
        const HRESULT unlock=texture->UnlockRect(0);return FAILED(unlock)?unlock:E_FAIL;
    }
    std::memcpy(rect.pBits,bank.data(),sizeof(bank));
    return texture->UnlockRect(0);
}

// Explicitly scoped binding: capture the original vertex sampler and every
// changed state before mutation. Roll back on failure; no pixel sampler edits.
// Caller must exclude state-block recording and hold the device alive.
class ScopedVertexBank {
    static constexpr std::array<D3DSAMPLERSTATETYPE,6> states{
        D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,
        D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE};
    static constexpr std::array<DWORD,6> desired{
        D3DTADDRESS_CLAMP,D3DTADDRESS_CLAMP,D3DTEXF_POINT,
        D3DTEXF_POINT,D3DTEXF_NONE,0};
    IDirect3DDevice9* device_{};
    IDirect3DBaseTexture9* old_{};
    std::array<DWORD,6> values_{};
    bool active_{};
    HRESULT rollbackError_=S_OK;
public:
    ScopedVertexBank()=default;
    ScopedVertexBank(const ScopedVertexBank&)=delete;
    ScopedVertexBank& operator=(const ScopedVertexBank&)=delete;
    ~ScopedVertexBank(){Restore();}
    HRESULT Restore() noexcept {
        if(!active_)return rollbackError_;
        HRESULT result=device_->SetTexture(BankSampler,old_);
        for(size_t i=0;i<states.size();++i) {
            HRESULT hr=device_->SetSamplerState(BankSampler,states[i],values_[i]);
            if(FAILED(hr)&&SUCCEEDED(result))result=hr;
        }
        if(old_)old_->Release();
        old_=nullptr;device_=nullptr;active_=false;rollbackError_=result;return result;
    }
    HRESULT Bind(IDirect3DDevice9* device,IDirect3DTexture9* bank) noexcept {
        if(active_||!device||!bank)return D3DERR_INVALIDCALL;
        if(FAILED(rollbackError_))return rollbackError_;
        HRESULT hr=ValidateVertexBankTexture(device,bank);
        if(FAILED(hr))return hr;
        hr=device->GetTexture(BankSampler,&old_);
        if(FAILED(hr)){if(old_)old_->Release();old_=nullptr;return hr;}
        for(size_t i=0;i<states.size();++i) {
            hr=device->GetSamplerState(BankSampler,states[i],&values_[i]);
            if(FAILED(hr)){if(old_)old_->Release();old_=nullptr;return hr;}
        }
        device_=device;active_=true;
        hr=device->SetTexture(BankSampler,bank);
        if(SUCCEEDED(hr))for(size_t i=0;i<states.size();++i) {
            hr=device->SetSamplerState(BankSampler,states[i],desired[i]);
            if(FAILED(hr))break;
        }
        if(FAILED(hr)){const HRESULT rollback=Restore();return FAILED(rollback)?rollback:hr;}
        return S_OK;
    }
};
}
