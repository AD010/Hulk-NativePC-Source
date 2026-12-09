#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825E50E8. The two concrete spatial index insertions remain
// explicit services (825E3820 and 825E4030). Preserve flag reloads.
template<class Ops> void IndexOriginalWorldObject(std::uint32_t manager,std::uint32_t p,Ops& ops){
  if(ops.ReadWord(p+20u)&0xe0ffffffu)ops.InsertOriginalWorldCategory(manager,p);
  const auto flags=ops.ReadWord(p+16u);
  if(!(flags&16u)){
    const auto radius=std::bit_cast<float>(ops.ReadWord(p+152u));
    const auto zero=std::bit_cast<float>(ops.ReadWord(0x820005a0u));
    if(radius!=zero||(flags&0x820u))ops.InsertOriginalWorldSpatial(manager,p);
  }
}
// USA 826C3828 list insertion, with an already allocated 12-byte node.
// Native callers can reserve the node before constructing an owned object.
template<class Ops> void AppendPreparedOriginalWorldActivation(std::uint32_t list,std::uint32_t p,std::uint32_t n,Ops& ops){
  ops.WriteWord(n,p);ops.WriteWord(n+8u,0u);
  if(const auto tail=ops.ReadWord(list)){
    const auto head=ops.ReadWord(tail+4u);ops.WriteWord(tail+4u,n);ops.WriteWord(n+4u,head);ops.WriteWord(head+8u,n);
  }else{ops.WriteWord(n+4u,n);ops.WriteWord(list,n);}
}
// USA 826C3828; allocation failure leaves the list unchanged.
template<class Ops> void QueueOriginalWorldActivation(std::uint32_t list,std::uint32_t p,Ops& ops){
  const auto n=ops.AllocateVmValue(12u,12u);if(n)AppendPreparedOriginalWorldActivation(list,p,n,ops);
}
template<class Ops> void RegisterOriginalWorldObject(std::uint32_t manager,std::uint32_t p,Ops& ops);
// USA 825E6068. The manager's designated primary object is independent
// of the active-list membership. The old primary removal and parenting
// operations are explicit boundaries 825E5B88/825B8950/825BC430.
template<class Ops> void SetOriginalWorldPrimary(std::uint32_t manager,std::uint32_t p,Ops& ops){
  const auto old=ops.ReadWord(manager+1808u);if(old==p)return;
  if(old){ops.RemoveOriginalWorldPrimary(manager,old);ops.WriteWord(manager+1808u,0u);}
  if(ops.ReadWord(p+116u))ops.DetachOriginalWorldParent(p);
  ops.WriteWord(manager+1808u,p);
  if(const auto primary=ops.ReadWord(0x82e68554u))ops.AttachOriginalWorldChild(primary,p);
  RegisterOriginalWorldObject(manager,ops.ReadWord(manager+1808u),ops);
}
// USA 825E6340. Live nonnull manager/object; finite binary32 bounds,
// synchronous callbacks, valid links, acyclic children. The deferred
// activation list and active circular list are distinct. No assumption
// that virtual380 or event3 leaves object fields unchanged.
template<class Ops> void RegisterOriginalWorldObject(std::uint32_t manager,std::uint32_t p,Ops& ops){
  using U=std::uint32_t;
  if(ops.ReadWord(0x82e68554u)){
    const auto primary=ops.ReadWord(manager+1808u);
    if(!primary){SetOriginalWorldPrimary(manager,p,ops);return;}
    if(!ops.ReadWord(p+116u)){ops.AttachOriginalWorldChild(primary,p);return;}
  }
  auto flags=ops.ReadWord(p+16u);
  const auto member=(flags&0x40000000u)?0u:ops.ReadWord(p+96u);
  if(member==manager)return;
  flags=ops.ReadWord(p+16u);
  if(flags&0x40000000u){ops.WriteWord(p+96u,0u);ops.WriteWord(p+16u,flags&~0x40000000u);}
  ops.WriteWord(p+104u,0u);
  if(const auto tail=ops.ReadWord(manager+496u)){
    const auto head=ops.ReadWord(tail+100u);ops.WriteWord(tail+100u,p);ops.WriteWord(p+100u,head);ops.WriteWord(head+104u,p);
  }else{ops.WriteWord(p+100u,p);ops.WriteWord(manager+496u,p);}
  if(!ops.ReadWord(manager+492u))ops.WriteWord(manager+492u,p);
  IndexOriginalWorldObject(manager,p,ops);
  flags=ops.ReadWord(p+16u);const auto vt=ops.ReadWord(p);
  ops.WriteWord(p+96u,manager);const auto method=ops.ReadWord(vt+380u);
  ops.WriteWord(p+16u,flags&~0x10000u);ops.CallOriginalWorldActivate(method,p,manager);
  ops.NotifyOriginalWorldObject(p,3u);
  if(ops.ReadByte(manager+512u)){
    flags=ops.ReadWord(p+16u);bool eligible=true;
    if(!(flags&0x820u)){
      const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
      const float cy=f(manager+464u),cz=f(manager+468u),cx=f(manager+460u),radius=f(p+152u);
      const float y0=f(p+132u),y1=f(p+144u),x1=f(p+140u),z0=f(p+136u),x0=f(p+128u),z1=f(p+148u),half=f(0x82000a44u);
      const float dy=cy-(y1+y0)*half,dz=cz-(z1+z0)*half,dx=cx-(x0+x1)*half;
      eligible=!(std::fma(dx,dx,std::fma(dz,dz,dy*dy))>radius);
    }
    if(eligible&&!(flags&0xe0000010u)){
      const auto id=ops.ReadWord(p+156u),excluded=ops.ReadWord(0x82e67e70u);
      if(id!=excluded){ops.WriteWord(p+16u,flags|0x80000000u);QueueOriginalWorldActivation(manager+504u,p,ops);}
    }
  }
  if(const auto children=ops.ReadWord(p+124u)){
    for(auto child=ops.ReadWord(children);child;child=ops.ReadWord(children+4u)){
      ops.WriteWord(children+4u,ops.ReadWord(child+112u));RegisterOriginalWorldObject(manager,child,ops);
    }
  }
}
} // namespace hulk::eor::source_fields
