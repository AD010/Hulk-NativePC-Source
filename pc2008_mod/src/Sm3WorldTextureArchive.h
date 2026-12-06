#pragma once
#include "Sm3NativeBank.h"
#include "Sm3WorldTextureCatalog.h"
#include "Sm3WorldTextureGeneration.h"
#include "Sm3CompleteTextureCoverage.h"
#include "Sm3WorldHdOverrides.h"
#include "Sm3WorldMaterialCatalog.h"
#include "Sm3WorldGammaPlan.h"
#include "Sm3WorldSignedSources.h"
#include "Sm3AuthoredPass.h"
#include "Sm3AuthoredSourceSigns.h"
#include "Sm3AuthoredTextureCatalog.h"
#include "Sm3OwnedExternalTextures.h"
namespace hulkpc::sm3 {
// Device-local owner. No global COM pointers and no original engine memory
// is interpreted as a texture object. The archive stays read-locked.
// Caller must create/destroy this owner on the original render thread.
class WorldTextureArchive {
    HANDLE file_=INVALID_HANDLE_VALUE,hdFile_=INVALID_HANDLE_VALUE,authoredFile_=INVALID_HANDLE_VALUE;
    AuthoredTextureCatalog authoredTextures_;
    WorldTextureCatalog catalog_;
    WorldHdOverrides hd_;
    WorldMaterialCatalog materials_;
    WorldGammaPlan gammaPlan_;
    AuthoredSourceSigns authoredSigns_;
    IDirect3DDevice9* device_=nullptr; // borrowed, owner must outlive us
    struct Entry {uint32_t id{};uint64_t touched{};size_t bytes{};ComPtr<IDirect3DBaseTexture9> texture;};
    std::vector<Entry> cache_;
    size_t used_=0;
    uint64_t clock_=0;
    static constexpr size_t Budget=64u<<20;
    bool ReadTexture(const WorldTextureRecord& r,std::vector<uint8_t>& out) {
        LARGE_INTEGER at{};at.QuadPart=r.offset;
        std::vector<uint8_t> b(r.bytes);DWORD got=0;
        std::array<uint8_t,32> digest{};
        const auto* extra=authoredTextures_.Find(r.id);
        HANDLE source=extra && &extra->texture==&r?authoredFile_:(hd_.Find(r.id)==&r?hdFile_:file_);
        if(source==INVALID_HANDLE_VALUE||!SetFilePointerEx(source,at,nullptr,FILE_BEGIN)||
           !ReadFile(source,b.data(),r.bytes,&got,nullptr)||got!=r.bytes||!Digest(b,digest)||digest!=r.digest)return false;
        out=std::move(b);return true;
    }
public:
    WorldTextureArchive()=default;
    WorldTextureArchive(const WorldTextureArchive&)=delete;
    WorldTextureArchive& operator=(const WorldTextureArchive&)=delete;
    ~WorldTextureArchive(){Close();}
    void Close() noexcept {
        cache_.clear();used_=0;clock_=0;device_=nullptr;
        if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
        if(hdFile_!=INVALID_HANDLE_VALUE){CloseHandle(hdFile_);hdFile_=INVALID_HANDLE_VALUE;}
        if(authoredFile_!=INVALID_HANDLE_VALUE){CloseHandle(authoredFile_);authoredFile_=INVALID_HANDLE_VALUE;}
        authoredTextures_=AuthoredTextureCatalog{};
        catalog_=WorldTextureCatalog{};hd_=WorldHdOverrides{};materials_=WorldMaterialCatalog{};gammaPlan_=WorldGammaPlan{};authoredSigns_=AuthoredSourceSigns{};
    }
    bool Open(const std::filesystem::path& bridge) {
        return OpenPaths(bridge/L"Data",bridge/L"SM3",false,0);
    }
    // Explicit direct resource path. Caller supplies the authenticated
    // original game root (or an isolated owner-only staging probe).
    // This is resource access, not permission to replace a live Draw.
    bool OpenDirect(const std::filesystem::path& gameRoot,unsigned generation) {
        return OpenPaths(gameRoot/L"Data",gameRoot/L"HulkBridge"/L"SM3",true,generation);
    }
    // Transactional opening of the complete authored texture namespace,
    // independent of the compiled shader program bank. Failure closes
    // only the archive opened by this call; existing owners are untouched.
    bool OpenCompleteDirect(const std::filesystem::path& gameRoot,unsigned generation,
                            CompleteTextureCoverage& out) {
        if(file_!=INVALID_HANDLE_VALUE)return false;
        try {
            const auto sm3Root=gameRoot/L"HulkBridge"/L"SM3";
            std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
            AuthoredMaterialCatalog authored;
            if(!ReadPrivate(sm3Root/L"HSM3WIR2.bin",AuthoredMaterialBankBytes,bytes)||
               !Digest(bytes,digest)||Hex(digest)!=AuthoredMaterialBankSha||!authored.Parse(bytes))return false;
            CompleteTextureCoverage coverage;
            if(!OpenDirect(gameRoot,generation)||!OpenAuthoredSigns(sm3Root)||
               !OpenAuthoredTextures(sm3Root)||
               !VerifyCompleteTextureSources(catalog_.Rows(),authoredTextures_.Rows(),authored.Rows(),
                   [this](uint32_t id){WorldSourceSign sign;return authoredSigns_.Sign(id,sign);},coverage)){
                Close();return false;
            }
            out=coverage;return true;
        }catch(...){Close();return false;}
    }
private:
    bool OpenPaths(const std::filesystem::path& dataRoot,const std::filesystem::path& sm3Root,
                   bool direct,unsigned requested) {
        if(file_!=INVALID_HANDLE_VALUE)return false;
        std::vector<uint8_t> b,w;std::array<uint8_t,32> digest{};
        WorldTextureCatalog catalog;WorldMaterialCatalog materials;
        const auto indexLimit=WorldTextureIndexReadLimit(direct,requested);
        if(!indexLimit||!ReadPrivate(dataRoot/L"index.ind",indexLimit,b)||!Digest(b,digest))return false;
        WorldTextureGeneration generation;
        if(!SelectWorldTextureGeneration(direct,requested,b.size(),Hex(digest),generation))return false;
        const auto archiveBytes=generation.archiveBytes;
        const auto archiveFooter=generation.footer;
        const auto catalogHash=generation.catalogSha;
        const auto archiveHash=generation.archiveSha;
        if(!ReadPrivate(sm3Root/L"HSM3TEX1.bin",WorldTextureCatalogBytes,b)||
           !Digest(b,digest)||Hex(digest)!=catalogHash||
           !catalog.Parse(b,archiveBytes)||Hex(catalog.ArchiveDigest())!=archiveHash||
           !ReadPrivate(sm3Root/L"HSM3WIR1.bin",238892,w)||!Digest(w,digest)||
           Hex(digest)!=L"0a6e9d2c4f125402abd47450a83ae843c5d0735554e7d4dc6cdc76c93454ea56"||!materials.Parse(w))return false;
        for(const auto& r:catalog.Rows())if(uint64_t(r.offset)+r.bytes>archiveFooter)return false;
        for(const auto& r:materials.Rows())for(auto id:r.material.textures)if(!catalog.Find(id))return false;
        // Each DDS is authenticated before upload; no whole-ARC hash on
        // the render thread. The staged resource set verifies the complete ARC.
        HANDLE f=CreateFileW((dataRoot/L"TEXTURES.ARC").c_str(),GENERIC_READ,FILE_SHARE_READ,
                             nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(f==INVALID_HANDLE_VALUE)return false;
        BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
        DWORD footer=0,got=0;
        if(!GetFileInformationByHandle(f,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !GetFileSizeEx(f,&size)||size.QuadPart!=static_cast<LONGLONG>(archiveBytes)||
           !ReadFile(f,&footer,4,&got,nullptr)||got!=4||footer!=archiveFooter){
            CloseHandle(f);return false;
        }
        // World passes always use the source Xbox DDS, even when the
        // general PC archive retains a lower-quality shared texture.
        HANDLE hd=CreateFileW((sm3Root/L"HSM3HDX1.bin").c_str(),GENERIC_READ,FILE_SHARE_READ,
                              nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(hd==INVALID_HANDLE_VALUE){CloseHandle(f);return false;}
        struct Guard {HANDLE h;~Guard(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} baseGuard{f},hdGuard{hd};
        std::array<uint8_t,WorldHdDirectoryBytes> directory{};
        WorldHdOverrides overrides;
        if(!GetFileInformationByHandle(hd,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !GetFileSizeEx(hd,&size)||size.QuadPart!=WorldHdArchiveBytes||
           !ReadFile(hd,directory.data(),static_cast<DWORD>(directory.size()),&got,nullptr)||got!=directory.size()||
           !Digest(directory,digest)||Hex(digest)!=L"d3889c6682afaf4996e76de7294b4289839be3b7406fe49706d0be27624c5136"||
           !overrides.Parse(directory,catalog))return false;
        catalog_=std::move(catalog);hd_=std::move(overrides);materials_=std::move(materials);
        file_=f;hdFile_=hd;baseGuard.h=hdGuard.h=INVALID_HANDLE_VALUE;return true;
    }
public:
    // Optional independent authenticated source sign plan. It is not
    // sufficient to execute a gamma-specialized native program; the caller
    // must also supply exact external texture signs and compiled ABI.
    bool OpenGammaPlan(const std::filesystem::path& sm3Root) {
        if(file_==INVALID_HANDLE_VALUE)return false;
        std::vector<uint8_t> signs,plan;std::array<uint8_t,32> digest{};
        WorldGammaPlan candidate;
        if(!ReadPrivate(sm3Root/L"HSM3SGN1.bin",WorldGammaPlan::SignBytes,signs)||
           !Digest(signs,digest)||Hex(digest)!=L"7f9a24512cf1f8a9c1a2d9dba9f8b05a41d4a6e76f7781811c62441c7a01aa88"||
           !ReadPrivate(sm3Root/L"HSM3GAM1.bin",WorldGammaPlan::PlanBytes,plan)||
           !Digest(plan,digest)||Hex(digest)!=L"f30f4fe198a1ed4da0296d4a174cd7b9cfd6a383762da7865fda2086e75070f3"||
           !candidate.Parse(signs,plan))return false;
        for(const auto& row:materials_.Rows())for(auto id:row.material.textures){
            WorldSourceSign sign;
            if(!candidate.Sign(id,sign))return false;
        }
        gammaPlan_=std::move(candidate);return true;
    }
    bool ResolveGamma(uint32_t model,uint32_t surface,uint32_t effect,uint32_t ordinal,
                      uint32_t expectedKey,const WorldExternalSigns& live,
                      WorldResolvedSigns& result)const noexcept {
        const auto* row=Material(model,surface);
        if(!row||row->key!=expectedKey||row->material.effect!=effect)return false;
        return gammaPlan_.Resolve(effect,ordinal,expectedKey,live,result);
    }
    bool ResolveVerifiedGamma(uint32_t model,uint32_t surface,uint32_t effect,uint32_t ordinal,
                              uint32_t expectedKey,const WorldPassNeeds& needs,
                              const WorldExternalSigns& live,WorldResolvedSigns& result)const noexcept {
        const auto* material=Material(model,surface);
        if(!material||material->key!=expectedKey||material->material.effect!=effect)return false;
        const auto* plan=gammaPlan_.Find(effect,ordinal,expectedKey);
        if(!plan||!MatchesWorldGammaRoute(material->material,needs,ordinal,*plan,
            [this](uint32_t id,WorldSourceSign& sign) noexcept {return gammaPlan_.Sign(id,sign);}))return false;
        return gammaPlan_.Resolve(effect,ordinal,expectedKey,live,result);
    }
    const WorldMaterialRecord* Material(uint32_t model,uint32_t ordinal)const noexcept {
        return file_!=INVALID_HANDLE_VALUE?materials_.Find(model,ordinal):nullptr;
    }
    bool OpenAuthoredSigns(const std::filesystem::path& sm3Root){
        if(file_==INVALID_HANDLE_VALUE)return false;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
        AuthoredSourceSigns candidate;
        if(!ReadPrivate(sm3Root/L"HSM3SGN2.bin",AuthoredSignBytes,bytes)||
           !Digest(bytes,digest)||Hex(digest)!=AuthoredSignSha||!candidate.Parse(bytes))return false;
        // This catalog only extends the source sign evidence. Acquire()
        // still requires a separately authenticated, supported native DDS.
        for(const auto& row:materials_.Rows())for(auto id:row.material.textures){
            WorldSourceSign full,old;
            if(!candidate.Sign(id,full)||(gammaPlan_.Sign(id,old)&&old!=full))return false;
        }
        authoredSigns_=std::move(candidate);return true;
    }
    bool SourceSign(uint32_t id,WorldSourceSign& out)const noexcept{
        return authoredSigns_.Empty()?gammaPlan_.Sign(id,out):authoredSigns_.Sign(id,out);
    }
    // Optional independent private DDS bank, not an archive-generation switch.
    // No cache invalidation is necessary: the two catalogs are disjoint.
    bool OpenAuthoredTextures(const std::filesystem::path& sm3Root){
        if(file_==INVALID_HANDLE_VALUE||authoredFile_!=INVALID_HANDLE_VALUE)return false;
        HANDLE f=CreateFileW((sm3Root/L"HSM3TEX2.bin").c_str(),GENERIC_READ,FILE_SHARE_READ,
                             nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(f==INVALID_HANDLE_VALUE)return false;
        struct Guard{HANDLE h;~Guard(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} guard{f};
        BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};DWORD got=0;
        std::vector<uint8_t> directory(AuthoredTextureDirectoryBytes);
        std::array<uint8_t,32> digest{};AuthoredTextureCatalog candidate;
        if(!GetFileInformationByHandle(f,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !GetFileSizeEx(f,&size)||size.QuadPart!=static_cast<LONGLONG>(AuthoredTextureBankBytes)||
           !ReadFile(f,directory.data(),static_cast<DWORD>(directory.size()),&got,nullptr)||got!=directory.size()||
           !Digest(directory,digest)||Hex(digest)!=AuthoredTextureDirectorySha||!candidate.Parse(directory,AuthoredTextureBankBytes))return false;
        for(const auto& row:candidate.Rows())if(catalog_.Find(row.texture.id))return false;
        authoredTextures_=std::move(candidate);authoredFile_=f;guard.h=INVALID_HANDLE_VALUE;return true;
    }
    const auto& Records()const noexcept{return catalog_.Rows();}
    const auto& AuthoredTextureRecords()const noexcept{return authoredTextures_.Rows();}
    const WorldTextureRecord* Effective(uint32_t id)const noexcept{
        if(const auto* r=authoredTextures_.Find(id))return &r->texture;
        return hd_.Effective(catalog_,id);
    }
    bool VerifyReadback(uint32_t id,IDirect3DBaseTexture9* tex){
        const auto* r=Effective(id);
        const auto* extra=authoredTextures_.Find(id);
        if(!r||!tex||tex->GetLevelCount()!=r->levels)return false;
        std::vector<uint8_t> bytes;std::array<WorldMip,14> mips{};
        if(!ReadTexture(*r,bytes)||(extra?!ValidateAuthoredDds(*extra,bytes,mips):!ValidateWorldDds(*r,bytes,mips)))return false;
        auto descMatches=[&](const D3DSURFACE_DESC& d,const WorldMip& m){
            return d.Width==m.width&&d.Height==m.height&&
                d.Format==static_cast<D3DFORMAT>(r->format)&&d.Pool==D3DPOOL_MANAGED;
        };
        if(extra&&extra->faces==6){
            if(tex->GetType()!=D3DRTYPE_CUBETEXTURE)return false;
            auto* cube=static_cast<IDirect3DCubeTexture9*>(tex);
            D3DSURFACE_DESC desc{};
            if(FAILED(cube->GetLevelDesc(0,&desc))||!descMatches(desc,mips[0]))return false;
            for(unsigned face=0;face<6;++face){
                const auto side=static_cast<D3DCUBEMAP_FACES>(face);
                auto m=mips[0];m.offset+=size_t(face)*m.rowBytes*m.rows;
                D3DLOCKED_RECT rect{};
                if(FAILED(cube->LockRect(side,0,&rect,nullptr,D3DLOCK_READONLY)))return false;
                const bool equal=EqualWorldMip(bytes,m,rect.pBits,rect.Pitch);
                if(FAILED(cube->UnlockRect(side,0))||!equal)return false;
            }
            return true;
        }
        if(tex->GetType()!=D3DRTYPE_TEXTURE)return false;
        auto* twoD=static_cast<IDirect3DTexture9*>(tex);
        for(unsigned i=0;i<r->levels;++i){
            const auto& m=mips[i];D3DSURFACE_DESC desc{};
            if(FAILED(twoD->GetLevelDesc(i,&desc))||!descMatches(desc,m))return false;
            D3DLOCKED_RECT rect{};
            if(FAILED(twoD->LockRect(i,&rect,nullptr,D3DLOCK_READONLY)))return false;
            const bool equal=EqualWorldMip(bytes,m,rect.pBits,rect.Pitch);
            if(FAILED(twoD->UnlockRect(i))||!equal)return false;
        }
        return true;
    }
    // State is provided by a verified pass; a resource ID never selects
    // its sampler's filtering or sRGB behavior. Retain actual COM ownership.
    bool Acquire(IDirect3DDevice9* dev,uint32_t id,const std::array<DWORD,13>& sampler,
                 WorldTextureWitness<TextureInput>& output,ComPtr<IDirect3DBaseTexture9>& retained){
        if(!dev||(device_&&device_!=dev)||file_==INVALID_HANDLE_VALUE)return false;
        const auto* r=Effective(id);if(!r)return false;
        const auto* extra=authoredTextures_.Find(id);
        auto publish=[&](IDirect3DBaseTexture9* tex){
            tex->AddRef();ComPtr<IDirect3DBaseTexture9> ref(tex);
            WorldTextureWitness<TextureInput> witness{id,{tex,sampler,true}};
            output=witness;retained=std::move(ref);return true;
        };
        for(auto& c:cache_)if(c.id==id){c.touched=++clock_;return publish(c.texture.get());}
        std::vector<uint8_t> bytes;std::array<WorldMip,14> mips{};
        if(!ReadTexture(*r,bytes)||(extra?!ValidateAuthoredDds(*extra,bytes,mips):!ValidateWorldDds(*r,bytes,mips)))return false;
        ComPtr<IDirect3DBaseTexture9> tex;
        if(extra&&extra->faces==6){
            IDirect3DCubeTexture9* raw=nullptr;
            const HRESULT hr=dev->CreateCubeTexture(r->width,r->levels,0,static_cast<D3DFORMAT>(r->format),
                                                     D3DPOOL_MANAGED,&raw,nullptr);
            ComPtr<IDirect3DCubeTexture9> cube(raw);
            if(FAILED(hr)||!cube||cube->GetLevelCount()!=1)return false;
            D3DSURFACE_DESC desc{};
            if(FAILED(cube->GetLevelDesc(0,&desc))||desc.Width!=r->width||desc.Height!=r->height||
               desc.Format!=static_cast<D3DFORMAT>(r->format)||desc.Pool!=D3DPOOL_MANAGED)return false;
            for(unsigned face=0;face<6;++face){
                const auto side=static_cast<D3DCUBEMAP_FACES>(face);
                auto m=mips[0];m.offset+=size_t(face)*m.rowBytes*m.rows;
                D3DLOCKED_RECT rect{};
                if(FAILED(cube->LockRect(side,0,&rect,nullptr,0)))return false;
                const bool copied=CopyWorldMip(bytes,m,rect.pBits,rect.Pitch);
                if(FAILED(cube->UnlockRect(side,0))||!copied)return false;
            }
            tex.reset(cube.release());
        }else{
            IDirect3DTexture9* raw=nullptr;
            const HRESULT hr=dev->CreateTexture(r->width,r->height,r->levels,0,static_cast<D3DFORMAT>(r->format),
                                                D3DPOOL_MANAGED,&raw,nullptr);
            ComPtr<IDirect3DTexture9> twoD(raw);
            if(FAILED(hr)||!twoD||twoD->GetLevelCount()!=r->levels)return false;
            for(unsigned i=0;i<r->levels;++i){
                D3DSURFACE_DESC desc{};const auto& m=mips[i];
                if(FAILED(twoD->GetLevelDesc(i,&desc))||desc.Width!=m.width||desc.Height!=m.height||
                   desc.Format!=static_cast<D3DFORMAT>(r->format)||desc.Pool!=D3DPOOL_MANAGED)return false;
                D3DLOCKED_RECT rect{};
                if(FAILED(twoD->LockRect(i,&rect,nullptr,0)))return false;
                const bool copied=CopyWorldMip(bytes,m,rect.pBits,rect.Pitch);
                if(FAILED(twoD->UnlockRect(i))||!copied)return false;
            }
            tex.reset(twoD.release());
        }
        // Keep a bounded set of managed resources. Borrowed texture
        // references survive eviction and must be released by the caller.
        const size_t n=r->bytes-128;
        if(n>Budget)return false;
        while(used_>Budget-n&&!cache_.empty()){
            const auto i=std::min_element(cache_.begin(),cache_.end(),[](const auto& a,const auto& b){return a.touched<b.touched;});
            used_-=i->bytes;cache_.erase(i);
        }
        cache_.push_back({id,++clock_,n,std::move(tex)});used_+=n;device_=dev;
        return publish(cache_.back().texture.get());
    }
};
// Real native texture acquisition for an explicitly authenticated original
// model/surface. This does not select a live model ID or fabricate constants.
// The future original draw caller owns those witnesses and alpha/pass state.
template<class Draw>
HRESULT ExecuteWorldMaterialFromArchive(NativeShaderBank& bank,WorldTextureArchive& archive,
    IDirect3DDevice9* dev,uint32_t model,uint32_t surface,uint32_t expectedKey,uint32_t effect,uint32_t ordinal,
    bool alpha,bool alphaKnown,const std::array<MaterialBlock,4>& floats,
    const std::array<std::array<DWORD,13>,4>& samplers,
    std::array<MaterialTextureBlock<TextureInput>,3> otherTextures,const PassInputs& additional,
    const WorldExternalSigns& externalSigns,Draw&& draw,bool& attempted,bool& restored){
    attempted=false;restored=true;
    const auto* material=archive.Material(model,surface);
    if(!material||material->key!=expectedKey||material->material.effect!=effect)return D3DERR_INVALIDCALL;
    WorldPassNeeds needs;
    if(!GetWorldPassNeeds(bank.Materials(),material->material,ordinal,needs)||
       !ValidateWorldPassFloats(material->material,needs,floats[1],true))return D3DERR_INVALIDCALL;
    // PWL pixel variants are available only for exact resolved masks.
    // Only the independently verified authored FP16 pixel maps may use signed sampling.
    // Untyped external texture signs are never assumed linear.
    uint16_t gammaMask=0;
    if(needs.anyTextures){
        WorldResolvedSigns signs;
        if(!archive.ResolveVerifiedGamma(model,surface,effect,ordinal,expectedKey,needs,externalSigns,signs)||
           signs.gamma[0]||!ValidateSignedWorldSources(material->material,needs,signs,externalSigns,
               [&](uint32_t id){return archive.Effective(id);}))
            return D3DERR_INVALIDCALL;
        gammaMask=signs.gamma[1];
        if(gammaMask&&(!alphaKnown||!bank.Gamma().Find(effect,ordinal,gammaMask,alpha)))return D3DERR_INVALIDCALL;
        const auto* pass=bank.Materials().Find(effect,ordinal);
        if(!pass)return D3DERR_INVALIDCALL;
        // Both material and external source samplers must be linear.
        // D3DSAMP_SRGBTEXTURE is not the original Xenos PWL conversion.
        for(const auto& run:bank.Materials().Runs(*pass)){
            if(run.registerSet!=3||run.group==1)continue;
            if(run.group>=otherTextures.size())return D3DERR_INVALIDCALL;
            auto slots=otherTextures[run.group].slots;
            if(run.slot>=slots.size()||run.count>slots.size()-run.slot)return D3DERR_INVALIDCALL;
            for(unsigned i=0;i<run.count;++i)
                if(slots[run.slot+i].sampler[D3DSAMP_SRGBTEXTURE-1]!=0)return D3DERR_INVALIDCALL;
        }
    }
    std::array<WorldTextureWitness<TextureInput>,4> witnesses{};
    std::array<ComPtr<IDirect3DBaseTexture9>,4> retained;
    for(size_t i=0;i<4;++i){
        if(!(needs.materialTextures&(1u<<i)))continue;
        if(samplers[i][D3DSAMP_SRGBTEXTURE-1]!=0||
           !archive.Acquire(dev,material->material.textures[i],samplers[i],witnesses[i],retained[i]))
            return D3DERR_INVALIDCALL;
    }
    return bank.ExecuteFromWorldMaterial(dev,material->Wire(),expectedKey,effect,ordinal,alpha,alphaKnown,
        floats,witnesses,otherTextures,additional,std::forward<Draw>(draw),attempted,restored,gammaMask);
}

// Generic experimental execution path for all HSM3WIR2 source classes.
// Caller must prove original model/mesh/surface ownership, geometry, pass
// state and current dynamic inputs. No game Draw hook is installed here.
// Per-slot samplers must be verified for every actual source stage/register.
template<class Draw>
HRESULT ExecuteAuthoredMaterialFromArchive(NativeShaderBank& bank,WorldTextureArchive& archive,
    IDirect3DDevice9* dev,uint32_t model,uint32_t surface,uint32_t expectedKey,uint32_t effect,uint32_t ordinal,
    bool alpha,bool alphaKnown,std::array<MaterialBlock,4> floats,
    std::span<const std::array<DWORD,13>> samplers,
    std::array<MaterialTextureBlock<TextureInput>,3> otherTextures,const PassInputs& additional,
    const WorldExternalSigns& externalSigns,Draw&& draw,bool& attempted,bool& restored,
    const std::array<SourceSamplerOverrideBlock,3>* sourceSamplerOverrides=nullptr,
    const std::array<OwnedSourceTextureBlock,3>* ownedSourceTextures=nullptr,
    std::span<const OwnedExternalTextureWitness<IDirect3DBaseTexture9*>> externalWitnesses={}){
    attempted=false;restored=true;
    const auto* m=bank.AuthoredMaterials().Find(model,surface);
    const auto* pass=bank.Materials().Find(effect,ordinal);
    if(!dev||!alphaKnown||!m||!pass||m->key!=expectedKey||m->effect!=effect)return D3DERR_INVALIDCALL;
    const auto runs=bank.Materials().Runs(*pass);
    AuthoredPassNeeds needs;
    AuthoredFloatBlock authored;
    if(!GetAuthoredPassNeeds(*m,*pass,runs,needs)||
       !PrepareAuthoredFloats(*m,needs,floats[1],authored))return D3DERR_INVALIDCALL;
    WorldResolvedSigns signs;
    if(!ResolveAuthoredSigns(*m,needs,externalSigns,
        [&](uint32_t id,WorldSourceSign& mode){return archive.SourceSign(id,mode);},
        [&](uint32_t id){const auto* r=archive.Effective(id);return r&&IsVerifiedSignedWorldTexture(*r);},signs))
        return D3DERR_INVALIDCALL;
    const uint16_t gammaMask=signs.gamma[1];
    if(gammaMask&&!bank.Gamma().Find(effect,ordinal,gammaMask,alpha))return D3DERR_INVALIDCALL;
    if(needs.textures.any()&&samplers.size()!=m->slots)return D3DERR_INVALIDCALL;
    // Opt-in strict source-state verification before acquiring any native
    // resource. Other shader and state witnesses remain necessary.
    if((sourceSamplerOverrides&&ownedSourceTextures)||(!ownedSourceTextures&&!externalWitnesses.empty()))
        return D3DERR_INVALIDCALL;
    // A nonzero original source token is not a proof of native texture
    // identity. Require a caller-owned association for every external slot
    // when using the owned-source path. Compare the actual input before
    // retaining it; never dereference a token or an unrelated witness.
    std::vector<ComPtr<IDirect3DBaseTexture9>> externalRetained;
    if(ownedSourceTextures){
        auto read=[&](unsigned group,unsigned slot,IDirect3DBaseTexture9*& actual){
            if(group>=otherTextures.size())return false;
            const auto entries=otherTextures[group].slots;
            if(slot>=entries.size()||!entries[slot].valid||!entries[slot].texture)return false;
            actual=entries[slot].texture;return true;
        };
        if(!VerifyOwnedExternalTextures(bank.SourceTextureSlots(),bank.Materials(),effect,ordinal,
               *ownedSourceTextures,externalWitnesses,externalSigns,read))return D3DERR_INVALIDCALL;
        externalRetained.reserve(externalWitnesses.size());
        for(const auto& witness:externalWitnesses){
            IDirect3DBaseTexture9* actual=nullptr;
            if(!read(witness.group,witness.slot,actual)||actual!=witness.native)return D3DERR_INVALIDCALL;
            // The caller keeps the input alive until this reference is taken.
            IDirect3DDevice9* owner=nullptr;
            const HRESULT hr=actual->GetDevice(&owner);
            ComPtr<IDirect3DDevice9> ownerRef(owner);
            if(FAILED(hr)||owner!=dev)return D3DERR_INVALIDCALL;
            actual->AddRef();
            ComPtr<IDirect3DBaseTexture9> ref(actual);
            externalRetained.push_back(std::move(ref));
        }
    }
    if(sourceSamplerOverrides||ownedSourceTextures){
        NativeSimpleSourceSamplers verified;
        const bool resolved=ownedSourceTextures?
            bank.ResolveOwnedSourceSamplerStates(model,surface,expectedKey,effect,ordinal,*ownedSourceTextures,verified):
            bank.ResolveSimpleSourceSamplerStates(effect,ordinal,*sourceSamplerOverrides,verified);
        if(!resolved||!VerifySimpleSourceSamplerInputs(bank.Materials(),effect,ordinal,verified,
               [&](unsigned group,unsigned slot)->const std::array<DWORD,13>*{
                   if(group==1)return slot<samplers.size()?&samplers[slot]:nullptr;
                   if(group>=otherTextures.size())return nullptr;
                   const auto entries=otherTextures[group].slots;
                   return slot<entries.size()&&entries[slot].valid&&entries[slot].texture?
                       &entries[slot].sampler:nullptr;
               }))return D3DERR_INVALIDCALL;
    }
    for(const auto& run:runs){
        if(run.registerSet!=3||run.group==1)continue;
        const auto slots=otherTextures[run.group].slots;
        if(run.slot>=slots.size()||run.count>slots.size()-run.slot)return D3DERR_INVALIDCALL;
        for(unsigned i=0;i<run.count;++i)
            if(slots[run.slot+i].sampler[D3DSAMP_SRGBTEXTURE-1])return D3DERR_INVALIDCALL;
    }
    std::vector<TextureInput> textures(m->slots);
    std::vector<ComPtr<IDirect3DBaseTexture9>> retained(m->slots);
    for(unsigned slot=0;slot<m->slots;++slot){
        if(!needs.textures.test(slot))continue;
        const auto* f=m->Find(slot);
        WorldTextureWitness<TextureInput> w;
        if(!f||samplers[slot][D3DSAMP_SRGBTEXTURE-1]||
           !archive.Acquire(dev,f->words[0],samplers[slot],w,retained[slot])||w.id!=f->words[0])
            return D3DERR_INVALIDCALL;
        textures[slot]=w.input;
    }
    // Cross-group coherence must use the actual acquired material objects,
    // not resolver tokens or a second copy of the claimed native identity.
    if(ownedSourceTextures&&!VerifyOwnedMaterialTextureCoherence(bank.SourceTextureSlots(),
        bank.Materials(),*m,ordinal,*ownedSourceTextures,externalWitnesses,
        [&](unsigned slot,IDirect3DBaseTexture9*& actual){
            if(slot>=textures.size()||!textures[slot].valid||!textures[slot].texture)return false;
            actual=textures[slot].texture;return true;
        },
        [&](uint32_t id,uint32_t& mode){
            WorldSourceSign sign;
            if(!archive.SourceSign(id,sign))return false;
            mode=static_cast<uint32_t>(sign);return true;
        }))return D3DERR_INVALIDCALL;
    otherTextures[1].slots=std::span<const TextureInput>(textures);
    PassInputs in=additional;
    if(!ApplyMaterialTextures(bank.Materials(),effect,ordinal,otherTextures,in))return D3DERR_INVALIDCALL;
    floats[1]=authored.Block();
    return bank.ExecuteFromMaterialBlocks(dev,effect,ordinal,alpha,alphaKnown,floats,in,
        std::forward<Draw>(draw),attempted,restored,gammaMask,authored.partialWidth);
}
}
