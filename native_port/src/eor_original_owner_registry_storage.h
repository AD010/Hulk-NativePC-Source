#pragma once
// SOURCE-PROVENANCE QUARANTINE (CP377/CP382, 2026-12-31):
// This is a host-side candidate model with synthetic regression coverage only.
// Earlier CP87-92 retail PPC readers fetched instructions as image[VA-ImageBase]
// from a decrypted PE file image. Their source semantics, code hashes, branch
// traces and PPC-vs-C++ differential totals are withdrawn. Do not treat this
// implementation as USA-equivalent or connect it to live NativePC object/VM
// execution until CP382/CP383 section-correct disassembly, call graph, ABI,
// lifetime, observer dispatch and failure behavior are independently validated.
// The C++ tests remain evidence about this host model, not the retail executable.
#include <cstdint>

namespace hulk::eor::source_fields {
// Original 28-byte ordered nodes, expressed in source-width addresses.
// No host pointer truncation, shadow tables or PPC execution. Requires
// aligned live nodes, exclusive mutation and a nonmoving pool allocator.
// Original insertion requires successful allocation; callers must not use
// the lifecycle routines on an exhausted pool.
template<class Values> class OriginalOwnerRegistryStorage {
  using U=std::uint32_t;
  Values& v;
  U R(U a){return v.ReadWord(a);}
  void W(U a,U x){v.WriteWord(a,x);}
  U Child(U n,unsigned s){return R(n+4u*s);}
  void Child(U n,unsigned s,U x){W(n+4u*s,x);}
  U Parent(U n){return R(n+8u)&~3u;}
  U Tag(U n){return R(n+8u)&3u;}
  void Parent(U n,U p){W(n+8u,p|Tag(n));}
  void Tag(U n,U t){W(n+8u,Parent(n)|t);}
  bool Red(U n){return n&&Tag(n)==1u;}
  U Side(U p,U n){return Child(p,1u)==n;}
  void Replace(U table,U p,unsigned s,U n){if(p)Child(p,s,n);else W(table+4u,n);}
  U Hint(U table,U k){U last=0;for(auto p=R(table+4u);p;){last=p;if(k==R(p+20u))break;p=Child(p,k>R(p+20u));}return last;}
  U Successor(U n){if(auto p=Child(n,1u)){while(Child(p,0u))p=Child(p,0u);return p;}auto p=Parent(n);while(p&&Child(p,1u)==n){n=p;p=Parent(p);}return p;}
  void Before(U t,U a,U n){const auto p=R(a+12u);W(n+12u,p);W(n+16u,a);if(R(t)==a)W(t,n);else W(p+16u,n);W(a+12u,n);}
  void After(U t,U a,U n){const auto q=R(a+16u);W(n+12u,a);W(n+16u,q);if(q)W(q+12u,n);else W(R(t)+12u,n);W(a+16u,n);}
  void Append(U t,U n){if(!R(t)){W(t,n);W(n+12u,n);}else After(t,R(R(t)+12u),n);}
  void Rotate(U t,U p,unsigned s){const auto q=Child(p,1u-s),parent=Parent(p),mid=Child(q,s);Child(p,1u-s,mid);if(mid)Parent(mid,p);Child(q,s,p);Parent(p,q);Parent(q,parent);Replace(t,parent,parent?Side(parent,p):0u,q);}
 public:
  explicit OriginalOwnerRegistryStorage(Values& values):v(values){}
  U ReadWord(U a){return R(a);} U ReadByte(U a){return v.ReadByte(a);}
  void WriteWord(U a,U x){W(a,x);} void WriteByte(U a,U x){v.WriteByte(a,x);}
  U AllocateRegistryStorage(U n,U b){return v.AllocateVmValue(n,b);}
  void ReleaseRegistryStorage(U p,U n,U b){v.ReleaseVmValue(p,n,b);}
  // 826B1938 / 826B0C60. Low byte controls duplicate acceptance.
  U InsertRegistryEntry(U t,U k,U value,U allow){
    const auto hint=Hint(t,k);if(!(allow&255u)&&hint&&R(hint+20u)==k)return 0u;
    const auto n=AllocateRegistryStorage(28u,28u);if(!n)return 0u;
    InsertPreparedRegistryEntry(t,k,value,n);return n;
  }
  // Host-only split for transactions that reserve all nodes before mutation.
  // n is a fresh, aligned 28-byte allocation; caller owns it until insertion.
  // Duplicates are accepted. No allocation or release occurs here.
  void InsertPreparedRegistryEntry(U t,U k,U value,U n){
    const auto hint=Hint(t,k);
    for(U i=0;i<20u;i+=4u)W(n+i,0u);
    W(n+20u,k);W(n+24u,value);
    if(hint&&R(hint+20u)==k){Tag(n,2u);After(t,hint,n);return;}
    if(!hint){W(t+4u,n);Append(t,n);return;}
    const unsigned s=k>R(hint+20u);
    if(!s)Before(t,hint,n);
    else if(R(hint+16u)&&Tag(R(hint+16u))==2u){if(auto q=Successor(hint))Before(t,q,n);else Append(t,n);}
    else After(t,hint,n);
    Child(hint,s,n);W(n+8u,hint|1u);
    auto p=n;
    while(Parent(p)&&Red(Parent(p))&&Parent(Parent(p))){
      auto parent=Parent(p),grand=Parent(parent);const auto d=Side(grand,parent),uncle=Child(grand,1u-d);
      if(Red(uncle)){Tag(parent,0u);Tag(uncle,0u);Tag(grand,1u);p=grand;continue;}
      if(Child(parent,1u-d)==p){Rotate(t,parent,d);p=parent;parent=Parent(p);}
      Tag(parent,0u);Tag(grand,1u);Rotate(t,grand,1u-d);break;
    }
    Tag(R(t+4u),0u);
  }
  // 826B1050. Preserve duplicate promotion and detached node colour.
  void EraseRegistryEntry(U t,U n){
    const auto next=R(n+16u),prev=R(n+12u),tag=Tag(n);
    if(next)W(next+12u,prev);else W(R(t)+12u,prev);
    if(R(t)==n)W(t,next);else W(prev+16u,next);
    if(tag==2u){ReleaseRegistryStorage(n,28u,28u);return;}
    auto parent=Parent(n);unsigned side=parent?Side(parent,n):0u;
    if(next&&Tag(next)==2u){
      W(next+8u,R(n+8u));for(unsigned s=0;s<2;++s){const auto c=Child(n,s);Child(next,s,c);if(c)Parent(c,next);}
      Replace(t,parent,side,next);ReleaseRegistryStorage(n,28u,28u);return;
    }
    auto replacement=Child(n,0u);auto removed=tag;
    if(const auto right=Child(n,1u)){
      auto succ=right;while(Child(succ,0u))succ=Child(succ,0u);
      removed=Tag(succ);replacement=Child(succ,1u);
      if(succ!=right){const auto old=Parent(succ);Child(old,0u,replacement);if(replacement)Parent(replacement,old);Child(succ,1u,right);Parent(right,succ);Replace(t,parent,side,succ);Parent(succ,parent);parent=old;side=0u;}
      else{Replace(t,parent,side,succ);Parent(succ,parent);parent=succ;side=1u;}
      Child(succ,0u,Child(n,0u));if(Child(succ,0u))Parent(Child(succ,0u),succ);Tag(succ,tag);Tag(n,removed);
    }else{Replace(t,parent,side,replacement);if(replacement)Parent(replacement,parent);}
    if(!removed){
      for(;;){
        if(Red(replacement)){Tag(replacement,0u);break;}if(!parent)break;
        auto sibling=Child(parent,1u-side);
        if(Red(sibling)){Tag(sibling,0u);Tag(parent,1u);Rotate(t,parent,side);sibling=Child(parent,1u-side);}
        if(!Red(Child(sibling,0u))&&!Red(Child(sibling,1u))){Tag(sibling,1u);replacement=parent;parent=Parent(parent);side=parent?Side(parent,replacement):0u;continue;}
        if(!Red(Child(sibling,1u-side))){Tag(Child(sibling,side),0u);Tag(sibling,1u);Rotate(t,sibling,1u-side);sibling=Child(parent,1u-side);}
        Tag(sibling,Tag(parent));Tag(parent,0u);Tag(Child(sibling,1u-side),0u);Rotate(t,parent,side);break;
      }
    }
    ReleaseRegistryStorage(n,28u,28u);
  }
  // 826B0B00 / 826B16D8. Free from tail to head; no payload release.
  void ClearRegistryTable(U t){
    const auto head=R(t);auto p=head?R(head+12u):0u;
    while(p){const auto prev=p==head?0u:R(p+12u);ReleaseRegistryStorage(p,28u,28u);p=prev;}
    W(t,0u);W(t+4u,0u);
  }
};
} // namespace hulk::eor::source_fields
