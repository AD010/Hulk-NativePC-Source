#!/usr/bin/env python3
"""Guard the direct XEX register route into the existing EoR capture code."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class XexContextBridgeTests(unittest.TestCase):
    def test_host_callback_does_not_construct_or_include_rex_context(self):
        source = (ROOT / "native_port/src/eor_xex_host_bridge.cpp").read_text()
        self.assertIn('#include "xex_guest_runtime_api.h"', source)
        self.assertIn('#include "eor_xex_source_capture.h"', source)
        self.assertIn("CaptureOriginalXexSourceCall(", source)
        self.assertNotIn("PPCContext", source)
        self.assertNotIn("MakeReXContext", source)
        self.assertNotIn("eor_xdk_hook_bridge.h", source)

    def test_xex_capture_uses_native_snapshot_view(self):
        source = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn('#include "eor_xex_guest_context_view.h"', source)
        self.assertIn("guest::XexPpcContextView<HulkXexPpcRegistersV1>", source)
        self.assertIn("CapturePpcDrawWithContext", source)
        self.assertIn("CapturePpcCommandWithContext", source)
        self.assertIn("int32_t CaptureOriginalXexSourceCall(", source)
        self.assertIn("FinishOriginalPresent();", source)
        for symbol in (
            "HULK_XEX_D3DDEVICE_DRAW_VERTICES",
            "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES",
            "HULK_XEX_D3DDEVICE_END_VERTICES",
            "HULK_XEX_D3DDEVICE_SET_RENDER_TARGET",
            "HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE",
            "HULK_XEX_D3DDEVICE_CLEAR_F",
            "HULK_XEX_D3DDEVICE_RESOLVE",
            "HULK_XEX_D3DDEVICE_BEGIN_TILING",
            "HULK_XEX_D3DDEVICE_END_TILING",
            "HULK_XEX_D3DDEVICE_SWAP",
        ):
            self.assertIn(symbol, source)

    def test_end_vertices_uses_the_existing_native_end_draw_capture_kind(self):
        source = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        case = source.split("case HULK_XEX_D3DDEVICE_END_VERTICES:", 1)[1].split("break;", 1)[0]
        self.assertIn("CapturePpcDrawWithContext(Kind::EndVertices,function,context,base);", case)
        self.assertNotIn("CapturePpcCommandWithContext", case)

    def test_direct_xex_mode_owns_capture_and_replay_gates(self):
        source = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn('#include "eor_xex_runtime_mode.h"', source)
        self.assertIn("xex_runtime::DirectEorSourceCallsActive()", source)
        self.assertIn("xex_runtime::NativeEorReplayActive()", source)
        self.assertIn("bool CaptureEnabled() noexcept", source)
        self.assertIn("bool EorReplayEnabled() noexcept", source)
        host = (ROOT / "native_port/src/eor_xex_host_bridge.cpp").read_text()
        # Install the callback table first, then enable persistent direct
        # capture before kernel::Boot. Per-call failures restore that
        # already-installed mode rather than disabling the live renderer.
        callback = host.split('extern "C" int32_t HulkNativeCaptureXexSourceCall', 1)[1].split(
            'extern "C" int32_t HulkNativeBuildXexHostServicesV1', 1)[0]
        self.assertIn("XexSourceCallContext context{guest_call};", callback)
        self.assertIn("&CaptureXexSourceCall,&context", callback)
        self.assertIn("int32_t CaptureXexSourceCall(void* opaque)", host)
        self.assertIn("CaptureOriginalXexSourceCall(", host)
        self.assertNotIn("ActivateDirectEor();", callback)
        self.assertIn("HulkNativeDisableXexHostServicesV1", host)
        self.assertIn("DeactivateDirectEor();", host)
        mode = (ROOT / "native_port/src/eor_xex_runtime_mode.h").read_text()
        mode_source = (ROOT / "native_port/src/eor_xex_runtime_mode.cpp").read_text()
        self.assertIn("SourceCaptureCallback", mode)
        self.assertNotIn("try {", mode)
        self.assertIn("if(result!=HULK_XEX_BRIDGE_OK)SetMode(previous);", mode_source)
        self.assertIn("std::lock_guard<std::recursive_mutex> lock(g_mode_mutex);", mode_source)
        self.assertIn("} catch(...) {", mode_source)
        self.assertIn("SetMode(previous);\n            return HULK_XEX_BRIDGE_EXCEPTION;", mode_source)
        native_cmake = (ROOT / "native_port/CMakeLists.txt").read_text()
        adapter_start = native_cmake.index("add_library(hulk_xex_compat_core STATIC")
        adapter_end = native_cmake.index("\n    )", adapter_start)
        self.assertIn("src/eor_xex_runtime_mode.cpp", native_cmake[adapter_start:adapter_end])
        mode_test = (ROOT / "ci/eor_xex_runtime_mode_test.cpp").read_text()
        self.assertIn("unhandled_while_installed", mode_test)
        self.assertIn("const auto unhandled=RunCapture", mode_test)
        self.assertIn("const auto accepted=RunCapture", mode_test)
        self.assertIn("Two guest callbacks may be concurrent", mode_test)
        api = (ROOT / "native_port/src/xex_guest_runtime_api.h").read_text()
        self.assertIn("HulkXexRuntimeInstallHostServicesV1", api)
        self.assertIn("HulkNativeEnableXexHostServicesV1", api)
        builder = host.split('extern "C" int32_t HulkNativeBuildXexHostServicesV1', 1)[1].split(
            'extern "C" int32_t HulkNativeEnableXexHostServicesV1', 1)[0]
        enable = host.split('extern "C" int32_t HulkNativeEnableXexHostServicesV1', 1)[1].split(
            'extern "C" int32_t HulkNativeDisableXexHostServicesV1', 1)[0]
        self.assertNotIn("RunDirectEorSourceCapture", builder)
        self.assertNotIn("ActivateDirectEor();", builder)
        self.assertIn("ActivateDirectEor();", enable)

    def test_old_capture_api_remains_behind_compatibility_wrappers(self):
        source = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("void CapturePpcDraw(Kind kind", source)
        self.assertIn("CapturePpcDrawWithContext(kind,guest,ctx,guest_base);", source)
        self.assertIn("void CapturePpcCommand(CommandKind kind", source)
        self.assertIn("CapturePpcCommandWithContext(kind,guest,ctx,guest_base);", source)
        self.assertIn("CaptureOriginalSourceCall(OriginalSourceCall role", source)

    def test_xex_physical_memory_uses_the_pinned_a0000000_alias(self):
        mapper = (ROOT / "native_port/src/eor_guest_memory_range.h").read_text()
        memory = (ROOT / "native_port/src/eor_guest_memory.cpp").read_text()
        wrappers = (ROOT / "native_port/src/eor_xdk_guest_memory.cpp").read_text()
        self.assertIn("kXexPhysicalGuestWindow=0xA0000000u", mapper)
        self.assertIn("kXexPhysicalMemoryBytes=0x20000000ull", mapper)
        self.assertIn("PlanXexPhysicalGuestAddress", mapper)
        self.assertIn("xex_runtime::DirectEorSourceCallsActive()", memory)
        direct = memory.split("if(hulk::eor::xdk::xex_runtime::DirectEorSourceCallsActive())", 1)[1].split(
            "constexpr uint64_t legacy_physical_offset=0x100000000ull", 1
        )[0]
        self.assertIn("PlanXexPhysicalGuestAddress(address,size)", direct)
        self.assertIn("return guest && Read(base,*guest,output,size)", direct)
        self.assertNotIn("0x100000000ull", direct)
        legacy = memory.split("constexpr uint64_t legacy_physical_offset=0x100000000ull", 1)[1]
        self.assertIn("Read(reinterpret_cast<void*>(host+static_cast<uintptr_t>(legacy_physical_offset)),", legacy)
        self.assertIn("return guest_memory::ReadOriginalPhysical(base,address,out,size);", wrappers)

    def test_rex_free_guest_memory_provider_is_shared_and_linked_into_xex_target(self):
        source = (ROOT / "native_port/src/eor_guest_memory.cpp").read_text()
        wrappers = (ROOT / "native_port/src/eor_xdk_guest_memory.cpp").read_text()
        native_cmake = (ROOT / "native_port/CMakeLists.txt").read_text()
        xex_cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text()
        self.assertIn("namespace hulk::eor::guest_memory", source)
        self.assertNotIn('#include <rex/', source)
        self.assertNotIn("PPCContext", source)
        self.assertIn("VirtualQuery", source)
        self.assertIn("ResidentGuestPagesReadable", source)
        self.assertIn("return guest_memory::Read(state,address,output,length);", wrappers)
        adapter_start = native_cmake.index("add_library(hulk_xex_compat_core STATIC")
        adapter_end = native_cmake.index("\n    )", adapter_start)
        self.assertIn("src/eor_guest_memory.cpp", native_cmake[adapter_start:adapter_end])
        core_start = native_cmake.index("add_library(hulk_native_core STATIC")
        core_end = native_cmake.index("\n)", core_start)
        self.assertNotIn("src/eor_guest_memory.cpp", native_cmake[core_start:core_end])
        self.assertNotIn(
            "target_sources(incredible_hulk PRIVATE ../src/eor_guest_memory.cpp)",
            xex_cmake,
        )
        resources_start = native_cmake.index(
            "function(hulk_add_eor_native_resources_target)"
        )
        resources_end = native_cmake.index("endfunction()", resources_start)
        resources_target = native_cmake[resources_start:resources_end]
        self.assertIn("target_link_libraries(hulk_eor_native_resources PUBLIC", resources_target)
        self.assertIn("hulk_native_core hulk_eor_native_pc_resources Threads::Threads", resources_target)
        pc_start = native_cmake.index("function(hulk_add_eor_native_pc_resources_target)")
        pc_end = native_cmake.index("endfunction()", pc_start)
        pc_target = native_cmake[pc_start:pc_end]
        self.assertIn(
            "target_link_libraries(hulk_eor_native_pc_resources PUBLIC hulk_native_core)",
            pc_target,
        )
        self.assertIn(
            "target_link_libraries(hulk_xex_eor_bridge PUBLIC",
            xex_cmake,
        )
        self.assertIn("hulk_eor_native_gpu hulk_xex_compat_core", xex_cmake)
        self.assertIn(
            "target_link_libraries(incredible_hulk PRIVATE hulk_xex_eor_bridge)",
            xex_cmake,
        )
        self.assertIn('"${CMAKE_CURRENT_SOURCE_DIR}/.."', xex_cmake)
        memory_test = (ROOT / "ci/eor_native_guest_memory_test.cpp").read_text()
        self.assertIn("0xA0010000ull", memory_test)
        self.assertIn("PAGE_NOACCESS", memory_test)
        self.assertIn("PlanXexPhysicalGuestAddress(0x3000u,16u)", memory_test)

    def test_direct_native_input_publishes_pc_prompt_mode_and_uses_native_defaults(self):
        source = (ROOT / "native_port/recompiler/src/common/hulk_native_input.cpp").read_text()
        initialize = source.split("bool Initialize(HWND hwnd)", 1)[1].split(
            "void Shutdown()", 1)[0]
        shutdown = source.split("void Shutdown()", 1)[1].split(
            "void ApplyPad(", 1)[0]
        self.assertIn('#include "eor_native_ui_prompts.h"', source)
        self.assertIn("PublishPcPromptInput(true)", initialize)
        self.assertIn("PublishPcPromptInput(false)", shutdown)
        hook = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("#if defined(HULK_XEX_RUNTIME)", hook)
        self.assertIn("const auto value=ui::DefaultPcPromptBinding(key);", hook)
        self.assertIn("pc_bindings.emplace(key,std::string(value));", hook)
        prompts = (ROOT / "native_port/src/eor_native_ui_prompts.h").read_text()
        for name, value in (("confirm", "Space"), ("back", "F"),
                            ("primary", "MouseLeft"), ("secondary", "MouseRight")):
            self.assertIn(f'key=="hulk_bind_{name}")return "{value}"', prompts)
        cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("target_compile_options(hulk_xex_native_ui_prompt_test PRIVATE /UNDEBUG /EHsc)", cmake)
        self.assertIn("target_compile_options(hulk_xex_native_ui_prompt_test PRIVATE -UNDEBUG -fexceptions)", cmake)

    def test_register_view_test_covers_all_consumed_nonvolatile_gprs(self):
        source = (ROOT / "ci/eor_xex_guest_runtime_api_test.cpp").read_text()
        for register in ("r1", "r3", "r4", "r5", "r6", "r7", "r8",
                         "r9", "r10", "r27", "r28", "r31"):
            self.assertIn(f"view.{register}.", source)

    def test_ninth_indexed_up_argument_survives_native_capture_timeline(self):
        view = (ROOT / "native_port/src/eor_xex_guest_context_view.h").read_text()
        hook = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        draw = (ROOT / "native_port/src/eor_xdk_draw_capture.h").read_text()
        capture = (ROOT / "native_port/src/eor_xdk_draw_capture.cpp").read_text()
        test = (ROOT / "ci/eor_xdk_draw_capture_test.cpp").read_text()
        self.assertIn("RegisterValue r11{}", view)
        self.assertIn("r11.u64 = source_->r[11]", view)
        self.assertIn("source_->r[11] = r11.u64", view)
        self.assertIn("draw.source_r11=ctx.r11.u32", hook)
        self.assertIn("uint32_t source_r11=0", draw)
        self.assertIn("command.source_r11=call.source_r11", capture)
        self.assertIn("event.source_r11!=original.source_r11", capture)
        self.assertIn("cmd.source_r11!=call.source_r11", capture)
        self.assertIn("initial_prefix->commands[0].source_r11==32u", test)


if __name__ == "__main__":
    unittest.main()
