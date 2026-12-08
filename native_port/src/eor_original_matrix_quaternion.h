#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826C5DA8. Original trace-positive and largest-diagonal branches.
// Source matrix and output are distinct live regions; finite binary32,
// positive radicand and round-to-nearest-even are required. Preserve
// source table reads and ordered stores; do not normalize the result.
template<class Ops> void OriginalMatrixToQuaternion(std::uint32_t out,std::uint32_t matrix,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const auto y=f(matrix+20u),x=f(matrix),z=f(matrix+40u),zero=f(0x820005a0u);
  const float trace=(x+y)+z;
  if(trace>zero){
    const auto one=f(0x82000428u),half=f(0x82000a44u);
    const float root=std::sqrt(trace+one),inv=half/root;
    w(out+12u,root*half);
    const float a=f(matrix+36u),b=f(matrix+24u);w(out,(b-a)*inv);
    const float c=f(matrix+8u),d=f(matrix+32u);w(out+4u,(d-c)*inv);
    const float e=f(matrix+4u),g=f(matrix+16u);w(out+8u,(e-g)*inv);
  }else{
    U i=y>x?1u:0u;
    if(z>f(matrix+20u*i))i=2u;
    const float a=f(matrix+20u*i);
    const U j=ops.ReadWord(0x82e31118u+4u*i);
    const float b=f(matrix+20u*j);
    const U k=ops.ReadWord(0x82e31118u+4u*j);
    const float c=f(matrix+20u*k),one=f(0x82000428u),half=f(0x82000a44u);
    const float root=std::sqrt(((a-b)-c)+one),inv=half/root;
    w(out+4u*i,root*half);
    const float m_kj=f(matrix+16u*k+4u*j),m_jk=f(matrix+16u*j+4u*k);
    w(out+12u,(m_jk-m_kj)*inv);
    const float m_ij=f(matrix+16u*i+4u*j),m_ji=f(matrix+16u*j+4u*i);
    w(out+4u*j,(m_ji+m_ij)*inv);
    const float m_ki=f(matrix+16u*k+4u*i),m_ik=f(matrix+16u*i+4u*k);
    w(out+4u*k,(m_ki+m_ik)*inv);
  }
}
} // namespace hulk::eor::source_fields
