#pragma once
#include <cstddef>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace hulk::eor::gpu::cache {
// Rate-limit checkpoints on the renderer's owning thread. Failed writes
// are retried at the same cadence, never on every successful frame.
class CheckpointThrottle {
 public:
  using Clock=std::chrono::steady_clock;
  bool Due(Clock::time_point now,bool dirty) noexcept {
    if(!dirty)return false;
    if(!started_ || now<last_) {started_=true;last_=now;return false;}
    if(now-last_<std::chrono::seconds(30))return false;
    last_=now;return true;
  }
 private:
  bool started_=false;
  Clock::time_point last_{};
};
inline constexpr size_t kMaxBytes=32u<<20;
inline uint32_t Word(std::span<const std::byte> bytes,size_t offset) noexcept {
  uint32_t word=0;
  for(size_t i=0;i<4;++i)
    word|=uint32_t(std::to_integer<uint8_t>(bytes[offset+i]))<<(8u*i);
  return word;
}
// Vulkan version-one pipeline cache header: 32 bytes, little endian.
// The real Vulkan backend independently compares the device/driver UUID.
inline bool ValidHeader(std::span<const std::byte> bytes,uint32_t vendor,uint32_t device) noexcept {
  return bytes.size()>32 && bytes.size()<=kMaxBytes &&
      Word(bytes,0)==32 && Word(bytes,4)==1 &&
      Word(bytes,8)==vendor && Word(bytes,12)==device;
}
inline std::vector<std::byte> Read(const std::filesystem::path& path,uint32_t vendor,uint32_t device) {
  if(path.empty())return {};
  std::error_code error;
  if(!std::filesystem::is_regular_file(path,error) || error)return {};
  const auto size=std::filesystem::file_size(path,error);
  if(error || size<=32 || size>kMaxBytes)return {};
  std::ifstream input(path,std::ios::binary);
  if(!input)return {};
  std::vector<std::byte> data(static_cast<size_t>(size));
  if(!input.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size)) ||
     input.peek()!=std::char_traits<char>::eof() ||
     input.bad() || !ValidHeader(data,vendor,device))return {};
  return data;
}
// Caller publishes the complete temporary file atomically; never truncate
// a previously working cache on an incomplete write.
inline bool Write(const std::filesystem::path& temporary,std::span<const std::byte> bytes) {
  if(temporary.empty() || bytes.size()<=32 || bytes.size()>kMaxBytes)return false;
  std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
  if(!out)return false;
  out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  out.flush();
  const bool ok=out.good();
  out.close();
  return ok && out.good();
}
} // namespace hulk::eor::gpu::cache
