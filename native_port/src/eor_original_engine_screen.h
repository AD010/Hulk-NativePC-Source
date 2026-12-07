#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// USA engine initialization, not an inferred Xenos surface or previous Present.
// 8263ADB0: vtable 8206B008, singleton published at 82E78710.
// 8263AF08: +1216 initialized, width/height at 82E2D990/94,
//           the returned device is stored at +1220.
struct OriginalEngineScreen {
  uint32_t owner=0,device=0,width=0,height=0;
  constexpr bool operator==(const OriginalEngineScreen&) const noexcept=default;
};
inline constexpr uint32_t kOriginalEngineRendererSingleton=0x82e78710u;
inline constexpr uint32_t kOriginalEngineRendererVtable=0x8206b008u;
inline constexpr uint32_t kOriginalEngineScreenSize=0x82e2d990u;

// Reader must snapshot actual guest memory, returning false on unreadable
// regions. A stable reread is a conservative observation, not a lock or
// proof that the device will remain unchanged in a later source epoch.
template<class Reader>
std::optional<OriginalEngineScreen> ReadOriginalEngineScreen(
    uint32_t device,Reader&& read) noexcept {
  if(!device || (device&3u))return {};
  const auto word=[](const std::byte* p) noexcept {
    uint32_t v=0;
    for(size_t n=0;n<4u;++n)v=(v<<8u)|std::to_integer<uint8_t>(p[n]);
    return v;
  };
  const auto scalar=[&](uint32_t address)->std::optional<uint32_t> {
    std::array<std::byte,4> bytes{};
    if(!read(address,bytes.data(),bytes.size()))return {};
    return word(bytes.data());
  };
  const auto owner=scalar(kOriginalEngineRendererSingleton);
  if(!owner || !*owner || (*owner&3u) || uint64_t(*owner)+1224u>0x100000000ull)return {};
  const auto observe=[&]()->std::optional<OriginalEngineScreen> {
    const auto vtable=scalar(*owner);
    std::array<std::byte,8> fields{},size{};
    if(!vtable || *vtable!=kOriginalEngineRendererVtable ||
       !read(*owner+1216u,fields.data(),fields.size()) ||
       word(fields.data())!=1u || word(fields.data()+4)!=device ||
       !read(kOriginalEngineScreenSize,size.data(),size.size()))return {};
    const auto w=word(size.data()),h=word(size.data()+4);
    if(!w || !h || w>8192u || h>8192u)return {};
    return OriginalEngineScreen{*owner,device,w,h};
  };
  const auto first=observe();
  if(!first)return {};
  const auto second=observe();
  if(first!=second || scalar(kOriginalEngineRendererSingleton)!=owner)return {};
  return first;
}
} // namespace hulk::eor::xdk
