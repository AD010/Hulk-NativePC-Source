#pragma once
#include <cstdint>
#include <utility>
namespace hulk::eor::source_fields {
// Original USA descriptor sort compares unsigned word0 of the pointed-to
// records, not their addresses. All ranges are four-byte pointer slots.
namespace descriptor_sort {
using U=std::uint32_t;
template<class Ops> U key(U slot,Ops& ops){return ops.ReadWord(ops.ReadWord(slot));}
template<class Ops> void swap(U a,U b,Ops& ops){const auto x=ops.ReadWord(a),y=ops.ReadWord(b);ops.WriteWord(a,y);ops.WriteWord(b,x);}
// 826BAA08: median of three, writing the second slot first.
template<class Ops> void median3(U a,U b,U c,Ops& ops){
  if(key(b,ops)<key(a,ops))swap(b,a,ops);
  if(key(c,ops)<key(b,ops))swap(c,b,ops);
  if(key(b,ops)<key(a,ops))swap(b,a,ops);
}
// 826BB4C8: median of nine for spans above forty elements.
template<class Ops> void median(U a,U b,U c,Ops& ops){
  const U span=(c-a)/4u;
  if(span>40u){const U s=4u*((span+1u)/8u);median3(a,a+s,a+2u*s,ops);median3(b-s,b,b+s,ops);median3(c-2u*s,c-s,c,ops);median3(a+s,b,c-s,ops);}
  else median3(a,b,c,ops);
}
// 826BA230: rotate by cycles, starting at the last GCD lane.
template<class Ops> void rotate(U first,U mid,U end,Ops& ops){
  const U step=(mid-first)/4u,n=(end-first)/4u;U a=n,b=step;
  while(b){const U t=a%b;a=b;b=t;}
  if(!a||a>=n)return;
  for(U lane=a;lane;--lane){U i=lane;const U saved=ops.ReadWord(first+4u*i);
    for(U j=(i+step)%n;j!=lane;j=(i+step)%n){ops.WriteWord(first+4u*i,ops.ReadWord(first+4u*j));i=j;}
    ops.WriteWord(first+4u*i,saved);
  }
}
// 826BB838: insertion path; equal keys are not moved.
template<class Ops> void insertion(U first,U end,Ops& ops){
  if(first==end)return;
  for(U i=first+4u;i<end;i+=4u){U k=key(i,ops),p=i;
    while(p>first&&k<key(p-4u,ops))p-=4u;
    if(p!=i)rotate(p,i,i+4u,ops);
  }
}
// 826BAA70: adjust heap then push held value towards its original hole.
template<class Ops> void adjust(U first,U hole,U length,U value,Ops& ops){
  const U top=hole;U child=2u*(hole+1u);
  while(child<length){if(key(first+4u*child,ops)<key(first+4u*(child-1u),ops))--child;
    ops.WriteWord(first+4u*hole,ops.ReadWord(first+4u*child));hole=child;child=2u*(hole+1u);
  }
  if(child==length){ops.WriteWord(first+4u*hole,ops.ReadWord(first+4u*(length-1u)));hole=length-1u;}
  while(hole>top){const U parent=(hole-1u)/2u;const U p=ops.ReadWord(first+4u*parent);
    if(ops.ReadWord(p)>=ops.ReadWord(value))break;
    ops.WriteWord(first+4u*hole,p);hole=parent;
  }
  ops.WriteWord(first+4u*hole,value);
}
// 826BB568 / 826BB9B8.
template<class Ops> void heapsort(U first,U end,Ops& ops){
  U n=(end-first)/4u;
  for(U i=n/2u;i;){--i;adjust(first,i,n,ops.ReadWord(first+4u*i),ops);}
  while(n>1u){--n;const U v=ops.ReadWord(first+4u*n);ops.WriteWord(first+4u*n,ops.ReadWord(first));adjust(first,0u,n,v,ops);}
}
// 826BB630: median-pivot three-way partition; equal range is [lo,hi).
template<class Ops> std::pair<U,U> partition(U first,U end,Ops& ops){
  U lo=first+4u*((end-first)/8u),hi=lo+4u;
  median(first,lo,end-4u,ops);
  while(lo>first&&key(lo-4u,ops)==key(lo,ops))lo-=4u;
  while(hi<end&&key(hi,ops)==key(lo,ops))hi+=4u;
  U right=hi,left=lo;
  for(;;){
    for(;right<end;right+=4u){const U k=key(right,ops),pivot=key(lo,ops);if(k>pivot)continue;if(k<pivot)break;swap(hi,right,ops);hi+=4u;}
    while(left>first){const U p=left-4u,k=key(p,ops),pivot=key(lo,ops);if(k<pivot){left=p;continue;}if(k>pivot)break;lo-=4u;swap(lo,p,ops);left=p;}
    if(left==first){if(right==end)return {lo,hi};if(hi!=right)swap(lo,hi,ops);swap(lo,right,ops);lo+=4u;hi+=4u;right+=4u;}
    else {left-=4u;if(right==end){lo-=4u;if(left!=lo)swap(left,lo,ops);hi-=4u;swap(lo,hi,ops);}else{swap(right,left,ops);right+=4u;}}
  }
}
// 826BBA28: recurse on smaller partition, iterate on larger; budget
// reduced to floor(ideal/2)+floor(ideal/4), then heap fallback.
template<class Ops> void sort(U first,U end,U ideal,Ops& ops){
  while((end-first)/4u>32u){
    if(!ideal){heapsort(first,end,ops);return;}
    const auto [lo,hi]=partition(first,end,ops);ideal=ideal/2u+ideal/4u;
    if(lo-first<end-hi){sort(first,lo,ideal,ops);first=hi;}
    else{sort(hi,end,ideal,ops);end=lo;}
  }
  insertion(first,end,ops);
}
} // namespace descriptor_sort
// 826BBB58: scan live 12-byte records, sort the compacted pointer range.
// The original uses +192 as an inclusive bound (not +228 live count).
template<class Ops> void PrepareOriginalVmHeapRelocations(std::uint32_t manager,Ops& ops){
  const auto first=ops.ReadWord(manager+188u);auto out=first;
  const auto end=ops.ReadWord(manager+192u);
  for(auto p=ops.ReadWord(manager+184u);p<=end;p+=12u)if(ops.ReadHalf(p+8u)){ops.WriteWord(out,p);out+=4u;}
  descriptor_sort::sort(first,out,(out-first)/4u,ops);
}
// 826BB430: indirect call with no explicit argument setup. Reload next
// from the current node AFTER the call, unlike VM value notifications.
// The caller must supply the original callback ABI and valid list storage.
template<class Ops> void FinishOriginalVmHeapRelocations(std::uint32_t manager,Ops& ops){
  for(auto node=ops.ReadWord(manager+232u);node;node=ops.ReadWord(node+8u))ops.CallVmRelocationFinalizer(ops.ReadWord(node));
}
} // namespace hulk::eor::source_fields
