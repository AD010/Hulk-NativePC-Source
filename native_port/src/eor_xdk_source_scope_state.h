#pragma once

// Shared, ReX-free per-guest-thread ownership state. The legacy NativePC
// observer and the direct XEXRecomp source-method wrappers must see the
// SAME stack and setter histories; separate TLS copies silently lose the
// original EoR shader/material owner at the XDK Draw boundary.

#include "eor_xdk_draw_capture.h"
#include "eor_usa_material_textures.h"
#include "eor_engine_geometry_submission.h"

#include <array>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {

inline thread_local std::array<OriginalEorShaderMethodAtDraw,16>
    g_source_shader_method_stack{};
inline thread_local uint8_t g_source_shader_method_depth=0;
inline thread_local uint32_t g_source_shader_rejected_nesting=0;
inline thread_local UsaAppliedMaterial g_applied_item_material{};
inline thread_local OriginalObservedPassHistory g_source_pass_history;
inline thread_local OriginalObservedMaterialHistory g_source_material_history;
struct ObservedFontPass {uint8_t* base=nullptr;uint32_t context=0,state=0;};
inline thread_local ObservedFontPass g_last_source_pass{};
inline thread_local std::optional<native::EngineGeometryEntry> g_engine_geometry_entry;
inline thread_local uint8_t* g_engine_geometry_base=nullptr;

} // namespace hulk::eor::xdk
