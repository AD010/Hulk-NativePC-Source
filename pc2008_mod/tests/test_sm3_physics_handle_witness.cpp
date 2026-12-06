#include "Sm3PhysicsHandleWitness.h"
#include "Sm3PhysicsCommandResult.h"
#include "Sm3PhysicsSelectedGroupRoute.h"
#include "Sm3PhysicsSelectedMainCall.h"
#include "Sm3SourceOutline.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace hulkpc::sm3;
struct Fixture {
    std::map<uint32_t,uint8_t> bytes;
    uint32_t manager=0x20000,front=0x30000,pool=0x40000,list=0x50000;
    unsigned type,mode,cap=5,index=2,id=7,stride,offset;
    uint32_t handle,record;
    template<class T> void put(uint32_t addr,T v){const auto* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof(v);++i)bytes[addr+uint32_t(i)]=p[i];}
    bool read(uint32_t addr,void* dest,size_t n)const{auto* p=static_cast<uint8_t*>(dest);for(size_t i=0;i<n;++i){auto it=bytes.find(addr+uint32_t(i));if(it==bytes.end())return false;p[i]=it->second;}return true;}
    Fixture(unsigned t,unsigned m):type(t),mode(m),stride(t==2?0x80:m?0x1d0:0x110),offset(t==2?0x3c:0x40),handle(index<<16|type<<8|id),record(pool+index*stride){
        put(0x8777cc+4*id,manager);put(0x8777f8+4*id,front);put(manager+0x7b8,front);put(front+4,uint32_t(id));
        put(front+0x34+4*type,uint32_t(cap));put(front+0x10+2*type,uint16_t(cap));put(front+0x18+4*type,list);
        put(front+0x28+2*type,uint16_t(0));put(front+0x4c+4*type,uint32_t(1));
        put(manager+0xad0,uint8_t(mode));put(front+0x48,uint8_t(mode));put(manager+0x96c+4*type,pool);put(manager+0x97c+4*type,pool);
        put(list,uint16_t(1));put(list+2,uint16_t(3));put(list+6,uint16_t(4));put(list+8,uint16_t(0xffff));
        for(unsigned i=0;i<cap;++i)put(pool+i*stride+0xc,uint32_t(i<<16|type<<8|id));
        put(pool+4,pool+stride);put(pool+stride+4,pool+3*stride);put(pool+3*stride+4,pool+4*stride);put(pool+4*stride+4,uint32_t(0));
        for(unsigned i=0;i<16;++i)put(record+offset+4*i,std::bit_cast<uint32_t>(float(i)));
    }
    bool capture(PhysicsHandleWitness& w)const{return ReadPhysicsHandleWitness([&](uint32_t a,void* d,size_t n){return read(a,d,n);},handle,w);}
};
static void Word(std::vector<uint8_t>& b,uint32_t w){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(w>>(8*i)));}
static unsigned TestApplied(Fixture f){
    const bool model=f.type==2;
    const uint32_t owner=model?0x60000u:0u;
    const unsigned base=model?0x38u:0x40u,words=model?18u:48u;
    std::array<uint32_t,48> copied{};
    for(unsigned j=0;j<words;++j)copied[j]=0x10101010u+j;
    if(model){copied[0]=owner;f.put(owner,uint32_t(0x007fd078));}
    for(unsigned j=0;j<16;++j)copied[(model?1u:0u)+j]=std::bit_cast<uint32_t>(float(j));
    for(unsigned j=0;j<words;++j)f.put(f.record+base+4*j,copied[j]);
    unsigned count=0;
    for(unsigned kind=0;kind<3;++kind){
        std::vector<uint8_t> packet;
        const uint32_t callback=model?(kind==0?0x58774e:kind==1?0x589059:0x58908f):
                                     (kind==0?0x5890c5:kind==1?0x58b9d0:0x58ba03);
        Word(packet,callback);Word(packet,kind==2?0x4c:model?0x54:0xd0);Word(packet,f.handle);
        if(kind==2){for(unsigned j=0;j<16;++j)Word(packet,copied[(model?1u:0u)+j]);}
        else{if(!model)Word(packet,0xdeadbeefu);for(unsigned j=0;j<words;++j)Word(packet,copied[j]);}
        PhysicsHandleWitness out;
        auto check=[&](const Fixture& v,uint32_t id){return ReadAppliedPhysicsCommand(
            [&](uint32_t a,void* d,size_t n){return v.read(a,d,n);},packet,id,out);};
        assert(check(f,owner));const auto saved=out;
        assert(!check(f,model?owner+4:0x60000u)&&out==saved);++count;
        auto bad=f;bad.put(bad.record+bad.offset,uint32_t(0x3f800000));
        assert(!check(bad,owner)&&out==saved);++count;
        bad=f;bad.put(bad.record+0xc,uint32_t(0));
        assert(!check(bad,owner)&&out==saved);++count;
        if(kind!=2){bad=f;bad.put(bad.record+base+(words-1)*4,uint32_t(0));
            assert(!check(bad,owner)&&out==saved);++count;}
        if(model){bad=f;bad.put(owner,uint32_t(0));assert(!check(bad,owner)&&out==saved);++count;}
        packet.pop_back();assert(!check(f,owner)&&out==saved);++count;
    }
    std::vector<uint8_t> release;Word(release,model?0x586f0d:0x589215);Word(release,0xc);Word(release,f.handle);
    PhysicsHandleWitness none;
    assert(!ReadAppliedPhysicsCommand([&](uint32_t a,void* d,size_t n){return f.read(a,d,n);},release,owner,none));++count;
    return count;
}
static unsigned TestSelected(Fixture f){
    constexpr uint32_t model=0x60000,groups=0x61000,meshes=0x62000,table=0x63000,surfaces=0x64000,mesh=0x65000,surface=0x66000,material=0x67000;
    f.put(f.record+0x80,uint16_t(0x100));f.put(f.record+0xf0,uint32_t(4));
    f.put(f.record+0x9c,uint32_t(0));f.put(f.record+0xe8,uint32_t(0));f.put(f.record+0xc0,model);
    f.put(f.record+0xc4,uint8_t(2));f.put(f.record+0xc5,uint8_t(1));f.put(f.record+0xc6,uint8_t(0));
    auto array=[&](uint32_t addr,uint32_t ptr,uint32_t count){f.put(addr,ptr);f.put(addr+4,count);f.put(addr+8,count);};
    f.put(model,uint32_t(0x007fd078));array(model+0x200,groups|1,2);
    array(groups+0x38,meshes|1,1);f.put(model+0x2c0,table);f.put(table,uint32_t(0x007fadb8));
    array(table+8,surfaces|1,1);f.put(surfaces,surface);f.put(meshes,mesh);f.put(meshes+4,uint32_t(0));f.put(meshes+8,uint32_t(0));
    f.put(mesh,uint32_t(0x008021a8));f.put(surface,uint32_t(0x007fccdc));f.put(surface+0xc,material);
    const PhysicsSelectedGroupCall c{0x588af0,f.handle,f.record,1,0,surface,mesh,f.record+0x40};
    PhysicsSelectedGroupWitness out;
    auto check=[&](const Fixture& v,const PhysicsSelectedGroupCall& call){return ReadPhysicsSelectedGroupRoute([&](uint32_t a,void* d,size_t n){return v.read(a,d,n);},call,out);};
    assert(check(f,c)&&out.model==model&&out.mesh==mesh&&out.surface==surface&&out.material==material&&out.table==table&&out.group==1&&out.ordinal==0);
    const auto saved=out;unsigned rejected=0;
    auto reject=[&](auto mutate){auto bad=f;auto call=c;mutate(bad,call);assert(!check(bad,call)&&out==saved);++rejected;};
    reject([](auto&,auto& call){call.caller=0x588af1;});
    reject([](auto&,auto& call){call.record+=4;});
    reject([](auto&,auto& call){call.handle^=0x100;});
    reject([](auto&,auto& call){call.transform+=4;});
    reject([](auto&,auto& call){call.group=2;});
    reject([](auto&,auto& call){call.meshOrdinal=1;});
    reject([](auto&,auto& call){call.mesh+=4;});
    reject([](auto&,auto& call){call.surface+=4;});
    reject([](auto& v,auto&){v.put(v.record+0x80,uint16_t(0));});
    reject([](auto& v,auto&){v.put(v.record+0xf0,uint32_t(3));});
    reject([](auto& v,auto&){v.put(v.record+0xe8,uint32_t(0x68000));});
    reject([](auto& v,auto&){v.put(v.record+0x9c,uint32_t(0x68000));});
    reject([](auto& v,auto&){v.put(v.record+0xc4,uint8_t(0));});
    reject([](auto& v,auto&){v.put(v.record+0xc4,uint8_t(36));});
    reject([](auto& v,auto&){v.put(v.record+0xc6,uint8_t(1));});
    reject([](auto& v,auto&){v.put(v.record+0xc6,uint8_t(2));});
    reject([](auto& v,auto&){v.put(model,uint32_t(0));});
    reject([](auto& v,auto&){v.put(model+0x204,uint32_t(3));});
    reject([](auto& v,auto&){v.put(meshes+8,uint32_t(1));});
    reject([](auto& v,auto&){v.put(table,uint32_t(0));});
    reject([](auto& v,auto&){v.put(surface+0xc,uint32_t(0));});
    reject([](auto& v,auto&){v.put(mesh,uint32_t(0));});
    reject([](auto& v,auto&){v.bytes.erase(v.record+0xc6);});
    auto indirect=f;indirect.put(model+0x200,uint32_t(0x69000));indirect.put(0x69000u,groups);
    auto expectedIndirect=saved;expectedIndirect.arrays[0].encoded=0x69000;
    assert(check(indirect,c)&&out==expectedIndirect);
    assert(check(f,c)&&out==saved);
    // Each mutation is valid in isolation and keeps the selected pointers
    // unchanged. It must not compare equal to the original snapshot.
    const auto race=[&](uint32_t address,size_t size,auto modify){
        unsigned reads=0;
        assert(!ReadPhysicsSelectedGroupRoute([&](uint32_t a,void* d,size_t n){
            if(!f.read(a,d,n))return false;
            if(a==address&&n==size&&++reads==2)modify(static_cast<uint8_t*>(d));
            return true;
        },c,out)&&out==saved);++rejected;
    };
    for(auto address:{model+0x200,groups+0x38,table+8}){
        race(address,12,[](uint8_t* d){++d[8];}); // capacity changes, same count
        race(address,12,[](uint8_t* d){++d[4];++d[8];}); // count changes, selected entry remains
    }
    race(meshes,12,[](uint8_t* d){d[4]^=1;}); // opaque mesh entry word
    race(f.record+0xc5,2,[](uint8_t* d){std::swap(d[0],d[1]);});
    race(f.record+0x80,2,[](uint8_t* d){d[0]^=1;});
    auto wide=f;wide.put(table+8,uint32_t(0xfffffffdu));wide.put(table+16,uint32_t(2));wide.put(0xfffffffcu,surface);
    assert(!check(wide,c)&&out==saved);++rejected;
    // Different tagged allocation handles resolving to the same data are
    // not a stable owner snapshot.
    auto switching=f;switching.put(0x69000u,groups);unsigned arrayReads=0;
    assert(!ReadPhysicsSelectedGroupRoute([&](uint32_t a,void* d,size_t n){
        if(!switching.read(a,d,n))return false;
        if(a==model+0x200&&n==12&&++arrayReads==2){uint32_t ptr=0x69000;std::memcpy(d,&ptr,4);}
        return true;
    },c,out)&&out==saved);++rejected;
    unsigned hits=0;
    assert(!ReadPhysicsSelectedGroupRoute([&](uint32_t a,void* d,size_t n){if(!f.read(a,d,n))return false;if(n==4&&a==surface+0xc&&++hits==2){uint32_t changed=material+4;std::memcpy(d,&changed,4);}return true;},c,out)&&out==saved);++rejected;
    // Outline scalar and color are distinct native fields, not a float4 scale.
    auto outlined=f;const OutlineSlot color{0x80000000u,0x3f800000u,0x3f000000u,0xbf800000u};
    for(unsigned i=0;i<4;++i)outlined.put(outlined.record+0xb0+4*i,color[i]);
    const uint32_t scale=0x3e800000u;outlined.put(outlined.record+0xa0,scale);
    OriginalOutlineValues ov;
    auto observe=[&](const Fixture& v,const PhysicsSelectedGroupCall& call,uint32_t ptr,uint32_t sc){
        return ReadOriginalOutlineValues([&](uint32_t a,void* d,size_t n){return v.read(a,d,n);},call,ptr,sc,ov);
    };
    assert(observe(outlined,c,outlined.record+0xb0,scale)&&ov.color==color&&ov.scale==scale);
    const auto oldOutline=ov;
    assert(!observe(outlined,c,outlined.record+0xb4,scale)&&ov==oldOutline);++rejected;
    assert(!observe(outlined,c,outlined.record+0xb0,scale+1)&&ov==oldOutline);++rejected;
    auto mainCall=c;mainCall.caller=0x587d89;
    assert(!observe(outlined,mainCall,outlined.record+0xb0,scale)&&ov==oldOutline);++rejected;
    auto broken=outlined;broken.put(broken.record+0xb4,uint32_t(0x7f800000));
    assert(!observe(broken,c,broken.record+0xb0,scale)&&ov==oldOutline);++rejected;
    broken=outlined;broken.put(broken.record+0xa0,uint32_t(0x7fc00000));
    assert(!observe(broken,c,broken.record+0xb0,0x7fc00000)&&ov==oldOutline);++rejected;
    unsigned captures=0;
    assert(!ReadOriginalOutlineValues([&](uint32_t a,void* d,size_t n){
        if(!outlined.read(a,d,n))return false;
        if(a==outlined.record+0xb0&&n==16&&++captures==2)static_cast<uint8_t*>(d)[0]^=1;
        return true;
    },c,outlined.record+0xb0,scale,ov)&&ov==oldOutline);++rejected;
    // The primary submission has its own call ABI, an arena copy of
    // the matrix, and does not require the outline flag.
    static constexpr uint32_t frame=0x71000,stack=frame-0x58,transform=0x72000;
    auto main=f;
    main.put(main.record+0x80,uint16_t(0));
    for(unsigned i=0;i<16;++i)main.put(transform+4*i,std::bit_cast<uint32_t>(float(i)));
    for(unsigned i=0;i<3;++i)main.put(main.record+0x28+4*i,std::bit_cast<uint32_t>(float(i+1)));
    const std::array<uint32_t,9> locals{0x3f800000,0x40000000,0x40400000,2,groups+0x38,model,table+8,transform,0};
    const std::array<uint32_t,10> args{0x587d89,surface,mesh,0x3f800000,transform,transform,frame-0x24,0x20,0,1};
    for(unsigned i=0;i<locals.size();++i)main.put(frame-0x24+4*i,locals[i]);
    for(unsigned i=0;i<args.size();++i)main.put(stack+4*i,args[i]);
    main.put(frame+4,uint32_t(0x58c1b6));main.put(frame+8,uint32_t(0));main.put(frame+0xc,args[7]);
    main.put(frame+0x10,args[3]);main.put(frame+0x14,args[9]);
    auto entry=[&](const Fixture& v,uint32_t sp=0x71000u-0x58u,uint32_t bp=0x71000u){return ReadPhysicsSelectedMainCall(
        [&](uint32_t a,void* d,size_t n){return v.read(a,d,n);},sp,bp,v.record,out);};
    assert(entry(main)&&!out.outline&&out.model==model&&out.group==1&&out.groupAddress==groups+0x38&&out.mesh==mesh);
    const auto mainSaved=out;
    // Both copies of an argument change coherently between captures; the
    // chosen mesh remains identical. A complete call snapshot must differ.
    for(unsigned lane:{3u,7u,9u}){
        unsigned stackReads=0;const unsigned offset=lane==3?0x10:lane==7?0xc:0x14;
        assert(!ReadPhysicsSelectedMainCall([&](uint32_t a,void* d,size_t n){
            if(!main.read(a,d,n))return false;
            if(a==stack&&n==40){++stackReads;if(stackReads==2)static_cast<uint8_t*>(d)[4*lane]^=1;}
            if(stackReads==2&&a==frame+offset&&n==4)static_cast<uint8_t*>(d)[0]^=1;
            return true;
        },stack,frame,main.record,out)&&out==mainSaved);++rejected;
    }
    for(unsigned i=0;i<args.size();++i){auto bad=main;bad.put(stack+4*i,uint32_t(0xffffffff));assert(!entry(bad)&&out==mainSaved);++rejected;}
    for(unsigned i=0;i<locals.size();++i){auto bad=main;bad.put(frame-0x24+4*i,uint32_t(0xffffffff));assert(!entry(bad)&&out==mainSaved);++rejected;}
    for(unsigned i=1;i<6;++i){auto bad=main;bad.put(frame+4*i,uint32_t(0xffffffff));assert(!entry(bad)&&out==mainSaved);++rejected;}
    auto bad=main;bad.put(transform+4,uint32_t(0));assert(!entry(bad)&&out==mainSaved);++rejected;
    assert(!entry(main,stack+4,frame)&&out==mainSaved);++rejected;
    bad=main;bad.put(stack+16,main.record+0x40);bad.put(stack+20,main.record+0x40);bad.put(frame-8,main.record+0x40);
    assert(!entry(bad)&&out==mainSaved);++rejected;
    return rejected;
}
int main(){
    std::array<uint8_t,8> patch{};
    for(uint32_t target:{0x10000u,0x5c3d59u,0x90000000u,0xffffffffu}){
        assert(BuildPhysicsMainPatch(target,patch));
        assert(patch[0]==0&&patch[1]==0xe9&&patch[6]==0x90&&patch[7]==0x90);
        uint32_t displacement=0;for(unsigned j=0;j<4;++j)displacement|=uint32_t(patch[2+j])<<(8*j);
        assert(PhysicsMainPatchBlock+6+displacement==target);
    }
    const auto savedPatch=patch;
    for(unsigned i=0;i<8;++i)assert(!BuildPhysicsMainPatch(PhysicsMainPatchBlock+i,patch)&&patch==savedPatch);
    assert(!BuildPhysicsMainPatch(0xffff,patch)&&patch==savedPatch);
    unsigned rejected=0,appliedRejected=0,selectedRejected=0;
    for(unsigned type:{2u,3u})for(unsigned mode:{0u,1u}){
        const Fixture original(type,mode);PhysicsHandleWitness w;
        appliedRejected+=TestApplied(original);
        if(type==3)selectedRejected+=TestSelected(original);
        assert(original.capture(w));assert(w.record==original.record&&w.stride==original.stride&&w.matrixOffset==original.offset);
        for(unsigned i=0;i<16;++i)assert(w.matrix[i]==std::bit_cast<uint32_t>(float(i)));
        const auto saved=w;
        // The terminal free slot remains reserved by 58cceb.
        auto terminal=original;
        terminal.put(terminal.front+0x28+2*type,uint16_t(4));
        terminal.put(terminal.front+0x4c+4*type,uint32_t(4));
        terminal.put(terminal.manager+0x97c+4*type,terminal.pool+4*terminal.stride);
        assert(terminal.capture(w));
        terminal.put(terminal.front+0x28+2*type,uint16_t(0xffff));
        terminal.put(terminal.front+0x4c+4*type,uint32_t(5));
        terminal.put(terminal.manager+0x97c+4*type,uint32_t(0));
        assert(!terminal.capture(w)&&w==saved);++rejected;
        auto bad=[&](auto mutate){auto f=original;mutate(f);assert(!f.capture(w)&&w==saved);++rejected;};
        bad([](auto& f){f.handle=0xffffffffu;});bad([](auto& f){f.handle=(f.handle&~255u)|10u;});
        bad([](auto& f){f.handle=(f.handle&~0xff00u)|0x100u;});bad([](auto& f){f.handle=(f.handle&0xffffu)|(f.cap<<16);});
        bad([](auto& f){f.put(f.manager+0x7b8,f.front+4);});bad([](auto& f){f.put(f.front+4,uint32_t(8));});
        bad([](auto& f){f.put(f.front+0x34+4*f.type,uint32_t(6));});bad([](auto& f){f.put(f.front+0x4c+4*f.type,uint32_t(2));});
        bad([](auto& f){f.put(f.list+2,uint16_t(0));});bad([](auto& f){f.put(f.list+2,uint16_t(9));});
        bad([](auto& f){f.put(f.list+2,uint16_t(2));});bad([](auto& f){f.put(f.pool+4,f.pool);});
        bad([](auto& f){f.put(f.pool+4,f.pool+1);});bad([](auto& f){f.put(f.pool+4,f.pool+f.cap*f.stride);});
        bad([](auto& f){f.put(f.pool+4,uint32_t(0));});bad([](auto& f){f.put(f.record+0xc,uint32_t(0));});
        bad([](auto& f){f.put(f.record+f.offset,uint32_t(0x7f800000));});bad([](auto& f){f.bytes.erase(f.record+f.offset);});
        bad([](auto& f){f.put(f.manager+0xad0,uint8_t(!f.mode));});bad([](auto& f){f.put(f.manager+0x96c+4*f.type,uint32_t(0xfffffff0));});
        // Different second capture must not overwrite previously valid output.
        unsigned reads=0;assert(!ReadPhysicsHandleWitness([&](uint32_t a,void* d,size_t n){if(!original.read(a,d,n))return false;if(a==original.record+original.offset&&++reads==2)static_cast<uint8_t*>(d)[0]^=1;return true;},original.handle,w)&&w==saved);++rejected;
    }
    std::cout<<"4 pool configurations; "<<rejected<<" rejected mutations; 12 applied command cases; "<<appliedRejected<<" applied-result rejections; "<<selectedRejected<<" selected-group rejections\n";
}
