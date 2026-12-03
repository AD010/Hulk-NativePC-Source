// Owner-only bank probe. Requires a private verified programs directory.
// Shader object creation is not proof of draw correctness or game parity.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Sm3VertexBank.h"
#include "Sm3PassProbe.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace fs=std::filesystem;
namespace sm=hulkpc::sm3;

static bool cpu_tests(){
    const auto n=sm::DecodeSigned111110(1024u|(1024u<<11)|(512u<<22));
    const auto m=sm::DecodeSigned111110(0xffffffffu);
    uint32_t max=0;const float value=sm::FloatMax();std::memcpy(&max,&value,4);
    return n==sm::Float4{-1,-1,-1,0} && m==sm::Float4{-1.0f/1024,-1.0f/1024,-1.0f/512,0} &&
           max==0x7f7fffffu && sm::Flag(0x80000000u,31)==1 && sm::Flag(0xffffffffu,32)==0;
}
static bool load(const fs::path& path,std::vector<DWORD>& out){
    auto n=fs::file_size(path);
    if(n<12||n>524288||n%4)return false;
    out.resize(static_cast<size_t>(n/4));
    std::ifstream f(path,std::ios::binary);
    return bool(f.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(n)));
}
static HRESULT bank_test(IDirect3DDevice9* dev){
    IDirect3DTexture9* texture=nullptr;
    HRESULT hr=sm::CreateVertexBankTexture(dev,&texture);
    if(FAILED(hr))return hr;
    sm::VertexBank bank{};
    for(unsigned i=0;i<256;++i)bank[i]={float(i),float(i)+0.25f,-float(i),sm::FloatMax()};
    hr=sm::UploadVertexBank(texture,bank);
    if(SUCCEEDED(hr)){
        D3DLOCKED_RECT r{};
        hr=texture->LockRect(0,&r,nullptr,D3DLOCK_READONLY);
        if(SUCCEEDED(hr)){
            const bool eq=r.pBits&&r.Pitch>=4096&&!std::memcmp(r.pBits,bank.data(),sizeof(bank));
            const HRESULT unlock=texture->UnlockRect(0);
            hr=!eq?E_FAIL:unlock;
        }
    }
    if(SUCCEEDED(hr)){
        IDirect3DBaseTexture9 *before=nullptr,*after=nullptr;
        DWORD old=0,now=0;
        hr=dev->GetTexture(sm::BankSampler,&before);
        if(SUCCEEDED(hr))hr=dev->GetSamplerState(sm::BankSampler,D3DSAMP_MINFILTER,&old);
        if(SUCCEEDED(hr)){
            sm::ScopedVertexBank binding;
            hr=binding.Bind(dev,texture);
            if(SUCCEEDED(hr))hr=binding.Restore();
        }
        if(SUCCEEDED(hr))hr=dev->GetTexture(sm::BankSampler,&after);
        if(SUCCEEDED(hr))hr=dev->GetSamplerState(sm::BankSampler,D3DSAMP_MINFILTER,&now);
        if(SUCCEEDED(hr)&&(before!=after||old!=now))hr=E_FAIL;
        if(before)before->Release();
        if(after)after->Release();
    }
    texture->Release();return hr;
}

int wmain(int argc,wchar_t** argv){
    if((argc!=2&&argc!=3)||!cpu_tests())return 1;
    if(argc==3&&!sm3probe::Table(argv[2]))return 7;
    const fs::path root(argv[1]);
    std::vector<std::pair<fs::path,bool>> files;
    unsigned vsCount=0,psCount=0;
    for(const auto& f:fs::directory_iterator(root)){
        if(!f.is_regular_file())return 2;
        const auto n=f.path().filename().wstring();
        bool vs=n.ends_with(L".vs_3_0.bin");
        if(!vs&&!n.ends_with(L".ps_3_0.bin"))return 3;
        files.emplace_back(f.path(),vs);
        if(vs)++vsCount;else ++psCount;
    }
    if(vsCount!=2597||psCount!=5194)return 4;
    std::sort(files.begin(),files.end(),[](const auto&a,const auto&b){return a.first<b.first;});
    auto api=Direct3DCreate9(D3D_SDK_VERSION);
    if(!api){std::cout<<"SM3_DEVICE_PROBE unavailable: Direct3DCreate9\n";return 0;}
    HWND window=CreateWindowExW(0,L"STATIC",L"HulkSM3 probe",WS_POPUP,
                               0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window){api->Release();std::cout<<"SM3_DEVICE_PROBE unavailable: window\n";return 0;}
    IDirect3DDevice9* dev=nullptr;D3DDEVTYPE chosen=D3DDEVTYPE_HAL;
    HRESULT last=E_FAIL;
    for(auto type:{D3DDEVTYPE_HAL,D3DDEVTYPE_REF,D3DDEVTYPE_NULLREF}){
        D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow=window;pp.BackBufferWidth=64;pp.BackBufferHeight=64;
        pp.BackBufferFormat=D3DFMT_UNKNOWN;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
        last=api->CreateDevice(D3DADAPTER_DEFAULT,type,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&dev);
        if(SUCCEEDED(last)&&dev){chosen=type;break;}
    }
    if(!dev){DestroyWindow(window);api->Release();std::cout<<"SM3_DEVICE_PROBE unavailable: CreateDevice hr=0x"<<std::hex<<static_cast<unsigned>(last)<<"\n";return 0;}
    std::cout<<"SM3_DEVICE_PROBE device_type="<<unsigned(chosen)<<" software_vertex_processing=1\n";
    unsigned goodVS=0,goodPS=0,bad=0;std::vector<DWORD> bytes;
    for(const auto& f:files){
        if(!load(f.first,bytes)||bytes[0]!=(f.second?0xfffe0300u:0xffff0300u)){
            ++bad;continue;
        }
        HRESULT hr=E_FAIL;
        if(f.second){
            IDirect3DVertexShader9* s=nullptr;hr=dev->CreateVertexShader(bytes.data(),&s);
            if(SUCCEEDED(hr)&&s){++goodVS;s->Release();}else{++bad;if(s)s->Release();}
        }else{
            IDirect3DPixelShader9* s=nullptr;hr=dev->CreatePixelShader(bytes.data(),&s);
            if(SUCCEEDED(hr)&&s){++goodPS;s->Release();}else{++bad;if(s)s->Release();}
        }
        if(FAILED(hr)&&bad<=5)std::cout<<"SM3_CREATE_REJECT hr=0x"<<std::hex<<static_cast<unsigned>(hr)<<std::dec<<"\n";
    }
    const HRESULT caps=sm::SupportsVertexBank(dev);
    const HRESULT bank=SUCCEEDED(caps)?bank_test(dev):caps;
    std::cout<<"SM3_DEVICE_PROBE vs="<<goodVS<<"/2597 ps="<<goodPS<<"/5194 rejected="<<bad
             <<" vertex_bank_caps=0x"<<std::hex<<static_cast<unsigned>(caps)
             <<" vertex_bank_test=0x"<<static_cast<unsigned>(bank)<<std::dec
             <<" game_verified=0\n";
    HRESULT pass=argc==3?sm3probe::Draw(dev):S_OK;
    if(argc==3&&SUCCEEDED(pass)&&!sm3probe::NativeBank(dev,root,argv[2]))pass=E_FAIL;
    if(FAILED(pass))std::cout<<"SM3_PASS_DRAW failed hr=0x"<<std::hex<<static_cast<unsigned>(pass)<<std::dec<<"\n";
    dev->Release();DestroyWindow(window);api->Release();
    return bad?5:(SUCCEEDED(caps)&&FAILED(bank)?6:FAILED(pass)?8:0);
}
