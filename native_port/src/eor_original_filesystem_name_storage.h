#pragma once
#include "eor_original_disposal_filesystem.h"

namespace hulk::eor::source_fields {
// USA 826DA838 / 826D9B40 and 826D9F70. String nodes have a distinct
// 32-byte layout: child +0/+4, parent/tag +12, links +16/+20, value
// +24 and owned raw string +28. Offset +8 is not initialized by source.
// Reuse the established balanced-tree algorithm with these source offsets;
// never reinterpret a string node as a 28-byte integer node. Valid live
// topology and successful source pool allocation are required.
template<class Values> class OriginalFileSystemNameStorage {
  using U=std::uint32_t;
  Values& v;
  U R(U a){return v.ReadWord(a);}
  void W(U a,U x){v.WriteWord(a,x);}
  U Child(U n,unsigned s){return R(n+4u*s);}
  void Child(U n,unsigned s,U x){W(n+4u*s,x);}
  U Parent(U n){return R(n+12u)&~3u;}
  U Tag(U n){return R(n+12u)&3u;}
  void Parent(U n,U p){W(n+12u,p|Tag(n));}
  void Tag(U n,U t){W(n+12u,Parent(n)|t);}
  bool Red(U n){return n&&Tag(n)==1u;}
  U Side(U p,U n){return Child(p,1u)==n;}
  void Replace(U table,U p,unsigned s,U n){if(p)Child(p,s,n);else W(table+4u,n);}
  U Hint(U table,U k){U last=0;for(auto p=R(table+4u);p;){last=p;const auto c=CompareOriginalFileSystemName(p+28u,k,v);if(!c)break;p=Child(p,c<0);}return last;}
  U Successor(U n){if(auto p=Child(n,1u)){while(Child(p,0u))p=Child(p,0u);return p;}auto p=Parent(n);while(p&&Child(p,1u)==n){n=p;p=Parent(p);}return p;}
  void Before(U t,U a,U n){const auto p=R(a+16u);W(n+16u,p);W(n+20u,a);if(R(t)==a)W(t,n);else W(p+20u,n);W(a+16u,n);}
  void After(U t,U a,U n){const auto q=R(a+20u);W(n+16u,a);W(n+20u,q);if(q)W(q+16u,n);else W(R(t)+16u,n);W(a+20u,n);}
  void Append(U t,U n){if(!R(t)){W(t,n);W(n+16u,n);W(n+20u,0u);}else After(t,R(R(t)+16u),n);}
  void Rotate(U t,U p,unsigned s){const auto q=Child(p,1u-s),parent=Parent(p),mid=Child(q,s);Child(p,1u-s,mid);if(mid)Parent(mid,p);Child(q,s,p);Parent(p,q);Parent(q,parent);Replace(t,parent,parent?Side(parent,p):0u,q);}
 public:
  explicit OriginalFileSystemNameStorage(Values& values):v(values){}
  U ReadWord(U a){return R(a);} U ReadByte(U a){return v.ReadByte(a);}
  void WriteWord(U a,U x){W(a,x);} void WriteByte(U a,U x){v.WriteByte(a,x);}
  void ReleaseName(U p){ReleaseOriginalArchivePath(R(p+28u),v);v.ReleaseVmValue(p,32u,32u);}
  U InsertRegistryEntry(U t,U k,U value,U allow){
    const auto hint=Hint(t,k);
    if(!(allow&255u)&&hint&&!CompareOriginalFileSystemName(hint+28u,k,v))return 0u;
    const auto n=v.AllocateVmValue(32u,32u);if(!n)return 0u;
    W(n+28u,OriginalArchiveEmptyPath);W(n+4u,0u);W(n,0u);
    AssignOriginalArchivePath(n+28u,k,v);W(n+24u,value);
    if(hint&&!CompareOriginalFileSystemName(hint+28u,k,v)){W(n+12u,2u);After(t,hint,n);return n;}
    if(!hint){W(t+4u,n);Append(t,n);W(n+12u,0u);return n;}
    const unsigned s=CompareOriginalFileSystemName(hint+28u,k,v)<0;
    if(!s)Before(t,hint,n);
    else if(R(hint+20u)&&Tag(R(hint+20u))==2u){if(auto q=Successor(hint))Before(t,q,n);else Append(t,n);}
    else After(t,hint,n);
    Child(hint,s,n);W(n+12u,hint|1u);
    auto p=n;
    while(Parent(p)&&Red(Parent(p))&&Parent(Parent(p))){
      auto parent=Parent(p),grand=Parent(parent);const auto d=Side(grand,parent),uncle=Child(grand,1u-d);
      if(Red(uncle)){Tag(parent,0u);Tag(uncle,0u);Tag(grand,1u);p=grand;continue;}
      if(Child(parent,1u-d)==p){Rotate(t,parent,d);p=parent;parent=Parent(p);}
      Tag(parent,0u);Tag(grand,1u);Rotate(t,grand,1u-d);break;
    }
    Tag(R(t+4u),0u);return n;
  }
  void CallOriginalFileSystemInsertName(U t,U name,U fn,U allow){(void)InsertRegistryEntry(t,name,fn,allow);}
  void CallOriginalFileSystemEraseName(U t,U n){EraseRegistryEntry(t,n);}
  // 826D9F70. Preserve duplicate promotion and detached node colour.
  void EraseRegistryEntry(U t,U n){
    const auto next=R(n+20u),prev=R(n+16u),tag=Tag(n);
    if(next)W(next+16u,prev);else W(R(t)+16u,prev);
    if(R(t)==n)W(t,next);else W(prev+20u,next);
    if(tag==2u){ReleaseName(n);return;}
    auto parent=Parent(n);unsigned side=parent?Side(parent,n):0u;
    if(next&&Tag(next)==2u){
      W(next+12u,R(n+12u));for(unsigned s=0;s<2;++s){const auto c=Child(n,s);Child(next,s,c);if(c)Parent(c,next);}
      Replace(t,parent,side,next);ReleaseName(n);return;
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
    ReleaseName(n);
  }
  // 826D9A10 / 826DA618. Free from tail to head; no payload release.
  void ClearRegistryTable(U t){
    const auto head=R(t);auto p=head?R(head+16u):0u;
    while(p){const auto prev=p==head?0u:R(p+16u);ReleaseName(p);p=prev;}
    W(t,0u);W(t+4u,0u);
  }
};
} // namespace hulk::eor::source_fields
