#pragma once
#include <cstddef>
#include <cstdint>
#include "eor_host_cpu_features.h"
#if (defined(__clang__) || defined(__GNUC__)) && (defined(__x86_64__) || defined(_M_X64) || defined(__i386__))
#include <immintrin.h>
#define HULK_ENDIAN_ROW_AVX2 1
#else
#define HULK_ENDIAN_ROW_AVX2 0
#endif
namespace hulk::eor::textures {
// Nonoverlapping source/destination; byte count is a multiple of WordBytes.
// AVX2 is confined to this function, never enabled for the portable baseline.
template<unsigned WordBytes>
inline void SwapEndianScalar(std::byte* dst,const std::byte* src,size_t bytes) noexcept {
  static_assert(WordBytes==2 || WordBytes==4);
  for(size_t i=0;i<bytes;i+=WordBytes)
    for(unsigned j=0;j<WordBytes;++j)dst[i+j]=src[i+WordBytes-1-j];
}
inline bool EndianRowHasAvx2() noexcept {
#if HULK_ENDIAN_ROW_AVX2
  // Explicit host CPUID/XGETBV avoids __cpu_model from compiler-rt.
  // The OS must enable both XMM and YMM state before the AVX2 path.
  static const bool supported=cpu::DetectUsableAvx2();
  return supported;
#else
  return false;
#endif
}
#if HULK_ENDIAN_ROW_AVX2
template<unsigned WordBytes>
__attribute__((target("avx2"),noinline)) inline void SwapEndianAvx2(
    std::byte* dst,const std::byte* src,size_t bytes) noexcept {
  static_assert(WordBytes==2 || WordBytes==4);
  const auto mask=WordBytes==2?
    _mm256_setr_epi8(1,0,3,2,5,4,7,6,9,8,11,10,13,12,15,14,
                     1,0,3,2,5,4,7,6,9,8,11,10,13,12,15,14):
    _mm256_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12,
                     3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12);
  size_t i=0;
  for(;bytes-i>=32;i+=32) {
    const auto value=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src+i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst+i),_mm256_shuffle_epi8(value,mask));
  }
  SwapEndianScalar<WordBytes>(dst+i,src+i,bytes-i);
}
#endif
template<unsigned WordBytes>
inline void SwapEndianRow(std::byte* dst,const std::byte* src,size_t bytes) noexcept {
#if HULK_ENDIAN_ROW_AVX2
  if(bytes>=32 && EndianRowHasAvx2()) {
    SwapEndianAvx2<WordBytes>(dst,src,bytes);
    return;
  }
#endif
  SwapEndianScalar<WordBytes>(dst,src,bytes);
}
} // namespace hulk::eor::textures
#undef HULK_ENDIAN_ROW_AVX2
