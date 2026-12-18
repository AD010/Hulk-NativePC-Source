import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONFIG = tomllib.loads((ROOT / "config" / "game.toml").read_text(encoding="utf-8"))
SIGNATURES = tomllib.loads((ROOT / "profile" / "6534" / "signatures.toml").read_text(encoding="utf-8"))
HOOK_SOURCE = (ROOT / "src" / "game" / "tu1_hooks.cpp").read_text(encoding="utf-8")
NATIVE_BRIDGE = (ROOT.parent / "src" / "eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
API = (ROOT.parent / "src" / "xex_guest_runtime_api.h").read_text(encoding="utf-8")
CMAKE = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")

HELPER = 0x8288D8F8
POST_CALLS = {0x82676344, 0x82676518}


class EndVerticesCaptureFunctionTests(unittest.TestCase):
    def test_helper_is_seeded_but_not_misdeclared_as_pdata_symbol(self):
        function_entries = {item["at"] for item in CONFIG.get("function", [])}
        self.assertIn(HELPER, function_entries)
        self.assertNotIn("D3DDevice_EndVertices", CONFIG.get("symbols", {}))
        self.assertNotIn("D3DDevice_EndVertices", SIGNATURES.get("symbols", {}))
        self.assertIn("HULK_XEX_D3DDEVICE_END_VERTICES UINT32_C(0x8288D8F8)", API)

    def test_post_call_instruction_hooks_are_removed(self):
        hooks = CONFIG.get("hook", [])
        self.assertFalse(any(h.get("at") in POST_CALLS for h in hooks))
        self.assertFalse(any(h.get("call") in {
            "HulkCaptureEndVertices", "HulkCaptureEndVerticesAfterOriginal"
        } for h in hooks))

    def test_real_function_entry_calls_original_body_once_before_capture(self):
        self.assertIn("PPC_EXTERN_FUNC(__imp__sub_8288D8F8);", HOOK_SOURCE)
        start = HOOK_SOURCE.index("PPC_FUNC(sub_8288D8F8)")
        end = HOOK_SOURCE.index("\n}", start)
        wrapper = HOOK_SOURCE[start:end]
        original = "__imp__sub_8288D8F8(ctx, base);"
        capture = "HulkCaptureEndVerticesAfterOriginal(ctx, base);"
        self.assertEqual(wrapper.count(original), 1)
        self.assertEqual(wrapper.count(capture), 1)
        self.assertLess(wrapper.index(original), wrapper.index(capture))

    def test_capture_keeps_existing_eor_bridge_and_native_fail_closed_behavior(self):
        self.assertNotIn('#include "gpu/backend.h"', HOOK_SOURCE)
        self.assertNotIn("gpu::NoRenderer()", HOOK_SOURCE)
        self.assertIn("HulkNativeDisableXexHostServicesV1()", HOOK_SOURCE)
        self.assertIn("::hulk::GameWindowRequestClose()", HOOK_SOURCE)
        self.assertIn("kernel::Shutdown(1);", HOOK_SOURCE)
        self.assertIn(r'"/runtime/gpu/(compiler|renderer)\\.cpp$"', CMAKE)
        self.assertIn("list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX", CMAKE)
        self.assertIn("static void HulkCaptureEndVerticesAfterOriginal(PPCContext& ctx, uint8_t* base)", HOOK_SOURCE)
        self.assertIn("DispatchSourceCall(\n        HULK_XEX_D3DDEVICE_END_VERTICES, ctx, base)", HOOK_SOURCE)
        self.assertIn("HulkXexConsumePendingVerticesV1(", HOOK_SOURCE)
        self.assertLess(HOOK_SOURCE.index("DispatchSourceCall("),
                        HOOK_SOURCE.index("HulkXexConsumePendingVerticesV1("))
        self.assertIn("status == HULK_XEX_BRIDGE_CAPTURE_DISABLED", HOOK_SOURCE)
        self.assertIn("status == HULK_XEX_BRIDGE_OK ? 1 : 0", HOOK_SOURCE)
        self.assertNotIn("gpu::NoRenderer();", HOOK_SOURCE)
        self.assertIn("case HULK_XEX_D3DDEVICE_END_VERTICES:", NATIVE_BRIDGE)
        self.assertIn("CapturePpcDrawWithContext(Kind::EndVertices,function,context,base)", NATIVE_BRIDGE)


if __name__ == "__main__":
    unittest.main()
