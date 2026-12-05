#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "Sm3NativeBank.h"
#include "Sm3WorldTextureArchive.h"
#include "Sm3SignedSamplingProbe.h"
#include <iostream>
namespace sm=hulkpc::sm3;
namespace fs=std::filesystem;
int wmain(int argc,wchar_t** argv){
    if(argc!=4)return 1;
    const fs::path base(argv[1]),file(argv[2]);
    sm::NativeShaderBank bank;
    if(!bank.Open(base/L"programs",base/L"HSM3ABI1.bin")||
       !bank.OpenGammaBank(file,argv[3])||bank.Gamma().Rows().size()!=98)return 2;
    // Independently inspect every authenticated bytecode, not only the
    // shader declarations. Count holes, not missing game-state inputs.
    unsigned analyzed=0,relative=0,fullFallback=0;
    uint64_t originalSlots=0,usedSlots=0;
    auto inspect=[&](std::span<const DWORD> code,unsigned stage,std::span<const sm::BindingOp> ops){
        sm::Sm3FloatReads reads;
        const bool known=sm::ReadSm3FloatUses(code,stage,reads);
        analyzed+=known;relative+=known&&reads.relative;fullFallback+=!known;
        for(const auto& op:ops)if(op.kind==sm::BindingKind::FloatBank){
            originalSlots+=op.count;
            if(!sm::ForEachSm3FloatSpan(reads,known,op.reg,op.count,op.source,
                 [&](unsigned,unsigned n,unsigned){usedSlots+=n;}))return false;
        }
        return true;
    };
    for(uint32_t i=0;i<bank.Table().ProgramCount();++i){
        std::vector<DWORD> code;
        const auto* p=bank.Table().Program(i);
        if(!p||!bank.ReadProgram(i,code)||!inspect(code,p->stage,bank.Table().Operations(i)))return 8;
    }
    for(const auto& row:bank.Gamma().Rows())
        if(!inspect(row.code,2,row.ops))return 8;
    std::cout<<"SM3_FLOAT_USAGE analyzed="<<analyzed<<" relative="<<relative<<" fallback="<<fullFallback
             <<" original_slots="<<originalSlots<<" used_slots="<<usedSlots<<" game_verified=0\n";
    if(!analyzed||usedSlots>originalSlots)return 8;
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
    // Instantiate the complete archive-to-executor template on a real HAL
    // device. Missing owner bank must fail before acquiring textures/draw.
    sm::WorldTextureArchive archive;
    bool attempted=true,restored=false;unsigned draws=0;
    const HRESULT authored=sm::ExecuteAuthoredMaterialFromArchive(bank,archive,dev.get(),
        1,0,1,1,0,false,true,{}, {}, {},sm::PassInputs{},sm::WorldExternalSigns{},
        [&](){++draws;return S_OK;},attempted,restored);
    const bool authoredGate=FAILED(authored)&&!attempted&&restored&&draws==0;
    std::cout<<"SM3_AUTHORED_EMPTY_GATE pass="<<authoredGate<<" game_verified=0\n";
    bank.Clear();
    std::cout<<"SM3_GAMMA_OBJECTS created="<<created<<" expected=98 cache="<<cacheOk
             <<" device_type="<<unsigned(chosen)<<" game_verified=0\n";
    unsigned samples=0;
    const bool signedOk=chosen==D3DDEVTYPE_HAL&&sm::ProbeSignedFp16Sampling(dev.get(),samples);
    std::cout<<"SM3_SIGNED_FP16 samples="<<samples<<" expected=3 hal="<<(chosen==D3DDEVTYPE_HAL)
             <<" game_verified=0\n";
    return created==98&&cacheOk&&signedOk&&authoredGate?0:7;
}
