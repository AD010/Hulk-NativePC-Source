#pragma once
// Shared PC menu command backend: independent of ImGui, VM and ReXGlue.
// A frontend supplies its authenticated user event and the real host setter.
// No guessed EoR object addresses, simulated menu events or UI rendering.
#include "native_pc_options_store.h"
#include "native_pc_bindings.h"
#include "native_audio_options.h"
#include "native_resolution.h"
#include "native_display_mode.h"

namespace hulk::options {
struct PcMenuCommitResult {
  bool persisted=false;
  bool live_applied=false;
  bool RestartRequired() const noexcept {return persisted && !live_applied;}
};
inline bool IsLivePcMenuOption(std::string_view key) noexcept {
  return IsBindingOption(key) ||
      key=="hulk_mouse_invert_x" || key=="hulk_mouse_invert_y" ||
      key=="hulk_mouse_sensitivity" ||
      key=="hulk_mouse_horizontal_multiplier" || key=="hulk_mouse_vertical_multiplier" ||
      key=="vsync" || key=="hulk_guest_swap_fps_cap" ||
      key=="hulk_world_anisotropy" || key=="hulk_world_full_mips" || key=="hulk_eor_spatial_aa" ||
      // The original scheduler reads this flag at each authenticated floor
      // callback and resets its thread-local debt when disabled.
      key=="hulk_original_havok_catchup" ||
      key=="hulk_original_fog_distance_multiplier" || IsLiveHostAudioOption(key);
}
template<class Persist,class Apply>
PcMenuCommitResult CommitPcMenuValue(std::string_view key,std::string_view value,
                                    Persist&& persist,Apply&& apply) {
  try {if(!persist(key,value))return {};}
  catch(...) {return {};}
  // A persisted value remains restart-required if the host setter fails
  // or throws. Do not unwind into the original StorageOption VM event
  // after a native option has already been committed to disk.
  if(!IsLivePcMenuOption(key))return {true,false};
  try {return {true,apply(key,value)};}
  catch(...) {return {true,false};}
}
template<class Apply>
PcMenuCommitResult CommitLivePcMenuValue(std::string_view key,std::string_view value,Apply&& apply) {
  // Windows native storage is mandatory, not a player-adjustable mode.
  if(key=="hulk_native_pc_saves")return {};
  if(key=="display_mode") {
    if(!SaveLiveDisplayMode(value))return {};
    try {return {true,apply(key,value)};}
    catch(...) {return {true,false};}
  }
  if(key=="window_size") {
    const auto size=display::ParseHostSize(value);
    return size?PcMenuCommitResult{SaveLiveWindowSize(size->width,size->height),false}:
                PcMenuCommitResult{};
  }
  return CommitPcMenuValue(key,value,SaveLiveOption,apply);
}
// The original EoR UI receives the same actions as gameplay. A binding
// used to navigate that page must not be applied while editing the page.
inline bool OriginalPcMenuDeferredBinding(std::string_view key) noexcept {
  return IsBindingOption(key) &&
      (key=="hulk_bind_confirm" || key=="hulk_bind_back" ||
       key=="hulk_bind_alt_back" || key=="hulk_bind_start" ||
       key=="hulk_bind_select" || key.starts_with("hulk_bind_menu_"));
}
template<class Apply>
PcMenuCommitResult CommitOriginalPcMenuValue(std::string_view key,std::string_view value,Apply&& apply) {
  if(OriginalPcMenuDeferredBinding(key))return {SaveLiveOption(key,value),false};
  return CommitLivePcMenuValue(key,value,apply);
}
} // namespace hulk::options
