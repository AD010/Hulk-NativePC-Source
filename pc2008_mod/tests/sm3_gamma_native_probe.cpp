#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "Sm3NativeBank.h"
#include <iostream>
namespace sm=hulkpc::sm3;
namespace fs=std::filesystem;
int wmain(int argc,wchar_t** argv){
    if(argc!=4)return 1;
    const fs::path base(argv[1]),file(argv[2]);
    sm::NativeShaderBank bank;
    if(!bank.Open(base/L"programs",base/L"HSM3ABI1.bin")||
       !bank.OpenGammaBank(file,argv[3])||bank.Gamma().Rows().size()!=98)return 2;
    auto rows=bank.Gamma().Rows();
    if(bank.OpenGammaBank(file,L"0000000000000000000000000000000000000000000000000000000000000000")||
       bank.Gamma().Rows().size()!=98)return 3;
    sm::ComPtr<IDirect3D9> api(Direct3DCreate9(D3D_SDK_VERSION));
    if(!api)return 4;
    HWND window=CreateWindowExW(0,L"STATIC",L"Hulk gamma probe",WS_POPUP,
        0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 5;
    struct Window {HWND h;~Window(){DestroyWindow(h);}} cleanup{window};
    sm::ComPtr<IDirect3DDevice9> dev;
    D3DDEVTYPE chosen=D3DDEVTYPE_HAL;
    for(auto type:{D3DDEVTYPE_HAL,D3DDEVTYPE_REF,D3DDEVTYPE_NULLREF}){
        D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow=window;pp.BackBufferWidth=64;pp.BackBufferHeight=64;
        pp.BackBufferFormat=D3DFMT_UNKNOWN;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
        IDirect3DDevice9* raw=nullptr;
        HRESULT hr=api->CreateDevice(D3DADAPTER_DEFAULT,type,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&raw);
        dev.reset(raw);if(SUCCEEDED(hr)&&dev){chosen=type;break;}dev.reset();
    }
    if(!dev)return 6;
    unsigned created=0;
    for(const auto& r:bank.Gamma().Rows()){
        auto* p=bank.Gamma().Find(r.effect,r.ordinal,r.mask,r.alpha!=0);
        if(p!=&r||FAILED(bank.WarmGamma(dev.get(),r)))break;
        ++created;
    }
    bool cacheOk=bank.CacheSize()==98;
    if(created==98){
        const auto& r=bank.Gamma().Rows().front();
        cacheOk=cacheOk&&SUCCEEDED(bank.WarmGamma(dev.get(),r))&&bank.CacheSize()==98;
        sm::PassInputs missing{};
        bool attempted=true,restored=false;unsigned draws=0;
        HRESULT hr=bank.Execute(dev.get(),r.effect,r.ordinal,r.alpha!=0,true,missing,
            [&](){++draws;return S_OK;},attempted,restored,static_cast<uint16_t>(r.mask));
        cacheOk=cacheOk&&FAILED(hr)&&!attempted&&restored&&!draws;
    }
    bank.Clear();
    std::cout<<"SM3_GAMMA_OBJECTS created="<<created<<" expected=98 cache="<<cacheOk
             <<" device_type="<<unsigned(chosen)<<" game_verified=0\n";
    return created==98&&cacheOk?0:7;
}
