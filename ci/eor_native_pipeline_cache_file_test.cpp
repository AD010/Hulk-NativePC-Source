#include "../native_port/src/eor_native_pipeline_cache_file.h"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <string>
namespace fs=std::filesystem;
using namespace hulk::eor::gpu::cache;
int main(){
  using namespace std::chrono_literals;
  CheckpointThrottle throttle;
  const CheckpointThrottle::Clock::time_point t{};
  assert(!throttle.Due(t,false));
  assert(!throttle.Due(t,true));
  assert(!throttle.Due(t+29s,true));
  assert(throttle.Due(t+30s,true));
  assert(!throttle.Due(t+30s,true));
  assert(!throttle.Due(t+59s,true));
  assert(throttle.Due(t+60s,true));
  assert(!throttle.Due(t+90s,false));
  assert(throttle.Due(t+90s,true));
  assert(!throttle.Due(t+1s,true));
  assert(throttle.Due(t+31s,true));
  std::vector<std::byte> bytes(48);
  const auto put=[&](size_t at,uint32_t value){
    for(size_t i=0;i<4;++i)bytes[at+i]=std::byte((value>>(8*i))&255u);
  };
  put(0,32);put(4,1);put(8,0x10de);put(12,0x1234);
  assert(ValidHeader(bytes,0x10de,0x1234));
  assert(!ValidHeader(bytes,0x1002,0x1234));
  assert(!ValidHeader(bytes,0x10de,0x1235));
  assert(!ValidHeader(std::span<const std::byte>{bytes}.first(31),0x10de,0x1234));
  put(4,2);assert(!ValidHeader(bytes,0x10de,0x1234));put(4,1);
  put(0,0);assert(!ValidHeader(bytes,0x10de,0x1234));put(0,32);
  const auto root=fs::temp_directory_path()/("hulk-pso-"+std::to_string(
      std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directory(root);
  struct Cleanup{fs::path path;~Cleanup(){std::error_code e;fs::remove_all(path,e);}} cleanup{root};
  const auto file=root/"cache.bin";
  assert(Read(file,0x10de,0x1234).empty());
  assert(Write(file,bytes));
  assert(Read(file,0x10de,0x1234)==bytes);
  assert(Read(file,0x1002,0x1234).empty());
  assert(!Write(file,std::span<const std::byte>{bytes}.first(32)));
  assert(Read(file,0x10de,0x1234)==bytes);
  fs::resize_file(file,kMaxBytes+1);
  assert(Read(file,0x10de,0x1234).empty());
  fs::resize_file(file,31);
  assert(Read(file,0x10de,0x1234).empty());
}
