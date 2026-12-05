#pragma once
// Authenticated, device-local native shader bank. A pass is selected only
// by original effect ID + ordinal and an explicit material alpha witness.
#include "Sm3BindingTable.h"
#include "Sm3GammaNativeBank.h"
#include "Sm3FloatReads.h"
#include "Sm3VerifiedProgramCache.h"
#include "Sm3OriginalGlobal.h"
#include "Sm3GlobalDrawWitness.h"
#include "Sm3OriginalViewScreen.h"
#include "Sm3OriginalViewDepth.h"
#include "Sm3OriginalTime.h"
#include "Sm3OriginalTexture.h"
#include "Sm3SharedMaterial.h"
#include "Sm3SharedFloatWitness.h"
#include "Sm3OriginalPcRoutes.h"
#include "Sm3SharedTextureRoutes.h"
#include "Sm3MaterialTextures.h"
#include "Sm3WorldMaterialWire.h"
#include "Sm3AuthoredMaterialCatalog.h"
#include "Sm3SourceSamplerCatalog.h"
#include "Sm3SourceFetchCatalog.h"
#include "Sm3SourceTextureSlots.h"
#include "Sm3WorldPassNeeds.h"
#include <bcrypt.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace hulkpc::sm3 {
inline std::wstring Hex(const std::array<uint8_t,32>& bytes){
    static constexpr wchar_t hex[]=L"0123456789abcdef";
    std::wstring out;out.reserve(64);
    for(auto b:bytes){out+=hex[b>>4];out+=hex[b&15];}
    return out;
}
inline bool Digest(std::span<const uint8_t> bytes,std::array<uint8_t,32>& result)noexcept{
    if(bytes.size()>0xffffffffu)return false;
    BCRYPT_ALG_HANDLE a=nullptr;BCRYPT_HASH_HANDLE h=nullptr;
    if(BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    bool ok=BCryptCreateHash(a,&h,nullptr,0,nullptr,0,0)>=0;
    if(ok)ok=BCryptHashData(h,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)>=0;
    if(ok)ok=BCryptFinishHash(h,result.data(),static_cast<ULONG>(result.size()),0)>=0;
    if(h)BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(a,0);
    return ok;
}
inline bool ReadPrivate(const std::filesystem::path& path,size_t max,std::vector<uint8_t>& bytes){
    // Reject links and directories, and bound the read before allocation.
    const DWORD attr=GetFileAttributesW(path.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES||(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    struct Close{HANDLE h;~Close(){CloseHandle(h);}} close{f};
    BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
    if(!GetFileInformationByHandle(f,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||
       !GetFileSizeEx(f,&size)||size.QuadPart<=0||uint64_t(size.QuadPart)>max)return false;
    std::vector<uint8_t> tmp(static_cast<size_t>(size.QuadPart));DWORD got=0;
    if(!ReadFile(f,tmp.data(),static_cast<DWORD>(tmp.size()),&got,nullptr)||got!=tmp.size())return false;
    bytes=std::move(tmp);return true;
}
template<class T> struct ComRelease{void operator()(T* p)const noexcept{if(p)p->Release();}};
template<class T> using ComPtr=std::unique_ptr<T,ComRelease<T>>;
// Only an actual device-owned GetTexture reference may become a source
// texture. The descriptor value is never cast and dereferenced as COM.
inline bool CaptureMatchingBoundTexture(IDirect3DDevice9* dev,unsigned stage,unsigned originalSampler,
                  const OriginalTextureWitness& witness,TextureInput& output,
                  ComPtr<IDirect3DBaseTexture9>& retained)noexcept{
    if(!dev||(stage!=1&&stage!=2)||originalSampler>=(stage==1?4u:16u)||!witness.native)return false;
    const DWORD sampler=originalSampler+(stage==1?D3DVERTEXTEXTURESAMPLER0:0);
    IDirect3DBaseTexture9* raw=nullptr;
    const HRESULT hr=dev->GetTexture(sampler,&raw);
    ComPtr<IDirect3DBaseTexture9> texture(raw);
    if(FAILED(hr)||!texture||reinterpret_cast<uintptr_t>(raw)!=uintptr_t(witness.native))return false;
    TextureInput candidate;
    candidate.texture=raw;
    for(unsigned i=0;i<candidate.sampler.size();++i)
        if(FAILED(dev->GetSamplerState(sampler,static_cast<D3DSAMPLERSTATETYPE>(i+1),&candidate.sampler[i])))return false;
    candidate.valid=true;
    retained=std::move(texture);
    output=candidate;
    return true;
}
template<class Shader>
bool MatchesOriginalShader(Shader* shader,std::string_view expected){
    if(!shader||expected.size()!=64)return false;
    UINT bytes=0;
    if(FAILED(shader->GetFunction(nullptr,&bytes))||bytes<12||bytes>524288||bytes%4)return false;
    std::vector<uint8_t> code(bytes);
    UINT actual=bytes;
    std::array<uint8_t,32> digest{};
    return SUCCEEDED(shader->GetFunction(code.data(),&actual))&&actual==bytes&&Digest(code,digest)&&
           Hex(digest)==std::wstring(expected.begin(),expected.end());
}
inline bool MatchesOriginalPair(IDirect3DDevice9* dev,const SharedPass& pass){
    if(!dev)return false;
    IDirect3DVertexShader9* v=nullptr;IDirect3DPixelShader9* p=nullptr;
    const HRESULT vh=dev->GetVertexShader(&v);
    ComPtr<IDirect3DVertexShader9> vs(v);
    if(FAILED(vh)||!vs)return false;
    const HRESULT ph=dev->GetPixelShader(&p);
    ComPtr<IDirect3DPixelShader9> ps(p);
    return SUCCEEDED(ph)&&ps&&MatchesOriginalShader(vs.get(),pass.vs)&&MatchesOriginalShader(ps.get(),pass.ps);
}
class NativeShaderBank{
    // This object is explicitly owned by a render context; destroy before
    // releasing the game device. Never cache globally across device lifetime.
    BindingTable table_;
    GammaNativeTable gamma_;
    MaterialRuns material_;
    SourceSamplerCatalog sourceSamplers_;
    SourceFetchCatalog sourceFetch_;
    SourceTextureSlotCatalog sourceTextureSlots_;
    AuthoredMaterialCatalog authored_;
    bool originalExeVerified_{};
    std::filesystem::path root_;
    IDirect3DDevice9* device_{};
    struct Slot{
        uint32_t index{};
        uint64_t touched{};
        Sm3FloatReads reads{};
        bool readsKnown{};
        ComPtr<IDirect3DVertexShader9> vs;
        ComPtr<IDirect3DPixelShader9> ps;
    };
    std::vector<Slot> cache_;
    VerifiedProgramCache<DWORD> verifiedPrograms_;
    uint64_t tick_{};
    static constexpr size_t MaxCache=128;
    static constexpr wchar_t TableDigest[]=L"dcd5d974624752545b3bde7f2f77cc86e45470bb8ecb2c27365ac63d1bccb540";
public:
    NativeShaderBank()=default;
    NativeShaderBank(const NativeShaderBank&)=delete;
    NativeShaderBank& operator=(const NativeShaderBank&)=delete;
    void Clear()noexcept{cache_.clear();device_=nullptr;tick_=0;}
    bool Open(const std::filesystem::path& programs,const std::filesystem::path& abi){
        std::vector<uint8_t> data;std::array<uint8_t,32> sha{};
        BindingTable candidate;
        if(!ReadPrivate(abi,1162204,data)||data.size()!=1162204||
           !Digest(data,sha)||Hex(sha)!=TableDigest||!candidate.Parse(data))return false;
        const DWORD attr=GetFileAttributesW(programs.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        auto full=std::filesystem::absolute(programs);
        Clear();verifiedPrograms_.Clear();gamma_=GammaNativeTable{};material_=MaterialRuns{};sourceSamplers_=SourceSamplerCatalog{};sourceFetch_=SourceFetchCatalog{};sourceTextureSlots_=SourceTextureSlotCatalog{};authored_=AuthoredMaterialCatalog{};table_=std::move(candidate);root_=std::move(full);return true;
    }
    // Source material catalog is separately authenticated; opening it does
    // not enable replacement draws or make unknown runtime lanes valid.
    bool OpenAuthoredMaterials(const std::filesystem::path& file){
        if(table_.PassCount()!=2597)return false;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> hash{};
        AuthoredMaterialCatalog candidate;
        if(!ReadPrivate(file,AuthoredMaterialBankBytes,bytes)||!Digest(bytes,hash)||
           Hex(hash)!=AuthoredMaterialBankSha||!candidate.Parse(bytes))return false;
        authored_=std::move(candidate);return true;
    }
    const AuthoredMaterialCatalog& AuthoredMaterials()const noexcept{return authored_;}
    // The expected complete bank SHA must come from an independent pin, not
    // a digest supplied by the bank being opened.
    bool OpenGammaBank(const std::filesystem::path& file,std::wstring_view expectedHash){
        std::vector<uint8_t> data;std::array<uint8_t,32> sha{},baseHash{};
        if(table_.PassCount()!=2597||expectedHash.size()!=64||
           !ReadPrivate(file,64u<<20,data)||!Digest(data,sha)||Hex(sha)!=expectedHash)return false;
        for(size_t i=0;i<32;++i){
            auto digit=[](wchar_t c){return c>=L'0'&&c<=L'9'?unsigned(c-L'0'):unsigned(c-L'a'+10);};
            baseHash[i]=uint8_t(digit(TableDigest[2*i])*16+digit(TableDigest[2*i+1]));
        }
        GammaNativeTable candidate;
        if(!candidate.Parse(data,table_,baseHash,Digest))return false;
        Clear();gamma_=std::move(candidate);return true;
    }
    // Exact run 331 output: all 98 native shader objects were created on
    // a D3D9 HAL device. This does not establish the live EoR draw inputs.
    bool OpenVerifiedWorldGamma(const std::filesystem::path& sm3Root){
        return OpenGammaBank(sm3Root/L"HSM3GNV1.bin",
            L"1dedb4cd007b748297c095d9eb9b79492e4ac4cbf0d2f5f9d79ba523bf35bd1f");
    }
    const GammaNativeTable& Gamma()const noexcept{return gamma_;}
    bool OpenMaterialSources(const std::filesystem::path& path){
        std::vector<uint8_t> data;std::array<uint8_t,32> sha{};
        MaterialRuns candidate;
        if(table_.PassCount()!=2597||!ReadPrivate(path,832432,data)||data.size()!=832432||
           !Digest(data,sha)||Hex(sha)!=L"d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92"||
           !candidate.Parse(data)||!candidate.Matches([&](uint32_t e,uint32_t o){return table_.Find(e,o)!=nullptr;}))
            return false;
        material_=std::move(candidate);sourceSamplers_=SourceSamplerCatalog{};sourceFetch_=SourceFetchCatalog{};sourceTextureSlots_=SourceTextureSlotCatalog{};return true;
    }
    // Source defaults are authenticated independently of compiled SM3.
    // A complete source sampler plan still needs real typed slot override
    // words and separate proof of the translated shader fetch semantics.
    bool OpenSourceSamplerCatalog(const std::filesystem::path& file){
        std::vector<uint8_t> bytes;std::array<uint8_t,32> sha{};
        SourceSamplerCatalog candidate;
        if(material_.PassCount()!=SourceSamplerPassCount||
           !ReadPrivate(file,SourceSamplerBankBytes,bytes)||!Digest(bytes,sha)||
           Hex(sha)!=SourceSamplerBankSha||!candidate.Parse(bytes,material_))return false;
        sourceSamplers_=std::move(candidate);return true;
    }
    const SourceSamplerCatalog& SourceSamplers()const noexcept{return sourceSamplers_;}
    bool ResolveSourcePixelSamplers(uint32_t effect,uint32_t ordinal,
        const std::array<SourceSamplerOverrideBlock,3>& blocks,SourcePixelSamplerPlan& out)const{
        return sourceSamplers_.Resolve(material_,effect,ordinal,blocks,out);
    }
    // Authenticated original instruction-level filter requirements.
    bool OpenSourceFetchCatalog(const std::filesystem::path& file){
        std::vector<uint8_t> bytes;std::array<uint8_t,32> sha{};
        SourceFetchCatalog candidate;
        if(sourceSamplers_.PassCount()!=SourceSamplerPassCount||
           !ReadPrivate(file,SourceFetchBankBytes,bytes)||!Digest(bytes,sha)||
           Hex(sha)!=SourceFetchBankSha||!candidate.Parse(bytes,material_))return false;
        sourceFetch_=std::move(candidate);return true;
    }
    const SourceFetchCatalog& SourceFetches()const noexcept{return sourceFetch_;}
    bool ResolveSimpleSourceSamplerStates(uint32_t effect,uint32_t ordinal,
        const std::array<SourceSamplerOverrideBlock,3>& blocks,NativeSimpleSourceSamplers& out)const{
        const auto* pass=sourceFetch_.Find(effect,ordinal);
        SourcePixelSamplerPlan source;
        return pass&&sourceSamplers_.Resolve(material_,effect,ordinal,blocks,source)&&
            ResolveSimpleSourceSamplers(*pass,source,out);
    }
    // Independent source descriptor types and state for explicitly owned
    // source blocks. No existing PC material object is interpreted as one.
    bool OpenSourceTextureSlotCatalog(const std::filesystem::path& file){
        std::vector<uint8_t> bytes;std::array<uint8_t,32> sha{};
        SourceTextureSlotCatalog candidate;
        if(material_.PassCount()!=SourceSamplerPassCount||
           !ReadPrivate(file,SourceTextureSlotBankBytes,bytes)||!Digest(bytes,sha)||
           Hex(sha)!=SourceTextureSlotBankSha||!candidate.Parse(bytes,material_))return false;
        sourceTextureSlots_=std::move(candidate);return true;
    }
    const SourceTextureSlotCatalog& SourceTextureSlots()const noexcept{return sourceTextureSlots_;}
    template<class Resolver>
    bool InitializeOwnedAuthoredSourceTextures(uint32_t model,uint32_t surface,uint32_t expectedKey,
        Resolver&& resolve,OwnedSourceTextureBlock& out)const{
        const auto* m=authored_.Find(model,surface);
        if(!m||m->key!=expectedKey)return false;
        const auto* layout=sourceTextureSlots_.Find(m->effect,1);
        return layout&&InitializeOwnedAuthoredTextureBlock(*layout,*m,std::forward<Resolver>(resolve),out);
    }
    bool ResolveOwnedSourceSamplerStates(uint32_t model,uint32_t surface,uint32_t expectedKey,
        uint32_t effect,uint32_t ordinal,const std::array<OwnedSourceTextureBlock,3>& blocks,
        NativeSimpleSourceSamplers& out)const{
        const auto* m=authored_.Find(model,surface);
        if(!m||m->key!=expectedKey||m->effect!=effect||
           !VerifyOwnedSourceTextureBindings(sourceTextureSlots_,material_,*m,ordinal,blocks))return false;
        std::array<SourceSamplerOverrideBlock,3> overrides;
        return OwnedSourceSamplerBlocks(sourceTextureSlots_,effect,blocks,overrides)&&
            ResolveSimpleSourceSamplerStates(effect,ordinal,overrides,out);
    }
    // This authenticates the original executable only. Actual renderer
    // pointer chain and schema must still be verified at every capture.
    bool OpenOriginalGlobalReader(){
        originalExeVerified_=false;
        if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
        std::wstring name(32768,L'\0');
        DWORD n=GetModuleFileNameW(nullptr,name.data(),static_cast<DWORD>(name.size()));
        if(!n||n>=name.size())return false;
        name.resize(n);
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
        originalExeVerified_=ReadPrivate(std::filesystem::path(name),4709888,bytes)&&bytes.size()==4709888&&
            Digest(bytes,digest)&&Hex(digest)==L"6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233";
        return originalExeVerified_;
    }
    bool CaptureOriginalGlobal(OriginalGlobalSnapshot& output)const{
        if(!originalExeVerified_||reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
        auto read=[](uint32_t address,void* data,size_t size){
            SIZE_T count=0;
            return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(static_cast<uintptr_t>(address)),
                                     data,size,&count)!=FALSE&&count==size;
        };
        auto schema=[](const std::array<uint8_t,364>& bytes){
            std::array<uint8_t,32> digest{};
            return Digest(bytes,digest)&&Hex(digest)==L"c338f01348e89dbceb569f47382e3442d98579043c730e3234455e185dc06b2d";
        };
        return ReadOriginalGlobal(read,schema,output);
    }
    // Raw descriptor identity alone does not establish a produced Xbox
    // constant. Witness the actual current retail PC float uploads.
    bool CaptureOriginalGlobalForDraw(IDirect3DDevice9* dev,uint32_t effectObject,
                                      uint32_t ordinal,OriginalGlobalSnapshot& out,
                                      bool screenRequested=false,bool depthRequested=false,
                                      bool* timeKnown=nullptr)const {
        if(timeKnown)*timeKnown=false;
        if(!dev||!originalExeVerified_||reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
        auto read=[](uint32_t address,void* data,size_t size){
            SIZE_T count=0;
            return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(address)),
                                     data,size,&count)!=FALSE&&count==size;
        };
        std::array<uint8_t,565> consumer{};
        std::array<uint8_t,26> vsSetter{},psSetter{};
        std::array<uint8_t,32> sha{};
        if(!read(0x005a3e05,consumer.data(),consumer.size())||!Digest(consumer,sha)||
           Hex(sha)!=L"e986f4dba2039a3be5cda76b4483de4570ab7b49b005a718250eeaf055dc28ff"||
           !read(0x005deb59,vsSetter.data(),vsSetter.size())||!Digest(vsSetter,sha)||
           Hex(sha)!=L"c04c8114c49589f335c9d7269806eefce842e9a73e17648ab8a8ce5af0a5f73b"||
           !read(0x005debb2,psSetter.data(),psSetter.size())||!Digest(psSetter,sha)||
           Hex(sha)!=L"c62db868bc49d8368f386a8e5ac18f502eafab41c2d0bc634694f15b36729f35")return false;
        // The retail view producer writes two additional source vectors
        // even though none of the original PC pass runs consumes them.
        // Authenticate producer, setter and parameter lookup. Require
        // current bound render target and mode to agree with both CPU
        // snapshots. No attempt to guess a missing view or target.
        struct ScreenContext {
            ComPtr<IDirect3DSurface9> target;
            uint32_t renderer{},config{},width{},height{};
            uint8_t mode{};
        };
        auto captureScreen=[&](ScreenContext& v){
            uint32_t renderer=0,config=0;uint8_t mode=0;
            if(!read(OriginalRendererPointer,&renderer,4)||renderer<0x10000u||renderer>0xfffffb98u||
               !read(renderer+0x464,&config,4)||config<0x10000u||config>0xffffffdfu||
               !read(config+0x20,&mode,1))return false;
            IDirect3DSurface9* rawTarget=nullptr;
            const HRESULT hr=dev->GetRenderTarget(0,&rawTarget);
            ComPtr<IDirect3DSurface9> target(rawTarget);
            D3DSURFACE_DESC desc{};
            if(FAILED(hr)||!target||FAILED(target->GetDesc(&desc))||
               !desc.Width||!desc.Height||desc.Width>8192||desc.Height>8192)return false;
            v.target=std::move(target);v.renderer=renderer;v.config=config;
            v.width=desc.Width;v.height=desc.Height;v.mode=mode;return true;
        };
        ScreenContext screenFirst,screenSecond;
        bool screenReady=false;
        if(screenRequested){
            std::array<uint8_t,822> producer{};
            std::array<uint8_t,44> setter{};
            std::array<uint8_t,54> lookup{};
            screenReady=read(0x005c30ab,producer.data(),producer.size())&&Digest(producer,sha)&&
               Hex(sha)==L"0c2f9437f6aa530ca18bf4afd6cb8a214047ef9f006b77a31af1736589663c90"&&
               read(0x005a33ed,setter.data(),setter.size())&&Digest(setter,sha)&&
               Hex(sha)==L"1742e795473552a891fe0faf797313d672fa433f2fb71a4d97c458ac3ee19c2d"&&
               read(0x005c3765,lookup.data(),lookup.size())&&Digest(lookup,sha)&&
               Hex(sha)==L"30895898ecfd8d611d56f3c3d91879cdc068e818f525ec40c5ea44c899c91075"&&
               captureScreen(screenFirst);
        }
        bool depthReady=false;
        if(depthRequested){
            std::array<uint8_t,822> producer{};
            std::array<uint8_t,44> setter{};
            std::array<uint8_t,49> lookup{};
            depthReady=read(0x005c30ab,producer.data(),producer.size())&&Digest(producer,sha)&&
               Hex(sha)==L"0c2f9437f6aa530ca18bf4afd6cb8a214047ef9f006b77a31af1736589663c90"&&
               read(0x005a33ed,setter.data(),setter.size())&&Digest(setter,sha)&&
               Hex(sha)==L"1742e795473552a891fe0faf797313d672fa433f2fb71a4d97c458ac3ee19c2d"&&
               read(0x005c37d3,lookup.data(),lookup.size())&&Digest(lookup,sha)&&
               Hex(sha)==L"753e34a051bf3450af3d0b1c332037a26d3ac8a83060bc344c4ac431acb35785";
        }
        uint32_t timeFirst=0,timeSecond=0;
        bool timeReady=false;
        if(timeKnown){
            std::array<uint8_t,23> write{};
            std::array<uint8_t,29> setter{},lookup{};
            timeReady=read(0x005c338a,write.data(),write.size())&&Digest(write,sha)&&
               Hex(sha)==L"2325c62ee35d8155523f50882ea8b96a26fbed7ecd92c357d533228341e779f1"&&
               read(0x005a34d1,setter.data(),setter.size())&&Digest(setter,sha)&&
               Hex(sha)==L"51bee884e0030ab5091fcee552f8447d6e02b05987381d60705183bf392d272f"&&
               read(0x005c3608,lookup.data(),lookup.size())&&Digest(lookup,sha)&&
               Hex(sha)==L"8ca497bf5c5ccdb8e3d79973552d0a8aacb9b27dbc1bc2f3d23604db3dcc5c32"&&
               read(0x00888de0,&timeFirst,4)&&timeFirst==OriginalTimeEncoding;
        }
        OriginalPcRoutes routes,after;
        OriginalGlobalSnapshot raw,second,witness;
        if(!ReadOriginalPcRoutes(read,effectObject,routes)||routes.ordinal!=ordinal||
           !CaptureOriginalGlobal(raw))return false;
        auto constant=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& bits){
            std::array<float,4> value{};
            const HRESULT hr=stage==1?dev->GetVertexShaderConstantF(reg,value.data(),1):
                                     dev->GetPixelShaderConstantF(reg,value.data(),1);
            if(FAILED(hr))return false;
            std::memcpy(bits.data(),value.data(),sizeof(bits));return true;
        };
        if(!WitnessOriginalGlobalFloats(raw,routes.rows,constant,witness)||
           !CaptureOriginalGlobal(second)||!ReadOriginalPcRoutes(read,effectObject,after)||
           routes!=after)return false;
        for(unsigned i=0;i<69;++i)
            if(witness.valid[i]&&raw.slots[i]!=second.slots[i])return false;
        if(screenReady&&captureScreen(screenSecond)&&
           screenFirst.target.get()==screenSecond.target.get()&&
           screenFirst.renderer==screenSecond.renderer&&screenFirst.config==screenSecond.config&&
           screenFirst.width==screenSecond.width&&screenFirst.height==screenSecond.height&&
           screenFirst.mode==screenSecond.mode){
            WitnessOriginalViewScreen(raw,second,screenFirst.width,screenFirst.height,screenFirst.mode,witness);
        }
        // Algebraically translate the original PC vectors into source
        // arithmetic; never replace a witnessed conflicting slot.
        if(depthReady)TranslateOriginalViewDepth(raw,second,witness);
        if(timeReady&&read(0x00888de0,&timeSecond,4))
            *timeKnown=WitnessOriginalTime(raw,second,timeFirst,timeSecond,witness);
        out=witness;return true;
    }
    // The caller supplies a verified PC texture-slot identity and the
    // original stage-local sampler that has just consumed this slot.
    // Keeps the actual COM object alive through the replacement draw.
    bool CaptureOriginalBoundTexture(IDirect3DDevice9* dev,unsigned stage,unsigned originalSampler,
                   const RawMaterialSlot& slot,TextureInput& out,
                   ComPtr<IDirect3DBaseTexture9>& retained)const{
        if(!originalExeVerified_||reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
        auto read=[](uint32_t address,void* data,size_t size){
            SIZE_T count=0;
            return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(static_cast<uintptr_t>(address)),
                                     data,size,&count)!=FALSE&&count==size;
        };
        OriginalTextureWitness witness;
        return ReadOriginalTexture(read,stage,slot,witness)&&
            CaptureMatchingBoundTexture(dev,stage,originalSampler,witness,out,retained);
    }
    bool CaptureOriginalSharedMaterial(IDirect3DDevice9* dev,uint32_t effect,uint32_t ordinal,
                      uint32_t effectObject,uint32_t wrapper,SharedMaterialSnapshot& out)const{
        if(!originalExeVerified_||reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000u)return false;
        const auto* shared=FindSharedPass(effect,ordinal);
        const auto* source=material_.Find(effect,ordinal);
        if(!shared||!source||source->slots[1]!=shared->slots||!table_.Find(effect,ordinal))return false;
        for(const auto& run:material_.Runs(*source))if(run.group==2)return false;
        if(!MatchesOriginalPair(dev,*shared))return false;
        auto read=[](uint32_t address,void* data,size_t size){
            SIZE_T count=0;
            return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(static_cast<uintptr_t>(address)),
                                     data,size,&count)!=FALSE&&count==size;
        };
        auto schema=[](std::span<const uint8_t> bytes,std::string_view expected){
            std::array<uint8_t,32> digest{};
            return Digest(bytes,digest)&&Hex(digest)==std::wstring(expected.begin(),expected.end());
        };
        SharedMaterialSnapshot candidate,second;
        OriginalPcRoutes routes,after;
        if(!ReadOriginalPcRoutes(read,effectObject,routes)||routes.ordinal!=ordinal||routes.passes!=shared->passes||
           !ReadSharedMaterial(read,schema,*shared,effectObject,wrapper,candidate))return false;
        auto constant=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& bits){
            std::array<float,4> value{};
            const HRESULT hr=stage==1?dev->GetVertexShaderConstantF(reg,value.data(),1):
                                     dev->GetPixelShaderConstantF(reg,value.data(),1);
            if(FAILED(hr))return false;
            std::memcpy(bits.data(),value.data(),sizeof(bits));return true;
        };
        // The subsequent ExecuteFromOriginalGlobal authenticates the full
        // retail run consumer and float setters before any replacement.
        if(!WitnessSharedFloatUploads(candidate,routes.rows,material_.Runs(*source),constant)||
           !ReadSharedMaterial(read,schema,*shared,effectObject,wrapper,second)||
           candidate.count!=second.count||candidate.slots!=second.slots||
           candidate.floatValid!=second.floatValid||candidate.textureValid!=second.textureValid||
           !ReadOriginalPcRoutes(read,effectObject,after)||routes!=after||
           !MatchesOriginalPair(dev,*shared))return false;
        out=candidate;return true;
    }
    const MaterialRuns& Materials()const noexcept{return material_;}
    const BindingTable& Table()const noexcept{return table_;}
    size_t CacheSize()const noexcept{return cache_.size();}
    bool ReadProgram(uint32_t index,std::vector<DWORD>& code)const{
        const auto* p=table_.Program(index);if(!p)return false;
        std::wstring name=Hex(p->source);
        name+=p->stage==1?L".vs_3_0.bin":p->variant==1?L".alpha0.ps_3_0.bin":L".alpha1.ps_3_0.bin";
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
        if(!ReadPrivate(root_/name,524288,bytes)||bytes.size()<12||bytes.size()%4||
           !Digest(bytes,digest)||digest!=p->bytecode)return false;
        std::vector<DWORD> candidate(bytes.size()/4);
        std::memcpy(candidate.data(),bytes.data(),bytes.size());
        if(candidate.front()!=(p->stage==1?0xfffe0300u:0xffff0300u)||candidate.back()!=0xffffu)return false;
        code=std::move(candidate);return true;
    }
    // Borrow a cache entry only until the next bank operation. Public pass
    // dispatch retains both shaders before invoking the caller.
    HRESULT Ensure(IDirect3DDevice9* dev,uint32_t index,Slot*& out){
        out=nullptr;
        if(!dev)return E_POINTER;
        if(device_&&dev!=device_)return D3DERR_INVALIDCALL;
        const auto* p=table_.Program(index);if(!p)return D3DERR_INVALIDCALL;
        for(auto& s:cache_)if(s.index==index){s.touched=++tick_;out=&s;return S_OK;}
        const auto* code=verifiedPrograms_.Get(index,[this](uint32_t id,std::vector<DWORD>& words){return ReadProgram(id,words);});
        if(!code)return E_FAIL;
        Slot s;s.index=index;s.touched=++tick_;
        s.readsKnown=ReadSm3FloatUses(std::span<const DWORD>(*code),p->stage,s.reads);
        HRESULT hr;
        DriverStateScope driverScope(dev);
        if(p->stage==1){IDirect3DVertexShader9* v=nullptr;hr=dev->CreateVertexShader(code->data(),&v);s.vs.reset(v);}
        else{IDirect3DPixelShader9* v=nullptr;hr=dev->CreatePixelShader(code->data(),&v);s.ps.reset(v);}
        if(FAILED(hr)||(!s.vs&&!s.ps))return FAILED(hr)?hr:E_FAIL;
        if(cache_.size()==MaxCache){
            auto it=std::min_element(cache_.begin(),cache_.end(),[](auto& a,auto& b){return a.touched<b.touched;});
            *it=std::move(s);out=&*it;
        }else{cache_.push_back(std::move(s));out=&cache_.back();}
        device_=dev;return S_OK;
    }
    HRESULT EnsureGamma(IDirect3DDevice9* dev,const GammaNativeRecord& row,Slot*& out){
        out=nullptr;
        if(!dev||(device_&&device_!=dev))return D3DERR_INVALIDCALL;
        const auto* known=gamma_.Find(row.effect,row.ordinal,row.mask,row.alpha!=0);
        if(known!=&row)return D3DERR_INVALIDCALL;
        const uint32_t index=uint32_t(table_.ProgramCount()+(&row-gamma_.Rows().data()));
        for(auto& s:cache_)if(s.index==index){s.touched=++tick_;out=&s;return S_OK;}
        Slot slot;slot.index=index;slot.touched=++tick_;
        slot.readsKnown=ReadSm3FloatUses(std::span<const DWORD>(row.code),2,slot.reads);
        IDirect3DPixelShader9* ps=nullptr;
        DriverStateScope driverScope(dev);
        const HRESULT hr=dev->CreatePixelShader(row.code.data(),&ps);
        slot.ps.reset(ps);
        if(FAILED(hr)||!slot.ps)return FAILED(hr)?hr:E_FAIL;
        if(cache_.size()==MaxCache){
            auto it=std::min_element(cache_.begin(),cache_.end(),[](auto& a,auto& b){return a.touched<b.touched;});
            *it=std::move(slot);out=&*it;
        }else{cache_.push_back(std::move(slot));out=&cache_.back();}
        device_=dev;return S_OK;
    }
    HRESULT WarmGamma(IDirect3DDevice9* dev,const GammaNativeRecord& row){Slot* slot=nullptr;return EnsureGamma(dev,row,slot);}
    HRESULT Warm(IDirect3DDevice9* dev,uint32_t index){Slot* s=nullptr;return Ensure(dev,index,s);}
    template<class Draw>
    HRESULT Execute(IDirect3DDevice9* dev,uint32_t effect,uint32_t ordinal,bool alpha,bool alphaKnown,
                    const PassInputs& inputs,Draw&& draw,bool& attempted,bool& restored,uint16_t gammaMask=0,
                    const PartialFloatBanks* partial=nullptr){
        attempted=false;restored=true;
        if(!alphaKnown)return D3DERR_INVALIDCALL;
        const auto* p=table_.Find(effect,ordinal);if(!p)return D3DERR_INVALIDCALL;
        std::vector<BindingOp> ops;
        const GammaNativeRecord* gamma=nullptr;
        if(gammaMask){
            gamma=gamma_.Find(effect,ordinal,gammaMask,alpha);
            if(!gamma)return D3DERR_INVALIDCALL;
            const auto vsOps=table_.Operations(p->vs);
            ops.assign(vsOps.begin(),vsOps.end());
            ops.insert(ops.end(),gamma->ops.begin(),gamma->ops.end());
            // PWL is in the native PS, never additionally enable sRGB decode.
            for(const auto& op:ops)if(IsTexture(op.kind)){
                const auto* tex=Texture(inputs,op.stage,op.source);
                if(!tex||tex->sampler[D3DSAMP_SRGBTEXTURE-1])return D3DERR_INVALIDCALL;
            }
        }else if(!table_.PairOperations(effect,ordinal,alpha,ops))return E_FAIL;
        HRESULT hr;
        Slot* v=nullptr;Slot* s=nullptr;
        hr=Ensure(dev,p->vs,v);if(FAILED(hr))return hr;
        if(!v->vs)return E_FAIL;
        const auto vsReads=v->reads;const bool vsKnown=v->readsKnown;
        v->vs->AddRef();ComPtr<IDirect3DVertexShader9> vs(v->vs.get());
        hr=gamma?EnsureGamma(dev,*gamma,s):Ensure(dev,alpha?p->alpha1:p->alpha0,s);if(FAILED(hr))return hr;
        if(!s->ps)return E_FAIL;
        s->ps->AddRef();ComPtr<IDirect3DPixelShader9> ps(s->ps.get());
        // D3D shader creation is independent of current draw state. The
        // original binding table identifies the logical array, while the
        // actual hashed FXC code identifies which physical slots are read.
        std::vector<BindingOp> used;
        used.reserve(ops.size());
        for(const auto& op:ops){
            if(op.kind!=BindingKind::FloatBank){used.push_back(op);continue;}
            const auto& reads=op.stage==1?vsReads:s->reads;
            if(!ForEachSm3FloatSpan(reads,op.stage==1?vsKnown:s->readsKnown,
                op.reg,op.count,op.source,[&](unsigned reg,unsigned count,unsigned source){
                    used.push_back({op.kind,op.stage,reg,count,source});
                }))return D3DERR_INVALIDCALL;
        }
        if(used.empty())return D3DERR_INVALIDCALL;
        if(!partial)return ExecuteBoundPass(dev,vs.get(),ps.get(),used,inputs,std::forward<Draw>(draw),attempted,restored);
        // Full bank texture fetches may use dynamically selected components.
        // No direct-constant swizzle proof authorizes a partial bank texel.
        for(const auto& op:used)if(op.kind==BindingKind::VertexBankTexture&&
            std::any_of(partial->vs.begin(),partial->vs.end(),[](uint8_t w){return w!=0;}))
            return D3DERR_INVALIDCALL;
        PassInputs verified=inputs;
        for(const auto& op:used){
            if(op.kind!=BindingKind::FloatBank)continue;
            const bool vertex=op.stage==1;
            const auto& read=vertex?vsReads:s->reads;
            if(!ProvePartialFloatRange(read.lanes,vertex?vsKnown:s->readsKnown,read.relative,
                op.reg,op.count,op.source,vertex?inputs.vsValid:inputs.psValid,
                vertex?partial->vs:partial->ps,vertex?verified.vsValid:verified.psValid))
                return D3DERR_INVALIDCALL;
        }
        return ExecuteBoundPass(dev,vs.get(),ps.get(),used,verified,std::forward<Draw>(draw),attempted,restored);
    }
    // The verified render context supplies original typed material blocks,
    // texture/boolean state and any additional logical register witnesses.
    // This adapter never invents the unknown tail of a dynamic float bank.
    template<class Draw>
    HRESULT ExecuteFromMaterialBlocks(IDirect3DDevice9* dev,uint32_t effect,uint32_t ordinal,
                bool alpha,bool alphaKnown,const std::array<MaterialBlock,4>& blocks,
                const PassInputs& additional,Draw&& draw,bool& attempted,bool& restored,uint16_t gammaMask=0,
                std::span<const uint8_t> authoredWidths={},bool globalTimeKnown=false){
        attempted=false;restored=true;
        PassInputs inputs=additional;
        if(!ApplyAvailableMaterialFloats(material_,effect,ordinal,blocks,inputs))return D3DERR_INVALIDCALL;
        if(authoredWidths.empty()&&!globalTimeKnown)
            return Execute(dev,effect,ordinal,alpha,alphaKnown,inputs,std::forward<Draw>(draw),attempted,restored,gammaMask);
        const auto* pass=material_.Find(effect,ordinal);
        if(!pass||(!authoredWidths.empty()&&(authoredWidths.size()!=pass->slots[1]||
           blocks[1].slots.size()!=authoredWidths.size()||blocks[1].valid.size()!=authoredWidths.size())))
            return D3DERR_INVALIDCALL;
        for(size_t i=0;i<authoredWidths.size();++i)
            if(authoredWidths[i]>3||(authoredWidths[i]&&blocks[1].valid[i]))return D3DERR_INVALIDCALL;
        PartialFloatBanks partial;
        if(globalTimeKnown&&!ApplyOriginalTimeRuns(material_.Runs(*pass),blocks[0],inputs,partial))
            return D3DERR_INVALIDCALL;
        for(const auto& r:material_.Runs(*pass)){
            if(authoredWidths.empty()||r.registerSet!=2||r.group!=1)continue;
            auto& widths=r.stage==1?partial.vs:partial.ps;
            auto& values=r.stage==1?inputs.vs:inputs.ps;
            for(unsigned j=0;j<r.count;++j){
                const unsigned width=authoredWidths[r.slot+j];
                if(!width)continue;
                auto& v=values[r.reg+j];v={};
                // Only authored prefix bits are copied. The remaining lanes
                // are initialized solely for Set*ConstantF; never read by an
                // admitted shader. The full-valid mask stays false here.
                std::memcpy(v.data(),blocks[1].slots[r.slot+j].data(),width*4);
                widths[r.reg+j]=static_cast<uint8_t>(width);
            }
        }
        return Execute(dev,effect,ordinal,alpha,alphaKnown,inputs,std::forward<Draw>(draw),attempted,restored,gammaMask,&partial);
    }
    // Original Metal/Plastic source material ownership, without a PC
    // one-texture substitution. The live caller must provide the exact
    // typed float blocks, effect/pass state, and retained native textures
    // for every resource used by the authenticated pass and other groups.
    // No unknown dynamic constant, sampler or resource is synthesized.
    template<class Draw>
    HRESULT ExecuteFromWorldMaterial(IDirect3DDevice9* dev,std::span<const uint8_t> wire,
                uint32_t key,uint32_t effect,uint32_t ordinal,bool alpha,bool alphaKnown,
                const std::array<MaterialBlock,4>& floats,
                const std::array<WorldTextureWitness<TextureInput>,4>& authoredTextures,
                std::array<MaterialTextureBlock<TextureInput>,3> textures,
                const PassInputs& additional,Draw&& draw,bool& attempted,bool& restored,uint16_t gammaMask=0){
        attempted=false;restored=true;
        WorldMaterialWire material;
        if(!DecodeWorldMaterial(wire,key,material)||material.effect!=effect)
            return D3DERR_INVALIDCALL;
        WorldPassNeeds needs;
        if(!GetWorldPassNeeds(material_,material,ordinal,needs)||
           !ValidateWorldPassFloats(material,needs,floats[1],true))return D3DERR_INVALIDCALL;
        std::array<TextureInput,10> slots{};
        if(!BuildRequiredWorldTextures(material,needs,authoredTextures,slots))return D3DERR_INVALIDCALL;
        textures[1].slots=std::span<const TextureInput>(slots).first(material.materialSlots);
        PassInputs inputs=additional;
        if(!ApplyMaterialTextures(material_,effect,ordinal,textures,inputs))
            return D3DERR_INVALIDCALL;
        return ExecuteFromMaterialBlocks(dev,effect,ordinal,alpha,alphaKnown,floats,inputs,
                                        std::forward<Draw>(draw),attempted,restored,gammaMask);
    }
    // Only the common original global block is acquired here. The caller
    // must still prove per-material and per-object ownership and pass state.
    template<class Draw>
    HRESULT ExecuteFromOriginalGlobal(IDirect3DDevice9* dev,uint32_t effect,uint32_t ordinal,
                uint32_t effectObject,bool alpha,bool alphaKnown,std::array<MaterialBlock,4> blocks,
                const PassInputs& additional,Draw&& draw,bool& attempted,bool& restored){
        attempted=false;restored=true;
        OriginalGlobalSnapshot global;
        const auto* pass=material_.Find(effect,ordinal);
        if(!pass)return D3DERR_INVALIDCALL;
        const auto runs=material_.Runs(*pass);
        const bool screenRequested=std::any_of(runs.begin(),runs.end(),[](const auto& r){
            return r.group==0&&r.registerSet==2&&r.slot<=19u&&r.slot+r.count>18u;
        });
        const bool depthRequested=std::any_of(runs.begin(),runs.end(),[](const auto& r){
            return r.group==0&&r.registerSet==2&&r.slot<=16u&&r.slot+r.count>15u;
        });
        const bool timeRequested=std::any_of(runs.begin(),runs.end(),[](const auto& r){
            return IsOriginalTimeRun(r);
        });
        bool timeKnown=false;
        if(!CaptureOriginalGlobalForDraw(dev,effectObject,ordinal,global,screenRequested,depthRequested,
                                         timeRequested?&timeKnown:nullptr)||
           !SourceGlobalFloatsCoveredWithTime(runs,global,timeKnown))return D3DERR_INVALIDCALL;
        blocks[0]=global.Block();
        return ExecuteFromMaterialBlocks(dev,effect,ordinal,alpha,alphaKnown,blocks,additional,
                                         std::forward<Draw>(draw),attempted,restored,0,{},timeKnown);
    }
    // First bounded original-PC integration route. Only the eight proven
    // common passes qualify; no lighting block is synthesized. The caller
    // must capture exact live effect/material pointers, alpha and sampler
    // witnesses, geometry, special constants and remaining register values.
    template<class Draw>
    HRESULT ExecuteFromSharedOriginalMaterial(IDirect3DDevice9* dev,uint32_t effect,uint32_t ordinal,
                uint32_t effectObject,uint32_t wrapper,bool alpha,bool alphaKnown,
                const MaterialBlock& pixelOffset,const PassInputs& additional,Draw&& draw,
                bool& attempted,bool& restored,std::array<uint16_t,2> verifiedLinearSourceSamplers={}){
        attempted=false;restored=true;
        SharedMaterialSnapshot material;
        if(!CaptureOriginalSharedMaterial(dev,effect,ordinal,effectObject,wrapper,material))return D3DERR_INVALIDCALL;
        const auto* source=material_.Find(effect,ordinal);
        if(!source)return D3DERR_INVALIDCALL;
        const auto runs=material_.Runs(*source);
        std::vector<ComPtr<IDirect3DBaseTexture9>> retained;
        std::array<uint16_t,2> required{};
        for(const auto& r:runs)if(r.registerSet==3){
            if(r.stage<1||r.stage>2||!r.count||r.reg>=(r.stage==1?4u:16u)||
               r.count>(r.stage==1?4u:16u)-r.reg)return D3DERR_INVALIDCALL;
            for(unsigned i=0;i<r.count;++i)required[r.stage-1]|=uint16_t(1u<<(r.reg+i));
        }
        // The explicit mask certifies source content and linear sampling,
        // not simply that a PC texture happens to be currently bound.
        // The existing untextured hook passes zero; no new draw is enabled.
        if(required!=verifiedLinearSourceSamplers)return D3DERR_INVALIDCALL;
        if(required[0]||required[1]){
            auto read=[](uint32_t address,void* data,size_t size){
                SIZE_T count=0;
                return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(uintptr_t(address)),
                                         data,size,&count)!=FALSE&&count==size;
            };
            std::array<uint8_t,565> consumer{};std::array<uint8_t,202> sampler{};
            std::array<uint8_t,32> hash{};
            if(!read(0x005a3e05,consumer.data(),consumer.size())||!Digest(consumer,hash)||
               Hex(hash)!=L"e986f4dba2039a3be5cda76b4483de4570ab7b49b005a718250eeaf055dc28ff"||
               !read(0x005a3d3b,sampler.data(),sampler.size())||!Digest(sampler,hash)||
               Hex(hash)!=L"cbfddd1ecbd328be50f1c292cb3d1e4bdc106d0c128c4e221cccee206ad22e8e")return D3DERR_INVALIDCALL;
            OriginalPcRoutes pc;
            const auto* shared=FindSharedPass(effect,ordinal);
            std::vector<SharedTextureRoute> routes;
            if(!shared||!ReadOriginalPcRoutes(read,effectObject,pc)||pc.ordinal!=ordinal||pc.passes!=shared->passes||
               !BuildSharedTextureRoutes(std::span<const OriginalPcRoute>(pc.rows),runs,
                    std::span<const uint8_t>(material.textureValid).first(material.count),routes))
                return D3DERR_INVALIDCALL;
            for(const auto& route:routes){
                const auto* expected=Texture(additional,route.stage,route.xboxSampler);
                TextureInput captured;ComPtr<IDirect3DBaseTexture9> texture;
                if(!expected||!expected->valid||!expected->texture||expected->sampler[D3DSAMP_SRGBTEXTURE-1]||
                   !CaptureOriginalBoundTexture(dev,route.stage,route.pcSampler,material.slots[route.slot],captured,texture)||
                   captured.texture!=expected->texture||captured.sampler!=expected->sampler)return D3DERR_INVALIDCALL;
                retained.push_back(std::move(texture));
            }
        }
        std::array<MaterialBlock,4> blocks{};
        blocks[1]=material.Floats();blocks[3]=pixelOffset;
        return ExecuteFromOriginalGlobal(dev,effect,ordinal,effectObject,alpha,alphaKnown,blocks,additional,
                                         std::forward<Draw>(draw),attempted,restored);
    }
};
}
