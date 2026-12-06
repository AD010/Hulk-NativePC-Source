#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace hulk::eor::native {
// ERTexture source object, not a hardware handle. 825F9DC0 loads the
// active wrapper at +20; 82675DD8 loads its resource identity at +24.
struct EngineTextureIdentity {
  uint32_t asset=0,wrapper=0,resource=0,hash=0;
  bool operator==(const EngineTextureIdentity&) const=default;
};
enum class EngineTextureStatus : uint8_t { Unreadable, Inactive, Active };
struct EngineTextureObservation {
  EngineTextureStatus status=EngineTextureStatus::Unreadable;
  EngineTextureIdentity identity{};
};
inline constexpr uint32_t EngineTextureIdentityWord(const std::byte* p) noexcept {
  return (std::to_integer<uint32_t>(p[0])<<24) |
      (std::to_integer<uint32_t>(p[1])<<16) |
      (std::to_integer<uint32_t>(p[2])<<8) | std::to_integer<uint32_t>(p[3]);
}
// Read the actual ERTexture without requiring a GPU binding to find it.
// Distinguish a proved inactive object from inaccessible memory: the
// latter cannot establish that a competing archive owner has disappeared.
template<class Read> inline EngineTextureObservation ObserveEngineTexture(
    uint32_t asset,Read read) noexcept {
  std::array<std::byte,24> header{};
  if(!asset || uint64_t(asset)+header.size()>(uint64_t{1}<<32) ||
     !read(asset,header.data(),header.size()))return {};
  if(EngineTextureIdentityWord(header.data())!=0x82070CB8u)
    return {EngineTextureStatus::Inactive,{}};
  const auto wrapper=EngineTextureIdentityWord(header.data()+20);
  const auto hash=EngineTextureIdentityWord(header.data()+12);
  if(!wrapper)return {EngineTextureStatus::Inactive,{asset,0,0,hash}};
  std::array<std::byte,4> word{};
  if(uint64_t(wrapper)+28u>(uint64_t{1}<<32) ||
     !read(wrapper+24u,word.data(),word.size()))return {};
  const auto resource=EngineTextureIdentityWord(word.data());
  return {resource?EngineTextureStatus::Active:EngineTextureStatus::Inactive,
          {asset,wrapper,resource,hash}};
}
// Resolve only previously observed identities for this exact resource.
// Inaccessible competitors and unobserved changes must not make another
// texture appear unique. An active resource with no archive hash is not
// evidence of a particular archive texture either.
template<class Read> inline std::optional<EngineTextureIdentity>
FindObservedEngineTexture(uint32_t resource,
    std::span<const EngineTextureIdentity> observed,Read read) noexcept {
  if(!resource)return {};
  std::optional<EngineTextureIdentity> found;
  for(const auto& old:observed) {
    const auto current=ObserveEngineTexture(old.asset,read);
    if(current.status==EngineTextureStatus::Unreadable)return {};
    if(current.status!=EngineTextureStatus::Active ||
       current.identity.resource!=resource)continue;
    if(!current.identity.hash ||
       std::find(observed.begin(),observed.end(),current.identity)==observed.end())return {};
    if(found && found->hash!=current.identity.hash)return {};
    found=current.identity;
  }
  return found;
}
} // namespace hulk::eor::native
