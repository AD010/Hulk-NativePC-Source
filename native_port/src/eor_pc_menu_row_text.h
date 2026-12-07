#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <optional>
#include <utility>

namespace hulk::eor::ui {
// Only an authenticated ordinary text value widget may show the separate
// value. Numeric/variable-int widgets keep their original typed behavior;
// the label contains the combined representation instead.
struct NativePcRowText {
  std::vector<uint16_t> label,value;
  bool separate_value=false;
};
inline std::optional<std::vector<uint16_t>> NativePcMenuAscii(std::string_view text) {
  if(text.empty() || text.size()>255u)return {};
  std::vector<uint16_t> out;out.reserve(text.size());
  for(unsigned char c:text) {
    if(c<32u || c>126u)return {};
    out.push_back(c);
  }
  return out;
}
inline std::optional<NativePcRowText> PrepareNativePcRowText(
    std::string_view combined,std::string_view label,std::string_view value,
    bool ordinary_text_value) {
  auto fallback=NativePcMenuAscii(combined);
  if(!fallback)return {};
  if(!ordinary_text_value || label.empty() || value.empty())
    return NativePcRowText{std::move(*fallback),{},false};
  auto l=NativePcMenuAscii(label),v=NativePcMenuAscii(value);
  if(!l || !v)return {};
  return NativePcRowText{std::move(*l),std::move(*v),true};
}
} // namespace hulk::eor::ui
