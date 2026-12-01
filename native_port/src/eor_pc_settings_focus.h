#pragma once
#include <optional>

namespace hulk::eor::ui {
enum class PcSettingsFocus { Unknown, Lost, Owned };
// The verified original StorageOption row does not require a Hidden
// property. Its actual Selector child owns focus, as in VM dispatch.
// Other callers retain the strict two-property requirement. An explicit
// hidden row or an unknown selector never authorizes a fresh PC shortcut.
inline PcSettingsFocus ClassifyPcSettingsFocus(std::optional<bool> row_hidden,
    std::optional<bool> selector_hidden,bool verified_optional_row=false) noexcept {
  if(row_hidden==true || selector_hidden==true)return PcSettingsFocus::Lost;
  if(selector_hidden==false && (row_hidden==false || verified_optional_row))
    return PcSettingsFocus::Owned;
  return PcSettingsFocus::Unknown;
}
} // namespace hulk::eor::ui
