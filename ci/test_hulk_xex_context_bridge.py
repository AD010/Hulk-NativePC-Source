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
        self.assertIn("RunDirectEorSourceCapture([&]", callback)
        self.assertIn("CaptureOriginalXexSourceCall(", callback)
        self.assertNotIn("ActivateDirectEor();", callback)
        self.assertIn("HulkNativeDisableXexHostServicesV1", host)
        self.assertIn("DeactivateDirectEor();", host)
        mode = (ROOT / "native_port/src/eor_xex_runtime_mode.h").read_text()
        self.assertIn("if(result!=0)SetMode(previous);", mode)
        mode_test = (ROOT / "ci/eor_xex_runtime_mode_test.cpp").read_text()
        self.assertIn("unhandled_while_installed", mode_test)
        self.assertIn("const auto unhandled=RunDirectEorSourceCapture", mode_test)
        self.assertIn("const auto accepted=RunDirectEorSourceCapture", mode_test)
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
        memory = (ROOT / "native_port/src/eor_xdk_guest_memory.cpp").read_text()
        self.assertIn("kXexPhysicalGuestWindow=0xA0000000u", mapper)
        self.assertIn("kXexPhysicalMemoryBytes=0x20000000ull", mapper)
        self.assertIn("PlanXexPhysicalGuestAddress", mapper)
        self.assertIn("xex_runtime::DirectEorSourceCallsActive()", memory)
        direct = memory.split("if(xex_runtime::DirectEorSourceCallsActive())", 1)[1].split(
            "constexpr uint64_t offset=0x100000000ull", 1
        )[0]
        self.assertIn("PlanXexPhysicalGuestAddress(address,size)", direct)
        self.assertIn("ReadGuest(base,*guest,out,size)", direct)
        self.assertNotIn("0x100000000ull", direct)
        rex = memory.split("constexpr uint64_t offset=0x100000000ull", 1)[1]
        self.assertIn("ReadGuest(reinterpret_cast<void*>(host+static_cast<uintptr_t>(offset)),address,out,size)", rex)

    def test_register_view_test_covers_all_consumed_nonvolatile_gprs(self):
        source = (ROOT / "ci/eor_xex_guest_runtime_api_test.cpp").read_text()
        for register in ("r1", "r3", "r4", "r5", "r6", "r7", "r8",
                         "r9", "r10", "r27", "r28", "r31"):
            self.assertIn(f"view.{register}.", source)


if __name__ == "__main__":
    unittest.main()
