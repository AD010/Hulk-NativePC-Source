#pragma once
#include <optional>
#include <string_view>
namespace hulk::display {
struct HostDisplayModeFlags {bool fullscreen=false,exclusive=false;};
inline constexpr std::optional<HostDisplayModeFlags> ParseHostDisplayMode(std::string_view mode) noexcept {
  if(mode=="Windowed")return HostDisplayModeFlags{false,false};
  if(mode=="Borderless")return HostDisplayModeFlags{true,false};
  if(mode=="Exclusive")return HostDisplayModeFlags{true,true};
  return {};
}
inline constexpr std::optional<bool> ParseDisplayBool(std::string_view value) noexcept {
  if(value=="true" || value=="1")return true;
  if(value=="false" || value=="0")return false;
  return {};
}
inline constexpr std::string_view HostDisplayModeName(std::string_view fullscreen,
    std::string_view exclusive) noexcept {
  const auto f=ParseDisplayBool(fullscreen),e=ParseDisplayBool(exclusive);
  if(!f || !e)return {};
  return !*f?"Windowed":*e?"Exclusive":"Borderless";
}
} // namespace hulk::display
