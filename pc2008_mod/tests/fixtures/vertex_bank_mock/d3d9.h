#pragma once
#include <cstdint>
#include <cstddef>
#include <array>
using HRESULT=int32_t;using DWORD=uint32_t;using UINT=unsigned;
constexpr HRESULT S_OK=0,E_FAIL=-1,E_POINTER=-2,D3DERR_INVALIDCALL=-3,D3DERR_NOTAVAILABLE=-4;
inline bool FAILED(HRESULT x){return x<0;}inline bool SUCCEEDED(HRESULT x){return x>=0;}
constexpr DWORD D3DVERTEXTEXTURESAMPLER3=260,D3DVERTEXTEXTURESAMPLER0=257,D3DSBT_ALL=1,D3DRTYPE_CUBETEXTURE=5,D3DPTFILTERCAPS_MINFPOINT=1,D3DPTFILTERCAPS_MAGFPOINT=2,D3DUSAGE_QUERY_VERTEXTEXTURE=1,D3DRTYPE_TEXTURE=3,D3DFMT_A32B32G32R32F=116,D3DPOOL_MANAGED=1;
constexpr DWORD D3DVS_VERSION(unsigned a,unsigned b){return 0xfffe0000|(a<<8)|b;}
enum D3DSAMPLERSTATETYPE{D3DSAMP_ADDRESSU=1,D3DSAMP_ADDRESSV,D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER,D3DSAMP_MIPFILTER,D3DSAMP_SRGBTEXTURE};
constexpr DWORD D3DTADDRESS_CLAMP=3,D3DTEXF_POINT=1,D3DTEXF_NONE=0;
struct D3DCAPS9{DWORD VertexShaderVersion{},MaxTextureWidth{},VertexTextureFilterCaps{};};
struct D3DDEVICE_CREATION_PARAMETERS{unsigned AdapterOrdinal{},DeviceType{};};
struct D3DDISPLAYMODE{DWORD Format{};};
struct D3DSURFACE_DESC{unsigned Width{},Height{};DWORD Format{};};
struct D3DLOCKED_RECT{int Pitch{};void* pBits{};};
struct IDirect3D9{unsigned refs=1;void Release(){--refs;} HRESULT GetAdapterDisplayMode(unsigned,D3DDISPLAYMODE*){return S_OK;} HRESULT CheckDeviceFormat(unsigned,unsigned,DWORD,DWORD,DWORD,DWORD){return S_OK;}};
struct IDirect3DDevice9;
struct IDirect3DBaseTexture9{unsigned refs=1;void AddRef(){++refs;} void Release(){--refs;} DWORD GetType(){return D3DRTYPE_TEXTURE;}};
struct IDirect3DTexture9:IDirect3DBaseTexture9{IDirect3DDevice9* owner{};D3DSURFACE_DESC desc{256,1,D3DFMT_A32B32G32R32F};unsigned levels=1,locks=0;std::array<unsigned char,4096> bytes{};HRESULT GetLevelDesc(unsigned,D3DSURFACE_DESC* x){*x=desc;return S_OK;}unsigned GetLevelCount(){return levels;}HRESULT GetDevice(IDirect3DDevice9** x);HRESULT LockRect(unsigned,D3DLOCKED_RECT* r,void*,unsigned){++locks;r->Pitch=4096;r->pBits=bytes.data();return S_OK;}HRESULT UnlockRect(unsigned){return S_OK;}};
struct IDirect3DVertexShader9{};struct IDirect3DPixelShader9{};
struct IDirect3DStateBlock9{IDirect3DDevice9* device{};IDirect3DBaseTexture9* texture{};std::array<DWORD,7> samplers{};unsigned refs=0;void Release(){--refs;} HRESULT Apply();};
struct IDirect3DDevice9{unsigned refs=1,creates=0,calls=0,fail1=0,fail2=0;bool failCreate=false,nullCreate=false;IDirect3D9 api;IDirect3DStateBlock9 state;unsigned stateCreates=0,stateApplies=0;IDirect3DTexture9 scratch;IDirect3DBaseTexture9* bound{};std::array<DWORD,7> samplers{0,10,11,12,13,14,15};void Release(){--refs;}HRESULT CreateStateBlock(DWORD,IDirect3DStateBlock9** out){++stateCreates;state={this,bound,samplers,1};*out=&state;return S_OK;} HRESULT SetVertexShader(IDirect3DVertexShader9*){return S_OK;} HRESULT SetPixelShader(IDirect3DPixelShader9*){return S_OK;} HRESULT SetVertexShaderConstantF(unsigned,const float*,unsigned){return S_OK;} HRESULT SetPixelShaderConstantF(unsigned,const float*,unsigned){return S_OK;} HRESULT GetDeviceCaps(D3DCAPS9* c){*c={D3DVS_VERSION(3,0),256,3};return S_OK;}HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS*){return S_OK;}HRESULT GetDirect3D(IDirect3D9** a){++api.refs;*a=&api;return S_OK;}HRESULT CreateTexture(unsigned,unsigned,unsigned,DWORD,DWORD,DWORD,IDirect3DTexture9** x,void*){++creates;scratch.owner=this;scratch.refs=1;*x=nullCreate?nullptr:&scratch;return failCreate?E_FAIL:S_OK;}HRESULT GetTexture(DWORD,IDirect3DBaseTexture9** x){*x=bound;if(bound)bound->AddRef();return S_OK;}HRESULT GetSamplerState(DWORD,D3DSAMPLERSTATETYPE s,DWORD* x){*x=samplers[s];return S_OK;}bool fail(){++calls;return calls==fail1||calls==fail2;}HRESULT SetTexture(DWORD,IDirect3DBaseTexture9* x){if(fail())return E_FAIL;bound=x;return S_OK;}HRESULT SetSamplerState(DWORD,D3DSAMPLERSTATETYPE s,DWORD x){if(fail())return E_FAIL;samplers[s]=x;return S_OK;}};
inline HRESULT IDirect3DTexture9::GetDevice(IDirect3DDevice9** x){*x=owner;if(owner)++owner->refs;return S_OK;}

inline HRESULT IDirect3DStateBlock9::Apply(){++device->stateApplies;device->bound=texture;device->samplers=samplers;return S_OK;}
