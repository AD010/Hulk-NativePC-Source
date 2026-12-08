#pragma once
#include "eor_original_effect_attachment.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectAttachment(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes,refs,live;U allocs=0,events=0,bounds=0,updates=0,destroyed=0,toggles=0,inserted=0,admission=0;bool fail=false,admit=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return bytes.at(a);}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U bucket){Check(n==352u&&bucket==34u);++allocs;if(fail)return 0u;live[0x10000u]=n;for(U i=0;i<n;++i)WriteByte(0x10000u+i,0xabu);return 0x10000u;}
    void SetOwnerReference(U a,U b){if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);if(b)refs[a]=b;WriteWord(a,b);}
    U CallOriginalAttachmentVirtual(U f,U p,U a){if(f==0x826455b8u){Check(p==0x10000u&&a==0x4000u);return 1u;}Check(p==0x4000u&&a==0x10000u&&(f==0x1111u||f==0x2222u));if(f==0x1111u){++admission;return admit?0x101u:0x100u;}return 0u;}
    U CallOriginalAttachmentQuery(U,U){std::abort();}
    void CallOriginalAttachmentReady(U,U){std::abort();}
    U InsertRegistryEntry(U table,U key,U val,U flags){Check(table==0x82e7900cu&&key==0x3000u&&val==0x10000u&&!flags);++inserted;return 0xabcdu;}
    void RegisterOriginalEffectAttachmentEvent(U p,U event,U a){Check(p==0x3000u&&event==2u&&a==0x10000u&&inserted==1u);++events;}
    void CallOriginalEffectVirtualWord(U f,U p,U a){if(f==0x3333u){Check(p==0x3000u&&a==32u);++toggles;}else{Check(f==0x4444u&&p==0x10000u&&a==1u);++destroyed;live.erase(p);}}
    void UpdateOriginalEffectAttachment(U f,U p){Check(f==0x5555u&&p==0x10000u);++updates;}
    void UpdateOriginalEffectBounds(U p){Check(p==0x3000u);++bounds;}
  };
  constexpr U effect=0x3000u,owner=0x4000u,p=0x10000u,one=0x3f800000u;
  const auto check=Ops::Check;
  for(U mode=0;mode<128u;++mode){
    Ops o;o.fail=bool(mode&16u);o.admit=bool(mode&1u);const bool duplicate=bool(mode&2u)||o.fail,props=bool(mode&4u),indexed=bool(mode&8u),skip=bool(mode&32u),linked=bool(mode&64u);
    for(auto [a,v]:std::initializer_list<std::pair<U,U>>{{0x82000428u,one},{0x820005a0u,0u},{0x82e67b50u,0xffffffffu},{effect,0x5000u},{effect+160u,0u},{effect+220u,0x8000u},{0x8044u,0x30000000u},{effect+124u,props?0x9000u:0u},{owner,0x5100u},{0x5100u+236u,0x1111u},{0x5100u+216u,0x2222u},{0x5000u+184u,0x3333u},{0x8206b770u+24u,0x4444u},{0x8206b770u+424u,0x5555u},{0x8206b770u+412u,0x821228b0u},{0x8206b770u+416u,0x826455b8u},{0x8206b770u+432u,0x82130840u},{0x82e79010u,duplicate?0xa000u:0u},{0xa014u,effect},{0x9008u,linked?0xb000u:0u}})o.WriteWord(a,v);
    o.WriteByte(effect+192u,0u);
    constexpr char name[]="EAttachableProperty";for(U i=0;i<sizeof name;++i)o.WriteByte(0x82068634u+i,static_cast<U>(name[i]));
    for(U i=0;i<256u;++i){U crc=i;for(U j=0;j<8u;++j)crc=(crc>>1u)^((crc&1u)?0xedb88320u:0u);o.WriteWord(0x82e30c68u+4u*i,crc);}
    const auto table=[&](U base,U first,U second,U value,U next){o.WriteWord(base+8u,base+0x100u);o.WriteByte(base+12u,0u);o.WriteByte(base+13u,1u);o.WriteWord(base+0x100u,base+0x200u);o.WriteWord(base+0x200u,first);o.WriteWord(base+0x204u,0u);o.WriteWord(base+0x208u,value);o.WriteWord(base+0x20cu,second?base+0x220u:0u);if(second){o.WriteWord(base+0x220u,second);o.WriteWord(base+0x224u,0u);o.WriteWord(base+0x228u,next);o.WriteWord(base+0x22cu,0u);}};
    table(0x9044u,0x27708250u,linked?0u:0x48fb0437u,0xd000u,0xd040u);
    table(0xb024u,0xb06ab6fau,0x48fb0437u,0xd080u,0xd040u);
    for(U i=0;i<3u;++i){o.WriteWord(0xd00cu+4u*i,0x40000000u);o.WriteWord(0xd08cu+4u*i,0x40400000u);}o.WriteByte(0xd04cu,skip?1u:0u);
    AttachOriginalEffectNative(effect,owner,0x12345678u,3u,indexed,o);
    check(o.allocs==1u&&o.toggles==1u);
    if(duplicate||!o.admit){check(!o.bounds&&!o.events&&!o.inserted&&!o.updates&&o.live.empty()&&o.refs.empty()&&o.destroyed==U(!o.fail));continue;}
    check(o.live.at(p)==352u&&o.events==1u&&o.bounds==1u&&o.updates==U(!(props&&skip))&&o.inserted==1u&&!o.destroyed);
    check(o.ReadWord(p)==0x8206b770u&&o.ReadWord(p+176u)==owner&&o.ReadWord(p+192u)==effect&&o.ReadWord(effect+160u)==owner&&o.ReadWord(p+208u)==3u);
    check(o.ReadWord(p+288u)==(indexed?0u:0x12345678u)&&o.ReadWord(p+292u)==(indexed?0x12345678u:0xffffffffu)&&o.ReadByte(p+204u)==3u&&o.ReadByte(effect+192u)==64u);
    for(U i=0;i<3u;++i){check(o.ReadWord(p+308u+4u*i)==(props?0x40000000u:one));check(o.ReadWord(p+296u+4u*i)==(props&&linked?0x40400000u:one));}
    check(o.ReadWord(p+320u)==0xababababu&&o.refs.size()==3u);
  }
}
