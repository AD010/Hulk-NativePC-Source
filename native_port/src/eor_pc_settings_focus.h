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
// A physical confirm may be visible to GetAsyncKeyState before its first
// WM_KEYDOWN reaches the window queue. In the verified PC Settings row,
// suppress that held sample without manufacturing an action. The queued
// edge remains the sole keyboard dispatch authority. Outside the owned
// row the original game must continue to receive its ordinary input.
inline constexpr bool PcSettingsNeedsKeyInspection(bool expanded,
    bool confirm_edge,bool confirm_held) noexcept {
  return expanded || confirm_edge || confirm_held;
}
inline constexpr bool PcSettingsConsumeIdleKeys(bool expanded,
    bool confirm_held,PcSettingsFocus focus) noexcept {
  return focus==PcSettingsFocus::Owned && (expanded || confirm_held);
}
} // namespace hulk::eor::ui
