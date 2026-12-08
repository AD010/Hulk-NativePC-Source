#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace hulk::eor::input_source {
// The USA 82678E30 consumer calls 828AA818 at 82678E54, then reads
// only the four int16 axes at stack+120..126. It never reads packet,
// button or trigger bytes. No discrete PC event may be consumed there.
// Other observed callers 8265E3A4 and 8267929C do read buttons. Retain
// normal handling for unrecognized or changed code, not a guessed ABI.
template<class Read>
bool OriginalAnalogOnlyPoll(uint64_t lr,Read&& read) noexcept {
  if(lr!=0x82678e58u)return false;
  std::array<std::byte,0x210> bytes{};
  if(!read(0x82678e30u,bytes.data(),bytes.size()))return false;
  uint64_t h=0xcbf29ce484222325ull;
  for(auto b:bytes)h=(h^std::to_integer<uint8_t>(b))*0x100000001b3ull;
  return h==0xc59c1ec762745d33ull;
}
} // namespace hulk::eor::input_source
