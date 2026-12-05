// Owner-only Windows D3D9 probe. Never treats unavailable hardware as success.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include "Sm3WorldTextureArchive.h"
#include <iostream>
#include <string_view>
using namespace hulkpc::sm3;
int wmain(int argc,wchar_t** argv){
    if(argc<2||argc>4)return 2;
    bool authored=false;unsigned direct=0;
    for(int i=2;i<argc;++i){
        const std::wstring_view flag(argv[i]);
        if(flag==L"--authored"&&!authored)authored=true;
        else if(flag==L"--direct10"&&!direct)direct=10;
        else if(flag==L"--direct11"&&!direct)direct=11;
        else return 2;
    }
    const std::filesystem::path root(argv[1]);
    const auto sm3Root=direct?root/L"HulkBridge"/L"SM3":root/L"SM3";
    WorldTextureArchive archive;
    if(direct&&authored){
        CompleteTextureCoverage coverage;
        if(!archive.OpenCompleteDirect(root,direct,coverage))return 3;
        std::cout<<"AUTHORED_SOURCE_COVERAGE ids="<<coverage.sourceIds
                 <<" material_refs="<<coverage.materialReferences
                 <<" material_ids="<<coverage.materialIds<<" game_verified=0\n";
    }else{
        if(!(direct?archive.OpenDirect(root,direct):archive.Open(root)))return 3;
        if(authored&&(!archive.OpenAuthoredTextures(sm3Root)||
                      archive.AuthoredTextureRecords().size()!=AuthoredTextureCount))return 3;
    }
    ComPtr<IDirect3D9> api(Direct3DCreate9(D3D_SDK_VERSION));
    if(!api){std::cout<<"WORLD_TEXTURE_PROBE unavailable\n";return 77;}
    HWND window=CreateWindowExW(0,L"STATIC",L"Hulk texture probe",WS_POPUP,
        0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 77;
    struct Window {HWND value;~Window(){DestroyWindow(value);}} scope{window};
    ComPtr<IDirect3DDevice9> dev;
    D3DDEVTYPE selected=D3DDEVTYPE_HAL;
    for(auto type:{D3DDEVTYPE_HAL,D3DDEVTYPE_REF}){
        D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow=window;pp.BackBufferWidth=64;pp.BackBufferHeight=64;
        pp.BackBufferFormat=D3DFMT_UNKNOWN;
        IDirect3DDevice9* raw=nullptr;
        HRESULT hr=api->CreateDevice(D3DADAPTER_DEFAULT,type,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&raw);
        dev.reset(raw);if(SUCCEEDED(hr)&&dev){selected=type;break;}dev.reset();
    }
    if(!dev){std::cout<<"WORLD_TEXTURE_PROBE no HAL/REF\n";return 77;}
    unsigned good=0,bad=0,mips=0;
    // Acquire copies source bytes. Sampler values are not applied in this
    // probe; they must be separately authenticated for an actual draw.
    std::array<DWORD,13> unused{};
    for(const auto& row:archive.Records()){
        WorldTextureWitness<TextureInput> witness;ComPtr<IDirect3DBaseTexture9> retained;
        if(archive.Acquire(dev.get(),row.id,unused,witness,retained)&&
           archive.VerifyReadback(row.id,retained.get())){
            ++good;mips+=archive.Effective(row.id)->levels;
        }else{
            ++bad;if(bad<=10)std::cout<<"WORLD_TEXTURE_REJECT id="<<std::hex<<row.id<<std::dec<<"\n";
        }
    }
    unsigned extraGood=0,extraBad=0,extraMips=0,cubeFaces=0;
    if(authored)for(const auto& row:archive.AuthoredTextureRecords()){
        WorldTextureWitness<TextureInput> witness;ComPtr<IDirect3DBaseTexture9> retained;
        if(archive.Acquire(dev.get(),row.texture.id,unused,witness,retained)&&
           archive.VerifyReadback(row.texture.id,retained.get())){
            ++extraGood;extraMips+=row.texture.levels;
            if(row.faces==6)cubeFaces+=6;
        }else{
            ++extraBad;
            if(extraBad<=10)std::cout<<"AUTHORED_TEXTURE_REJECT id="<<std::hex<<row.texture.id<<std::dec<<"\n";
        }
    }
    archive.Close(); // release texture COM resources before the device
    std::cout<<"WORLD_TEXTURE_PROBE device="<<unsigned(selected)<<" textures="<<good
             <<"/1328 mips="<<mips<<"/9772 rejected="<<bad<<" game_verified=0\n";
    if(authored)std::cout<<"AUTHORED_TEXTURE_PROBE textures="<<extraGood<<"/"<<AuthoredTextureCount
        <<" levels="<<extraMips<<" cube_faces="<<cubeFaces<<"/66 rejected="<<extraBad<<" game_verified=0\n";
    return good==1328&&mips==9772&&!bad&&
        (!authored||(extraGood==AuthoredTextureCount&&cubeFaces==66&&!extraBad))?0:4;
}
