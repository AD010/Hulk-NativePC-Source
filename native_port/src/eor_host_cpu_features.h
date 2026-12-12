#pragma once
// Host CPU feature detection, independent of compiler-rt CPU model symbols.
// XGETBV is legal only after CPUID proves XSAVE, OSXSAVE and AVX.
#if (defined(__clang__) || defined(__GNUC__)) && (defined(__x86_64__) || defined(__i386__))
#include <cpuid.h>
// Clang's cpuid.h defines __cpuid as a five-argument macro. Do not leak
// it into Windows SDK headers, where intrin.h declares a two-argument function.
#ifdef __cpuid
#undef __cpuid
#endif
#endif
namespace hulk::eor::cpu {
constexpr bool CanReadAvxXcr0(unsigned leaf1_ecx) noexcept {
  constexpr unsigned required=(1u<<26)|(1u<<27)|(1u<<28);
  return (leaf1_ecx&required)==required;
}
constexpr bool HasUsableAvx2(unsigned max_leaf,unsigned leaf1_ecx,
    unsigned xcr0_low,unsigned leaf7_ebx) noexcept {
  return max_leaf>=7u && CanReadAvxXcr0(leaf1_ecx) &&
      (xcr0_low&6u)==6u && (leaf7_ebx&(1u<<5))!=0u;
}
inline bool DetectUsableAvx2() noexcept {
#if (defined(__clang__) || defined(__GNUC__)) && (defined(__x86_64__) || defined(__i386__))
  const unsigned max_leaf=__get_cpuid_max(0u,nullptr);
  if(max_leaf<7u)return false;
  unsigned a,b,c,d;
  __cpuid_count(1u,0u,a,b,c,d);
  const unsigned features=c;
  if(!CanReadAvxXcr0(features))return false;
  unsigned xcr0_low,xcr0_high;
  __asm__ volatile("xgetbv" : "=a"(xcr0_low),"=d"(xcr0_high) : "c"(0u));
  if((xcr0_low&6u)!=6u)return false;
  __cpuid_count(7u,0u,a,b,c,d);
  return HasUsableAvx2(max_leaf,features,xcr0_low,b);
#else
  return false;
#endif
}
} // namespace hulk::eor::cpu
