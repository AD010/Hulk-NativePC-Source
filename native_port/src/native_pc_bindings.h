// Exact Hulk NativePC keyboard/mouse binding tokens recognized by
// native_input_win.cpp::BindTokenDown. Standalone C++20, no RexGlue.
#pragma once

#include <array>
#include <cctype>
#include <string>
#include <string_view>

namespace hulk::options {

inline constexpr std::array<std::string_view, 50> kBindingTokens = {
    "A","B","C","D","E","F","G","H","I","J","K","L","M",
    "N","O","P","Q","R","S","T","U","V","W","X","Y","Z",
    "0","1","2","3","4","5","6","7","8","9",
    "Space","Enter","Tab","Shift","Ctrl","Alt","Esc",
    "Up","Down","Left","Right",
    // Mirror native_input_win.cpp::BindTokenDown exactly.
    "MouseLeft","MouseRight","MouseMiddle"
};

// Only actual Xbox-to-PC input actions present in the current host
// bridge can be modified; no unknown TOML / engine variable may be
// invented from a menu label.
inline bool IsBindingOption(std::string_view key) noexcept {
  constexpr std::array<std::string_view, 21> actions = {
      "hulk_bind_forward", "hulk_bind_backward", "hulk_bind_left",
      "hulk_bind_right", "hulk_bind_menu_up", "hulk_bind_menu_down",
      "hulk_bind_menu_left", "hulk_bind_menu_right",
      "hulk_bind_confirm", "hulk_bind_back", "hulk_bind_primary",
      "hulk_bind_secondary", "hulk_bind_alt_back", "hulk_bind_lb",
      "hulk_bind_rb", "hulk_bind_lt", "hulk_bind_rt",
      "hulk_bind_start", "hulk_bind_select",
      "hulk_bind_rstick_click", "hulk_bind_walk",
  };
  for (auto candidate : actions) if (candidate == key) return true;
  return false;
}

inline bool KeyNameEquals(std::string_view token, std::string_view name) noexcept {
  if (token.size() != name.size()) return false;
  for (size_t i = 0; i < name.size(); ++i)
    if (std::tolower(static_cast<unsigned char>(token[i])) !=
        std::tolower(static_cast<unsigned char>(name[i]))) return false;
  return true;
}
inline bool IsEscapeKey(std::string_view token) noexcept {
  return KeyNameEquals(token, "Esc") || KeyNameEquals(token, "Escape");
}
template <typename Matches>
bool AnyBindingKey(std::string_view names, Matches matches) {
  while (!names.empty()) {
    const auto comma = names.find(',');
    auto token = names.substr(0, comma);
    const auto start = token.find_first_not_of(" \t\n\r\v\f");
    if (start != std::string_view::npos) {
      token = token.substr(start, token.find_last_not_of(" \t\n\r\v\f") - start + 1);
      if (matches(token)) return true;
    }
    if (comma == std::string_view::npos) break;
    names.remove_prefix(comma + 1);
  }
  return false;
}

inline bool IsBindingToken(std::string_view key) noexcept {
  if (key.empty()) return false;
  for (auto candidate : kBindingTokens)
    if (candidate == key) return true;
  return false;
}
// Use the same spellings as the physical Windows input reader. Return a
// canonical token so legacy INI aliases also have a position in the menu.
inline std::string_view CanonicalBindingKey(std::string_view token) noexcept {
  constexpr std::string_view space=" \t\r\n\v\f";
  const auto first=token.find_first_not_of(space);
  if(first==token.npos)return {};
  token=token.substr(first,token.find_last_not_of(space)-first+1);
  if(IsEscapeKey(token))return "Esc";
  if(KeyNameEquals(token,"Return"))return "Enter";
  if(KeyNameEquals(token,"Control"))return "Ctrl";
  for(const auto name:kBindingTokens)if(KeyNameEquals(name,token))return name;
  return {};
}
inline bool IsBindingList(std::string_view names) noexcept {
  // The store writes a single quoted TOML value. Only plain spaces may
  // surround keys in a persisted list; never copy line breaks into it.
  if(names.find_first_of("\t\r\n\v\f")!=names.npos)return false;
  for(;;) {
    const auto comma=names.find(',');
    if(CanonicalBindingKey(names.substr(0,comma)).empty())return false;
    if(comma==names.npos)return true;
    names.remove_prefix(comma+1);
  }
}
// Changing the primary key keeps the alternate keys usable. Selecting an
// existing alternate swaps it with the primary, so neither action is lost.
inline std::string ReplacePrimaryBinding(std::string_view names,std::string_view next) {
  if(!IsBindingToken(next))return {};
  const auto split=names.find(',');
  if(split==names.npos)return std::string(next);
  if(!IsBindingList(names))return {};
  const auto primary=CanonicalBindingKey(names.substr(0,split));
  std::string result(next);
  for(auto rest=names.substr(split+1);;) {
    const auto comma=rest.find(',');
    auto key=CanonicalBindingKey(rest.substr(0,comma));
    result+=',';result+=key==next?primary:key;
    if(comma==rest.npos)return result;
    rest.remove_prefix(comma+1);
  }
}
}  // namespace hulk::options
