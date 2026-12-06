#include "Sm3OriginalModelLifetime.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
struct Memory {
    std::map<uint32_t,uint8_t> bytes;
    bool operator()(uint32_t p,void* dst,size_t n)const{
        auto* d=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto x=bytes.find(p+uint32_t(i));if(x==bytes.end())return false;d[i]=x->second;}return true;
    }
    void write(uint32_t p,const void* src,size_t n){auto d=static_cast<const uint8_t*>(src);for(size_t i=0;i<n;++i)bytes[p+uint32_t(i)]=d[i];}
    void u(uint32_t p,uint32_t v){write(p,&v,4);}
    void arr(uint32_t p,uint32_t ptr,uint32_t count){u(p,count?ptr|1u:0u);u(p+4,count);u(p+8,count);}
};
static void unit(){
    OriginalModelLifetime registry;AliasOwnerCrosswalk bank;
    assert(!registry.Register(bank,{}, {},[](auto,auto&){return true;}));
    auto read=[](uint32_t,void*,size_t){return false;};AliasOwnerMesh result{};
    auto factory=[](auto&,uint32_t,uint32_t,uint32_t){return true;};
    assert(!registry.Observe(bank,read,[](auto,auto&){return true;},factory,0,0,0,0,0,result));
    assert(!ModelPublicationMatches(read,0,1));
    std::array<uint8_t,8> patch{};assert(!ModelCleanupPatch(0,patch));
    unsigned n=0;
    for(uint32_t target:{0x10000u,0x5b3317u,0x80000000u,0xfffffff0u}){
        assert(ModelCleanupPatch(target,patch));
        assert(std::equal(patch.begin(),patch.begin()+4,ModelCleanupOriginal.begin()));
        assert(ModelCleanupCall+5u+GeoU32(patch.data()+4)==target);++n;
        if(target==0x5b3317u)assert(patch==ModelCleanupOriginal);
    }
    // Independent portable tree checks also run in normal CTest without
    // the private corpus. Compare the actual unsigned search branch.
    constexpr uint32_t model=0x10000,root=0x20000,leaf=0x30000,id=0xf0000001;
    Memory mem;mem.u(model,0x7fd078);mem.u(model+8,0x877860);mem.u(model+12,id);
    mem.u(0x877880,root);mem.u(root,0);mem.u(root+4,leaf);mem.u(root+0x14,0x7fffffffu);mem.u(root+0x18,0x40000);
    mem.u(leaf,0);mem.u(leaf+4,0);mem.u(leaf+0x14,id);mem.u(leaf+0x18,model);
    assert(ModelPublicationMatches(mem,model,id));
    unsigned rootReads=0;
    auto changing=[&](uint32_t addr,void* dst,size_t count){
        if(addr==0x877880&&count==4&&++rootReads==2){uint32_t changed=0;std::memcpy(dst,&changed,4);return true;}
        return mem(addr,dst,count);
    };
    assert(!ModelPublicationMatches(changing,model,id));
    mem.u(root+4,root);assert(!ModelPublicationMatches(mem,model,id));mem.u(root+4,leaf);
    mem.u(leaf+0x18,model+4);assert(!ModelPublicationMatches(mem,model,id));
    mem.u(leaf+0x18,model);assert(ModelPublicationMatches(mem,model,id));
    unsigned acquired=0,released=0,inspected=0;
    auto release=[&]()noexcept{++released;};auto inspect=[&]{++inspected;return true;};
    assert(!WithModelManagerSnapshot([&]{++acquired;return false;},release,inspect));
    assert(acquired==1&&released==0&&inspected==0);
    auto lock=[&]{++acquired;return true;};
    assert(WithModelManagerSnapshot(lock,release,inspect));
    assert(!WithModelManagerSnapshot(lock,release,[]{return false;}));
    try{WithModelManagerSnapshot(lock,release,[]()->bool{throw 1;});assert(false);}catch(int value){assert(value==1);}
    assert(acquired==4&&released==3&&inspected==1);
    registry.Clear();assert(!registry.Bytes()&&!registry.Models()&&!registry.Meshes());
    std::cout<<n<<" original cleanup patch routes verified\n";
}
#ifdef HULK_STAGE_OPENSSL_TEST
static bool digest(std::span<const uint8_t> b,std::array<uint8_t,32>& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
static std::vector<uint8_t> readFile(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static void corpus(int argc,char** argv){
    auto bank=readFile(argv[1]),geo=readFile(argv[2]),mat=readFile(argv[3]),fixtures=readFile(argv[4]);
    GeometryCatalog g;AuthoredMaterialCatalog m;
    assert(g.Parse(geo,GeometryBankBytes)&&m.Parse(mat));AliasOwnerCrosswalk c;assert(c.Load(bank,g,m,digest));
    std::map<uint32_t,std::span<const uint8_t>> payloads;
    for(size_t pos=0;pos<fixtures.size();){
        assert(fixtures.size()-pos>=8);const uint32_t id=GeoU32(fixtures.data()+pos),n=GeoU32(fixtures.data()+pos+4);pos+=8;
        assert(n&&n<=fixtures.size()-pos&&payloads.emplace(id,std::span<const uint8_t>(fixtures).subspan(pos,n)).second);pos+=n;
    }
    OriginalTechniqueCatalog techniques;
    bool testTechniques=argc==7;
    if(testTechniques){MaterialRuns runs;assert(runs.Parse(readFile(argv[5]))&&techniques.Parse(readFile(argv[6]),runs));}
    unsigned techniqueOk=0,techniqueNegative=0,matched=0,unmatched=0;
    OriginalModelLifetime registry;
    unsigned ok=0,negative=0,loads=0,aliases=0;size_t bytes=0,pos=0;
    auto factory=[](Memory& r,uint32_t i,uint32_t s,uint32_t cls){OriginalFactoryWitness w{};return ReadOriginalFactoryWitness(r,i,s,cls,w);};
    for(const auto& model:c.Models()){
        auto loaded=payloads.at(model.native);bytes+=loaded.size();
        auto sourceRows=std::span<const AliasOwnerMesh>(c.Rows()).subspan(pos,model.count);pos+=model.count;
        constexpr uint32_t a=0x10000,t=0x20000,gbase=0x30000,name=0x700002,surfRows=0x800000,surfBase=0x810000,matBase=0x900000,shaderBase=0xa00000,meshBase=0xb00000,rowBase=0xc00000;
        Memory mem;mem.u(a,0x7fd078);mem.u(a+4,name);mem.u(a+8,0);mem.u(a+12,0);
        const auto nul=std::find(loaded.begin()+6,loaded.end(),0);assert(nul!=loaded.end());mem.write(name,loaded.data()+6,size_t(nul-(loaded.begin()+6))+1);
        uint32_t groups=0,surfaces=0;std::map<uint32_t,uint32_t> groupCounts;
        for(const auto& r:sourceRows){groups=std::max(groups,r.group+1);surfaces=std::max(surfaces,r.surface+1);groupCounts[r.group]=std::max(groupCounts[r.group],r.mesh+1);}
        mem.u(a+0x2c0,t);mem.u(t,0x7fadb8);mem.arr(a+0x200,gbase,groups);mem.arr(t+8,surfRows,surfaces);
        std::map<uint32_t,uint32_t> groupPtr;uint32_t cursor=rowBase;
        for(uint32_t j=0;j<groups;++j){const uint32_t n=groupCounts[j];groupPtr[j]=cursor;mem.arr(gbase+j*0x38,cursor,n);cursor+=n*12;}
        std::vector<OriginalModelMeshOwner> expected;
        for(size_t j=0;j<sourceRows.size();++j){const auto& r=sourceRows[j];const uint32_t surf=surfBase+r.surface*0x40,material=matBase+r.surface*0x80,shader=shaderBase+r.surface*0x80,mesh=meshBase+static_cast<uint32_t>(j)*0x80;
            mem.u(surfRows+4*r.surface,surf);mem.u(surf,0x7fccdc);mem.u(surf+0xc,material);mem.u(surf+0x24,r.nameHash);
            const uint32_t ma=groupPtr.at(r.group)+r.mesh*12;mem.u(ma,mesh);mem.u(ma+4,0);mem.u(ma+8,r.surface);
            mem.u(mesh,0x8021a8);mem.u(mesh+0xc,r.vertices);mem.u(mesh+0x10,r.indices);
            const OriginalFactorySpec* spec=nullptr;for(const auto& f:OriginalFactorySpecs)if(f.classId==r.pcClass)spec=&f;assert(spec);
            mem.u(material,0x007fc2c0);mem.u(material+0x2c,shader);mem.u(shader,0x007fba68);mem.u(shader+0xc,spec->type);mem.u(shader+0x10,spec->mode);mem.u(shader+0x18,spec->classId);mem.u(shader+0x30,0x260000);
            expected.push_back({a,r.native,r.group,r.mesh,r.surface,mesh,surf,r.nameHash,material,r.indices/3,r.vertices});
        }
        mem.u(0x007fba68+0x14,0x005979fd);mem.u(0x007fba68+0x18,0x005c5fdf);
        constexpr uint32_t root=0x0d00000,leaf=0x0d00020;
        // Construct a two-node original search path using unsigned ordering.
        const uint32_t rootKey=model.native<0x80000000u?0x80000000u:0x7fffffffu;
        mem.u(0x877880,root);mem.u(root,model.native<rootKey?leaf:0);mem.u(root+4,model.native>rootKey?leaf:0);
        mem.u(root+0x14,rootKey);mem.u(root+0x18,a+0x80);
        mem.u(leaf,0);mem.u(leaf+4,0);mem.u(leaf+0x14,model.native);mem.u(leaf+0x18,a);

        OriginalModelReader<Memory> inspect(mem);std::vector<OriginalModelMeshOwner> rows;assert(inspect.Capture(a,rows)&&rows==expected);
        assert(registry.Register(c,loaded,rows,digest));++loads;assert(registry.Models()==1&&registry.Meshes()==rows.size()&&registry.Bytes()==loaded.size());
        const auto& first=rows.front();AliasOwnerMesh result{};const uint32_t fs=shaderBase+first.surfaceOrdinal*0x80;
        auto observe=[&](const auto& row,uint32_t item,uint32_t shader,uint32_t triangles,uint32_t vertices){return registry.Observe(c,mem,digest,factory,row.mesh,item,shader,triangles,vertices,result);};
        assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative; // not yet published
        mem.u(a+8,0x877860);mem.u(a+12,model.native^1u);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;
        mem.u(a+0x10,1);mem.u(a+12,model.native);mem.u(a+8,0x877864);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;mem.u(a+8,0x877860);
        mem.u(leaf+0x18,a+0x80);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;mem.u(leaf+0x18,a);
        mem.u(0x877880,0);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;mem.u(0x877880,root);
        const uint32_t child=root+(model.native>rootKey?4:0);
        mem.u(child,root);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;mem.u(child,leaf);
        mem.u(leaf+0x14,rootKey);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;mem.u(leaf+0x14,model.native);
        auto duplicate=rows;for(auto& r:duplicate)r.model=a+0x4000;
        assert(registry.Register(c,loaded,duplicate,digest));assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;
        registry.Forget(a+0x4000);assert(registry.Models()==1&&registry.Meshes()==rows.size());
        for(size_t j=0;j<rows.size();++j){const auto& r=rows[j];const uint32_t shader=shaderBase+r.surfaceOrdinal*0x80;
            assert(!observe(r,r.materialObject+4,shader,r.triangles,r.vertices));++negative;
            assert(!observe(r,r.materialObject,shader+4,r.triangles,r.vertices));++negative;
            assert(!observe(r,r.materialObject,shader,r.triangles+1,r.vertices));++negative;
            assert(!observe(r,r.materialObject,shader,r.triangles,r.vertices+1));++negative;
            mem.u(r.surface+0xc,r.materialObject+4);assert(!observe(r,r.materialObject,shader,r.triangles,r.vertices));++negative;mem.u(r.surface+0xc,r.materialObject);
            assert(observe(r,r.materialObject,shader,r.triangles,r.vertices)&&result==sourceRows[j]);++ok;aliases+=result.native!=result.source;
            if(testTechniques){
                const auto& identity=sourceRows[j];const auto* native=techniques.NativeClass(identity.pcClass);assert(native&&native->rows.size()==3);
                constexpr uint32_t effect=0x260000,table=0x261000;
                auto techniqueName=[&](uint32_t address,const TechniqueName& value){mem.u(address,address+8);mem.u(address+4,64);mem.write(address+8,value.data(),value.size());};
                mem.u(effect,0x7fc710);techniqueName(effect+0x1f4,native->name);mem.write(effect+0x240,native->header.data(),14);
                mem.u(effect+0x250,table);mem.u(effect+0x254,3);mem.u(effect+0x258,3);
                for(uint32_t pass=0;pass<3;++pass){const uint32_t technique=table+pass*92;techniqueName(technique,native->rows[pass].name);mem.write(technique+0x4c,native->rows[pass].fields.data(),13);}
                OriginalTechniqueObservation got{};
                auto observePass=[&]{return registry.ObserveTechnique(c,techniques,mem,digest,r.mesh,r.materialObject,shader,r.triangles,r.vertices,got);};
                for(uint32_t pass=0;pass<3;++pass){
                    mem.u(effect+0x2c8,pass);mem.u(a+0x10,0);assert(!observePass());++techniqueNegative;mem.u(a+0x10,1);
                    assert(observePass()&&got.source==identity&&got.pcEffect==native->id&&got.pcOrdinal==pass&&got.nameCrc==TechniqueU32(native->rows[pass].fields.data()));++techniqueOk;
                    if(got.sourceOrdinal==0xffffffffu)++unmatched;else{assert(got.sourceOrdinal==pass&&pass<2);++matched;}
                    const auto saved=got;assert(!observePass()&&got==saved);++techniqueNegative;
                }
            }

            assert(!observe(r,r.materialObject,shader,r.triangles,r.vertices));++negative;
        }
        // A failed reload must invalidate the previous record, even with the same name and address.
        assert(!registry.Register(c,loaded.first(loaded.size()-1),rows,digest));assert(!registry.Models()&&!registry.Meshes()&&!registry.Bytes());
        assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;
        assert(registry.Register(c,loaded,rows,digest));assert(observe(first,first.materialObject,fs,first.triangles,first.vertices));
        registry.Forget(a);registry.Forget(a);assert(!observe(first,first.materialObject,fs,first.triangles,first.vertices));++negative;
        assert(!registry.Models()&&!registry.Meshes()&&!registry.Bytes());
    }
    const bool expanded=bank.size()==AliasOwnerGenerations[1].Bytes();
    assert(loads==(expanded?750u:697u)&&ok==(expanded?3043u:2806u)&&aliases==535&&bytes==(expanded?18056152u:16325738u));
    if(testTechniques){assert(techniqueOk==(expanded?9129u:8418u)&&matched==(expanded?6022u:5548u)&&unmatched==(expanded?3107u:2870u));std::cout<<techniqueOk<<" lifetime technique observations; "<<techniqueNegative<<" additional rejection cases; "<<matched<<" matched labels; "<<unmatched<<" unmatched\n";}
    std::cout<<loads<<" authenticated model records; "<<bytes<<" bytes; "<<ok<<" unique observed source meshes; "<<aliases<<" alias meshes; "<<negative<<" rejection cases\n";
}
#endif
int main(int argc,char** argv){unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==1)return 0;
    assert(argc==5||argc==7);corpus(argc,argv);
#else
    (void)argv;assert(argc==1);
#endif
}
