#pragma once
// Native D3D9 upload for a SHA-authenticated original mesh window.
// Geometry identity does not establish material/surface ownership.
#include "Sm3NativeBank.h"
#include "Sm3GeometryView.h"
#include "Sm3GeometryCatalog.h"
#include "Sm3PcRelocatedBreakable.h"
#include "Sm3SourceBreakableSubmodels.h"
#include "Sm3OriginalMeshCrosswalk.h"
#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3OriginalFactoryWitness.h"
#include "ShaderContract.h"

namespace hulkpc::sm3 {
struct GeometryIdentity {
    uint32_t model{},sourceOffset{};
    std::array<uint8_t,32> source{},payload{};
};
inline bool GeometryDeclaration(const GeometryView& mesh,std::span<const DWORD> vs,
                   bool ordinalWitness,std::vector<D3DVERTEXELEMENT9>& out){
    if(vs.size()<3||vs.size()>131072||mesh.attributeCount<2||mesh.attributeCount>16)return false;
    std::vector<uint32_t> words(vs.begin(),vs.end());
    hulkpc::shadercache::Contract c;
    if(!hulkpc::shadercache::Parse(words.data(),words.size(),c)||
       c.version!=0xfffe0300u||c.declarations.size()%3)return false;
    std::array<std::array<bool,16>,14> required{};
    unsigned count=0;
    for(size_t at=0;at<c.declarations.size();at+=3){
        const uint32_t s=c.declarations[at+1],d=c.declarations[at+2];
        if(!(s&0x80000000u)||!(d&0x80000000u))return false;
        const unsigned kind=((d>>28)&7)|((d>>8)&24);
        if(kind!=1)continue;
        const unsigned u=s&15,j=(s>>16)&15,mask=(d>>16)&15;
        if(u>=required.size()||!mask||required[u][j])return false;
        required[u][j]=true;++count;
    }
    std::vector<D3DVERTEXELEMENT9> decl;
    for(unsigned i=0;i<mesh.attributeCount;++i){
        const auto& a=mesh.attributes[i];
        if(a.usage>=required.size()||a.index>=required[a.usage].size()||
           (a.components!=1&&a.components!=3&&a.components!=4)||a.offset+4u*a.components>mesh.stride)return false;
        if(!required[a.usage][a.index])continue;
        if(a.ordinal&&!ordinalWitness)return false;
        // D3D9 FLOAT3 supplies implicit w=1, FLOAT1 supplies y/z=0,w=1.
        const BYTE type=a.components==3?D3DDECLTYPE_FLOAT3:
                        a.components==4?D3DDECLTYPE_FLOAT4:D3DDECLTYPE_FLOAT1;
        decl.push_back({0,a.offset,type,D3DDECLMETHOD_DEFAULT,a.usage,a.index});
        --count;
    }
    if(count||decl.empty())return false;
    const D3DVERTEXELEMENT9 end=D3DDECL_END();
    decl.push_back(end);out=std::move(decl);return true;
}
class NativeGeometry {
    ComPtr<IDirect3DVertexBuffer9> vb_;
    ComPtr<IDirect3DIndexBuffer9> ib_;
    ComPtr<IDirect3DVertexDeclaration9> declaration_;
    IDirect3DDevice9* device_{};
    GeometryIdentity identity_{};
    uint32_t vertices_{},indices_{},stride_{};
    std::array<uint8_t,32> vertexShader_{};
public:
    NativeGeometry()=default;
    NativeGeometry(const NativeGeometry&)=delete;
    NativeGeometry& operator=(const NativeGeometry&)=delete;
    void Clear()noexcept{
        declaration_.reset();ib_.reset();vb_.reset();device_=nullptr;
        identity_={};vertices_=indices_=stride_=0;vertexShader_={};
    }
    HRESULT Upload(IDirect3DDevice9* dev,std::span<const uint8_t> bytes,
                   const GeometryIdentity& expected,std::span<const DWORD> vs,bool ordinalWitness){
        if(!dev)return E_POINTER;
        GeometryView g;std::array<uint8_t,32> digest{},shader{};
        if(!Digest(bytes,digest)||digest!=expected.payload||!ParseGeometry(bytes,g)||
           g.model!=expected.model||g.sourceOffset!=expected.sourceOffset||g.source!=expected.source||
           !Digest(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(vs.data()),vs.size_bytes()),shader))
            return D3DERR_INVALIDCALL;
        std::vector<D3DVERTEXELEMENT9> decl;
        if(!GeometryDeclaration(g,vs,ordinalWitness,decl))return D3DERR_INVALIDCALL;
        D3DCAPS9 caps{};HRESULT hr=dev->GetDeviceCaps(&caps);
        if(FAILED(hr))return hr;
        if(caps.VertexShaderVersion<D3DVS_VERSION(3,0)||caps.MaxStreamStride<g.stride||
           caps.MaxVertexIndex<g.vertexCount-1||caps.MaxPrimitiveCount<g.indexCount/3)
            return D3DERR_NOTAVAILABLE;
        IDirect3DVertexDeclaration9* rawDecl=nullptr;
        hr=dev->CreateVertexDeclaration(decl.data(),&rawDecl);
        ComPtr<IDirect3DVertexDeclaration9> declaration(rawDecl);
        if(FAILED(hr)||!declaration)return FAILED(hr)?hr:E_FAIL;
        IDirect3DVertexBuffer9* rawVB=nullptr;
        hr=dev->CreateVertexBuffer(static_cast<UINT>(g.vertices.size()),D3DUSAGE_WRITEONLY,0,
                                   D3DPOOL_MANAGED,&rawVB,nullptr);
        ComPtr<IDirect3DVertexBuffer9> vb(rawVB);
        if(FAILED(hr)||!vb)return FAILED(hr)?hr:E_FAIL;
        IDirect3DIndexBuffer9* rawIB=nullptr;
        hr=dev->CreateIndexBuffer(static_cast<UINT>(g.indices.size()),D3DUSAGE_WRITEONLY,
                                  D3DFMT_INDEX16,D3DPOOL_MANAGED,&rawIB,nullptr);
        ComPtr<IDirect3DIndexBuffer9> ib(rawIB);
        if(FAILED(hr)||!ib)return FAILED(hr)?hr:E_FAIL;
        auto fill=[](auto* buffer,std::span<const uint8_t> source){
            void* dst=nullptr;HRESULT h=buffer->Lock(0,static_cast<UINT>(source.size()),&dst,0);
            if(FAILED(h))return h;
            if(!dst){buffer->Unlock();return E_FAIL;}
            std::memcpy(dst,source.data(),source.size());return buffer->Unlock();
        };
        hr=fill(vb.get(),g.vertices);if(FAILED(hr))return hr;
        hr=fill(ib.get(),g.indices);if(FAILED(hr))return hr;
        Clear();vb_=std::move(vb);ib_=std::move(ib);declaration_=std::move(declaration);
        device_=dev;identity_=expected;vertices_=g.vertexCount;indices_=g.indexCount;stride_=g.stride;
        vertexShader_=shader;return S_OK;
    }
    // Caller must be inside the pass executor's D3DSBT_ALL transaction,
    // with a separately proven effect/material/surface identity. No hook.
    HRESULT Draw(IDirect3DDevice9* dev,const GeometryIdentity& owner){
        if(!dev||dev!=device_||!declaration_||!vb_||!ib_||
           owner.model!=identity_.model||owner.sourceOffset!=identity_.sourceOffset||
           owner.source!=identity_.source||owner.payload!=identity_.payload)return D3DERR_INVALIDCALL;
        IDirect3DVertexShader9* raw=nullptr;HRESULT hr=dev->GetVertexShader(&raw);
        ComPtr<IDirect3DVertexShader9> vs(raw);
        if(FAILED(hr)||!vs)return FAILED(hr)?hr:D3DERR_INVALIDCALL;
        UINT size=0;hr=vs->GetFunction(nullptr,&size);
        if(FAILED(hr)||size<12||size>524288||size%4)return FAILED(hr)?hr:D3DERR_INVALIDCALL;
        std::vector<uint8_t> code(size);UINT got=size;std::array<uint8_t,32> digest{};
        hr=vs->GetFunction(code.data(),&got);
        if(FAILED(hr)||got!=size||!Digest(code,digest)||digest!=vertexShader_)return D3DERR_INVALIDCALL;
        hr=dev->SetVertexDeclaration(declaration_.get());if(FAILED(hr))return hr;
        hr=dev->SetStreamSourceFreq(0,1);if(FAILED(hr))return hr;
        hr=dev->SetStreamSource(0,vb_.get(),0,stride_);if(FAILED(hr))return hr;
        hr=dev->SetIndices(ib_.get());if(FAILED(hr))return hr;
        return dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,vertices_,0,indices_/3);
    }
};

// Device-local private geometry reader. Only an independently authenticated
// source catalog and owner row may supply the original mesh to the uploader.
// The live caller must still authenticate the current effect/pass, render
// item, state and shader. No draw hook or default activation here.
class GeometryArchive {
    HANDLE file_=INVALID_HANDLE_VALUE;
    GeometryCatalog catalog_;
    SourceBreakableStageCatalog sourceStages_;
    SourceBreakableRecordBank sourceRecords_;
    SourceBreakableFooterBank sourceFooters_;
    AliasOwnerCrosswalk aliasOwners_;
public:
    GeometryArchive()=default;
    GeometryArchive(const GeometryArchive&)=delete;
    GeometryArchive& operator=(const GeometryArchive&)=delete;
    ~GeometryArchive(){Close();}
    void Close()noexcept{
        if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
        aliasOwners_=AliasOwnerCrosswalk{};
        sourceFooters_=SourceBreakableFooterBank{};
        sourceRecords_=SourceBreakableRecordBank{};
        sourceStages_=SourceBreakableStageCatalog{};
        catalog_=GeometryCatalog{};
    }
    bool Open(const std::filesystem::path& root,const AuthoredMaterialCatalog& materials){
        if(file_!=INVALID_HANDLE_VALUE)return false;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};GeometryCatalog candidate;
        if(!ReadPrivate(root/L"HSM3GIX1.bin",GeometryCatalogBytes,bytes)||!Digest(bytes,digest)||
           Hex(digest)!=GeometryCatalogSha||!candidate.Parse(bytes,GeometryBankBytes))return false;
        for(const auto& row:candidate.Rows()){
            const auto* m=materials.Find(row.model,row.surface);
            if(!m||m->classId!=row.classId)return false;
        }
        HANDLE f=CreateFileW((root/L"geometry.bin").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                             OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(f==INVALID_HANDLE_VALUE)return false;
        struct Guard{HANDLE h;~Guard(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} guard{f};
        BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
        if(!GetFileInformationByHandle(f,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !GetFileSizeEx(f,&size)||size.QuadPart!=static_cast<LONGLONG>(GeometryBankBytes))return false;
        catalog_=std::move(candidate);file_=f;guard.h=INVALID_HANDLE_VALUE;return true;
    }
    const GeometryCatalogRecord* Find(uint32_t model,uint32_t group,uint32_t mesh)const noexcept{
        return file_!=INVALID_HANDLE_VALUE?catalog_.Find(model,group,mesh):nullptr;
    }
    bool ReadRecord(const GeometryCatalogRecord& row,std::vector<uint8_t>& output){
        if(file_==INVALID_HANDLE_VALUE||Find(row.model,row.group,row.mesh)!=&row)return false;
        LARGE_INTEGER at{};at.QuadPart=static_cast<LONGLONG>(row.offset);
        std::vector<uint8_t> bytes(row.bytes);DWORD got=0;std::array<uint8_t,32> digest{};GeometryView view;
        if(!SetFilePointerEx(file_,at,nullptr,FILE_BEGIN)||!ReadFile(file_,bytes.data(),row.bytes,&got)||
           got!=row.bytes||!Digest(bytes,digest)||digest!=row.payload||!MatchesGeometryRecord(row,bytes,view))return false;
        output=std::move(bytes);return true;
    }
    // Separate source and native IDs for independently converted model
    // variants. Does not publish a game hook or select a shader pass.
    bool OpenAliasOwners(const std::filesystem::path& root,const AuthoredMaterialCatalog& materials){
        if(file_==INVALID_HANDLE_VALUE||!aliasOwners_.Rows().empty())return false;
        std::vector<uint8_t> bytes;
        return ReadPrivate(root/L"HSM3AOW1.bin",AliasOwnerBankBytes,bytes)&&
            aliasOwners_.Load(bytes,catalog_,materials,[](auto b,auto& d){return Digest(b,d);});
    }
    // Caller authenticates the original executable, retains the exact model
    // stream consumed by the loader and protects its live ownership. The
    // returned source ID/key/effect, not the native alias ID, must select
    // the source shader/material in ExecuteAuthoredMaterialFromArchive.
    template<class Read>
    HRESULT UploadAliasRigid(IDirect3DDevice9* dev,Read& read,const OriginalModelMeshOwner& owner,
        uint32_t item,uint32_t shader,std::span<const uint8_t> loadedModel,
        const AuthoredMaterialCatalog& materials,std::span<const DWORD> vs,bool ordinalWitness,
        NativeGeometry& geometry,GeometryIdentity& output,AliasOwnerMesh& resolved){
        if(!dev)return E_POINTER;
        const auto* pair=aliasOwners_.Resolve(read,[](auto b,auto& d){return Digest(b,d);},
            [](auto& reader,uint32_t i,uint32_t s,uint32_t cls){
                OriginalFactoryWitness witness{};
                return ReadOriginalFactoryWitness(reader,i,s,cls,witness);
            },owner,item,shader,loadedModel);
        if(!pair)return D3DERR_INVALIDCALL;
        const auto* r=Find(pair->source,pair->group,pair->mesh);
        const auto* m=materials.Find(pair->source,pair->surface);
        if(!r||!m||r->paletteCount||r->surface!=pair->surface||r->classId!=pair->sourceClass||
           r->vertices!=pair->vertices||r->indices!=pair->indices||m->classId!=pair->sourceClass||
           m->key!=pair->sourceKey||m->effect!=pair->effect)return D3DERR_INVALIDCALL;
        std::vector<uint8_t> bytes;if(!ReadRecord(*r,bytes))return D3DERR_INVALIDCALL;
        const GeometryIdentity id{r->model,r->sourceOffset,r->source,r->payload};
        const HRESULT hr=geometry.Upload(dev,bytes,id,vs,ordinalWitness);
        if(SUCCEEDED(hr)){output=id;resolved=*pair;}
        return hr;
    }
    // Explicit source-only path. The input must be the original canonical
    // pre-relocation record, not an existing PC instance or an inferred ID.
    // Caller still proves actual stage/group/mesh selection, material/pass,
    // shader and render-state ownership. No original game Draw hook here.
    bool OpenBreakableStages(const std::filesystem::path& root){
        if(file_==INVALID_HANDLE_VALUE||!sourceStages_.Records().empty())return false;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
        SourceBreakableStageCatalog candidate;
        if(!ReadPrivate(root/L"HSM3BST1.bin",SourceBreakableCatalogBytes,bytes)||
           !Digest(bytes,digest)||Hex(digest)!=SourceBreakableCatalogSha||
           !candidate.Parse(bytes,catalog_))return false;
        sourceStages_=std::move(candidate);return true;
    }
    // Optional private original record stream. Never use it in place of
    // a capture of the actual game's serialized resource.
    bool OpenBreakableSourceRecords(const std::filesystem::path& root){
        if(file_==INVALID_HANDLE_VALUE||sourceStages_.Records().empty())return false;
        std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};
        if(!ReadPrivate(root/L"canonical_qds.bin",SourceBreakableCanonicalBytes,bytes)||
           !Digest(bytes,digest)||Hex(digest)!=SourceBreakableCanonicalSha)return false;
        return sourceRecords_.Load(std::move(bytes),sourceStages_,catalog_,
            [](std::span<const uint8_t> b,std::array<uint8_t,32>& d){return Digest(b,d);});
    }
    // Caller supplies the independently captured pre-relocation load and
    // protects game-object/resource lifetimes for the entire observation.
    // This is not an active original Draw hook.
    template<class Read>
    bool ResolveObservedSourceStage(Read&& read,uint32_t object,uint32_t loadedResource,
        uint32_t loadedQd,uint32_t loadedRelative,std::span<const uint8_t> loadedBytes,
        SourceBreakableStage& stage,std::span<const GeometryCatalogRecord>& rows)const{
        if(file_==INVALID_HANDLE_VALUE)return false;
        PcBreakableResourceWitness w{};
        return ObservePcBreakableResource(read,object,w)&&
            ResolveObservedPcSourceStage(w,loadedResource,loadedQd,loadedRelative,loadedBytes,
                sourceRecords_,sourceStages_,catalog_,
                [](std::span<const uint8_t> b,std::array<uint8_t,32>& d){return Digest(b,d);},
                stage,rows);
    }
    // Verify the actual loaded and relocated payload without a stream hook.
    // Game thread, stable resource/model lifetimes and active mesh ownership
    // are still required; a serialized header identity is not inferred.
    template<class Read>
    bool ResolveRelocatedSourceStage(Read&& read,uint32_t object,
        SourceBreakableStage& stage,std::span<const GeometryCatalogRecord>& rows)const{
        if(file_==INVALID_HANDLE_VALUE)return false;
        return ResolveRelocatedPcSourceStage(read,object,sourceRecords_,sourceStages_,catalog_,
            [](std::span<const uint8_t> b,std::array<uint8_t,32>& d){return Digest(b,d);},stage,rows);
    }
    template<class Read>
    bool ResolveRelocatedSourceFooter(Read&& read,uint32_t object,
        SourceBreakableStage& stage,std::span<const uint8_t>& footer)const{
        SourceBreakableStage candidate{};
        std::span<const GeometryCatalogRecord> rows;
        std::span<const uint8_t> selected;
        if(!ResolveRelocatedSourceStage(read,object,candidate,rows)||
           !sourceFooters_.Resolve(candidate,selected))return false;
        stage=candidate;footer=selected;return true;
    }
    // Resolve main/disabled submodel ordinals only for the actual native
    // model with the same resource key and original submodel ID table.
    // Caller retains the object/model and owns the game-thread lifetime.
    // Not an active geometry replacement or visibility decision.
    template<class Read>
    bool ResolveRelocatedSourceSubmodels(Read&& read,uint32_t object,uint32_t nativeModel,
        SourceBreakableStage& stage,SourceBreakableSubmodels& submodels)const{
        SourceBreakableStage candidate{};std::span<const GeometryCatalogRecord> meshes;
        std::span<const uint8_t> footer;SourceBreakableSubmodels selected{};
        if(!ResolveRelocatedSourceStage(read,object,candidate,meshes)||
           !sourceFooters_.Resolve(candidate,footer)||
           !ResolvePcBreakableSubmodels(read,nativeModel,candidate,footer,meshes,selected))return false;
        stage=candidate;submodels=selected;return true;
    }
    // The footer bank supplies the original PC-endian serialized collision
    // section; it does not instantiate the native model or Havok object.
    bool OpenBreakableFooters(const std::filesystem::path& root){
        if(file_==INVALID_HANDLE_VALUE||sourceStages_.Records().empty()||
           !sourceFooters_.Rows().empty())return false;
        std::vector<uint8_t> bytes;
        if(!ReadPrivate(root/L"HSM3BFT1.bin",SourceBreakableFooterBankBytes,bytes))return false;
        return sourceFooters_.Load(std::move(bytes),catalog_,
            [](std::span<const uint8_t> b,std::array<uint8_t,32>& d){return Digest(b,d);});
    }
    // Both outputs refer to one independently observed source stage. The
    // consumer must protect lifetimes and use the original native reader.
    template<class Read>
    bool ResolveObservedSourceFooter(Read&& read,uint32_t object,uint32_t loadedResource,
        uint32_t loadedQd,uint32_t loadedRelative,std::span<const uint8_t> loadedBytes,
        SourceBreakableStage& stage,std::span<const uint8_t>& footer)const{
        SourceBreakableStage candidate{};
        std::span<const GeometryCatalogRecord> meshes;
        std::span<const uint8_t> selected;
        if(!ResolveObservedSourceStage(read,object,loadedResource,loadedQd,loadedRelative,loadedBytes,candidate,meshes)||
           !sourceFooters_.Resolve(candidate,selected))return false;
        stage=candidate;footer=selected;return true;
    }
    bool ResolveSourceStage(uint32_t qd,uint32_t ordinal,std::span<const uint8_t> canonical,
                            SourceBreakableStage& stage,std::span<const GeometryCatalogRecord>& rows)const{
        if(file_==INVALID_HANDLE_VALUE)return false;
        return sourceStages_.Resolve(qd,ordinal,canonical,catalog_,
            [](std::span<const uint8_t> b,std::array<uint8_t,32>& d){return Digest(b,d);},stage,rows);
    }
    HRESULT UploadSourceRigid(IDirect3DDevice9* dev,uint32_t qd,uint32_t ordinal,
        std::span<const uint8_t> canonical,uint32_t expectedModel,uint32_t group,uint32_t mesh,
        uint32_t surface,uint32_t classId,uint32_t key,uint32_t effect,const AuthoredMaterialCatalog& materials,
        std::span<const DWORD> vs,bool ordinalWitness,NativeGeometry& geometry,GeometryIdentity& output){
        if(!dev)return E_POINTER;
        SourceBreakableStage stage;std::span<const GeometryCatalogRecord> rows;
        if(!expectedModel||!ResolveSourceStage(qd,ordinal,canonical,stage,rows)||
           stage.model!=expectedModel)return D3DERR_INVALIDCALL;
        return UploadResolvedSourceRigid(dev,stage,rows,expectedModel,group,mesh,surface,classId,key,effect,
                                         materials,vs,ordinalWitness,geometry,output);
    }
    template<class Read>
    HRESULT UploadRelocatedSourceRigid(IDirect3DDevice9* dev,Read&& read,uint32_t object,
        uint32_t expectedModel,uint32_t group,uint32_t mesh,uint32_t surface,uint32_t classId,uint32_t key,
        uint32_t effect,const AuthoredMaterialCatalog& materials,std::span<const DWORD> vs,
        bool ordinalWitness,NativeGeometry& geometry,GeometryIdentity& output){
        if(!dev)return E_POINTER;
        SourceBreakableStage stage{};std::span<const GeometryCatalogRecord> rows;
        if(!ResolveRelocatedSourceStage(read,object,stage,rows)||stage.model!=expectedModel)return D3DERR_INVALIDCALL;
        return UploadResolvedSourceRigid(dev,stage,rows,expectedModel,group,mesh,surface,classId,key,effect,
                                         materials,vs,ordinalWitness,geometry,output);
    }
private:
    HRESULT UploadResolvedSourceRigid(IDirect3DDevice9* dev,const SourceBreakableStage& stage,
        std::span<const GeometryCatalogRecord> rows,uint32_t expectedModel,uint32_t group,uint32_t mesh,
        uint32_t surface,uint32_t classId,uint32_t key,uint32_t effect,const AuthoredMaterialCatalog& materials,
        std::span<const DWORD> vs,bool ordinalWitness,NativeGeometry& geometry,GeometryIdentity& output){
        if(!dev||!expectedModel||stage.model!=expectedModel)return D3DERR_INVALIDCALL;
        const auto* r=Find(expectedModel,group,mesh);
        const auto* m=materials.Find(expectedModel,surface);
        if(!r||!m||!std::any_of(rows.begin(),rows.end(),[&](const auto& row){return &row==r;})||
           r->source!=stage.sourceModel||r->paletteCount||r->surface!=surface||r->classId!=classId||
           m->classId!=classId||m->key!=key||m->effect!=effect)return D3DERR_INVALIDCALL;
        std::vector<uint8_t> bytes;if(!ReadRecord(*r,bytes))return D3DERR_INVALIDCALL;
        GeometryIdentity id{r->model,r->sourceOffset,r->source,r->payload};
        const HRESULT hr=geometry.Upload(dev,bytes,id,vs,ordinalWitness);
        if(SUCCEEDED(hr))output=id;
        return hr;
    }
public:
    // Rigid source geometry can be uploaded only when the exact previously
    // authenticated PC/USA mesh pair selects this source ordinal and material.
    // Skinned records retain their palette in the index but need a separate
    // verified bone-matrix producer. Never infer that producer from counts.
    HRESULT UploadRigid(IDirect3DDevice9* dev,const OriginalMeshPair& pair,const AuthoredMaterialCatalog& materials,
                        std::span<const DWORD> vs,bool ordinalWitness,NativeGeometry& geometry,GeometryIdentity& output){
        if(!dev)return E_POINTER;
        const auto* r=Find(pair.model,pair.xboxGroup,pair.xboxMesh);
        const auto* m=materials.Find(pair.model,pair.xboxOrdinal);
        if(!r||!m||r->paletteCount||r->surface!=pair.xboxOrdinal||r->classId!=pair.xboxClass||
           m->classId!=pair.xboxClass||m->key!=pair.xboxKey||r->vertices!=pair.vertices||
           r->indices/3!=pair.triangles)return D3DERR_INVALIDCALL;
        std::vector<uint8_t> bytes;if(!ReadRecord(*r,bytes))return D3DERR_INVALIDCALL;
        GeometryIdentity id{r->model,r->sourceOffset,r->source,r->payload};
        const HRESULT hr=geometry.Upload(dev,bytes,id,vs,ordinalWitness);
        if(SUCCEEDED(hr))output=id;
        return hr;
    }
};
}
