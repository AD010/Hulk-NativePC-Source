#pragma once
#include "eor_original_vm_instance_constructors.h"
#include "eor_original_owner_registry_guarded.h"
#include <array>
#include <cstdlib>

// Live owners and source scratch outside the pool, exclusive access.
// Actual nonzero-mode game observers are deliberately not part of this test.
template<class Values,class Sweep>
void TestOriginalVmInstanceConstructors(Values& values,Sweep sweep,std::uint32_t base){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  const U a=base,b=base+8u,cursor=base+16u,scratch=base+32u,source=base+48u,destination=base+64u,name=base+80u;
  const auto count_before=values.ReadWord(0x82ed2de4u);
  auto observer=[](U,U,U,U){std::abort();};OriginalOwnerRegistry registry(values,observer);
  auto reg=[&](U owner,U mode,U slot){RegisterOriginalOwner(owner,mode,slot,registry);};
  auto unreg=[&](U owner,U mode,U slot){UnregisterOriginalOwner(owner,mode,slot,registry);};
  auto write_text=[&](U at,const char* s){for(;;++at,++s){values.WriteByte(at,static_cast<unsigned char>(*s));if(!*s)break;}};
  write_text(source,"this");write_text(destination,"a.b");write_text(name,"Scope");
  for(U trial=0;trial<8u;++trial){
    for(U owner:{a,b}){values.WriteWord(owner,0x9000u);values.WriteWord(owner+4u,0u);}
    std::array<U,128> refs{};
    for(auto& p:refs){
      p=values.AllocateVmValue(24u,24u);check(p!=0u);values.WriteWord(p+16u,0xabcdef01u);
      check(InitializeOriginalVmBoundInstance(p,a,values,reg)==p);
      U primary=0,index=0;check(values.ReadWord(p+12u)==a&&values.ReadWord(p+16u)==0xabcdef01u&&FindOriginalOwnerEntry(a,0u,p+12u,primary,index,registry));
    }
    check(values.ReadWord(0x82ed2de4u)==count_before+static_cast<U>(refs.size()));
    for(U i=0;i<refs.size();i+=4u){DeleteOriginalVmInstanceReference(refs[i],1u,values,unreg);refs[i]=0u;}
    for(U i=1;i<refs.size();i+=4u)check(TrySetOriginalOwnerReference(refs[i]+12u,b,registry));
    sweep();
    DestroyOriginalOwner(a,cursor,registry);
    for(U i=0;i<refs.size();++i)if(refs[i])check(values.ReadWord(refs[i]+12u)==(i%4u==1u?b:0u));
    DestroyOriginalOwner(b,cursor,registry);
    for(auto p:refs)if(p){check(!values.ReadWord(p+12u));DeleteOriginalVmInstanceReference(p,1u,values,unreg);}
    check(!values.ReadWord(a+4u)&&!values.ReadWord(b+4u)&&values.ReadWord(0x82ed2de4u)==count_before);
    // The relative constructor is not counted. Release its chain and raw
    // fixture storage explicitly, rather than invoking the counted dtor.
    const U p=values.AllocateVmValue(24u,24u);check(p!=0u);
    check(InitializeOriginalVmRelativeInstance(p,source,destination,name,scratch,values)==p);
    const auto last=values.ReadWord(p+20u);check(last&&values.ReadWord(last)==HashOriginalVmInstanceSegment(destination,1u,values));
    const auto previous=values.ReadWord(last+8u);check(previous&&values.ReadWord(previous)==HashOriginalVmInstanceSegment(destination+2u,1u,values)&&!values.ReadWord(previous+8u));
    check(!values.ReadWord(p+12u)&&values.ReadWord(p+16u)==HashOriginalVmIdentifier(name,values)&&values.ReadWord(0x82ed2de4u)==count_before);
    ClearOriginalVmInstanceNodes(p+20u,values);values.ReleaseVmValue(p,24u,24u);sweep();
  }
}
