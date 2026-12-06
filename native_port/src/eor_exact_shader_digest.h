#pragma once
#include "native_sha256.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace hulk::eor::aot::detail {
// A digest cache is only a mathematical optimization. Each lookup compares
// the complete current byte sequence; no address, shader stage, bank entry,
// guest memory permission or draw provenance is cached here.
template<size_t Slots,size_t MaxBytes>
inline std::array<uint8_t,32> CachedExactShaderDigest(
    std::span<const uint8_t> bytes) noexcept {
  static_assert(Slots && !(Slots&(Slots-1)));
  if(bytes.empty() || bytes.size()>MaxBytes)return crypto::Sha256(bytes);
  struct Entry {std::vector<uint8_t> bytes;std::array<uint8_t,32> digest{};};
  static thread_local std::array<Entry,Slots> cache;
  uint64_t key=0xcbf29ce484222325ull;
  size_t i=0;
  for(;bytes.size()-i>=8;i+=8) {
    uint64_t word=0;std::memcpy(&word,bytes.data()+i,8);
    key=(key^word)*0x100000001b3ull;
  }
  for(;i<bytes.size();++i)key=(key^bytes[i])*0x100000001b3ull;
  auto& entry=cache[static_cast<size_t>((key^(key>>32))&(Slots-1))];
  if(entry.bytes.size()==bytes.size() &&
     std::memcmp(bytes.data(),entry.bytes.data(),bytes.size())==0)
    return entry.digest;
  const auto digest=crypto::Sha256(bytes);
  try {
    entry.bytes.assign(bytes.begin(),bytes.end());
    entry.digest=digest;
  } catch (...) {entry.bytes.clear();}
  return digest;
}
inline std::array<uint8_t,32> ExactShaderDigest(
    std::span<const uint8_t> bytes) noexcept {
  // Keep the existing small-header cache isolated from larger live physical
  // programs. The larger tier has at most 64 * 64 KiB of retained payload;
  // oversized programs still hash directly. No AVX or vendor SDK required.
  if(bytes.size()<=4096u)return CachedExactShaderDigest<512,4096>(bytes);
  return CachedExactShaderDigest<64,65536>(bytes);
}
} // namespace hulk::eor::aot::detail
