import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONFIG = tomllib.loads((ROOT / "config" / "game.toml").read_text(encoding="utf-8"))
SIGNATURES = tomllib.loads((ROOT / "profile" / "6534" / "signatures.toml").read_text(encoding="utf-8"))
HOOK_SOURCE = (ROOT / "src" / "game" / "tu1_hooks.cpp").read_text(encoding="utf-8")
NATIVE_BRIDGE = (ROOT.parent / "native_port" / "src" / "eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
API = (ROOT.parent / "native_port" / "src" / "xex_guest_runtime_api.h").read_text(encoding="utf-8")

EXPECTED_REGS = ["r1", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r27", "r28", "r31", "lr"]
EXPECTED_HOOKS = {0x82676344, 0x82676518}

class EndVerticesCaptureHookTests(unittest.TestCase):
    def test_helper_is_not_misdeclared_as_a_pdata_symbol(self):
        self.assertNotIn("D3DDevice_EndVertices", CONFIG.get("symbols", {}))
        self.assertNotIn("D3DDevice_EndVertices", SIGNATURES.get("symbols", {}))
        self.assertIn("HULK_XEX_D3DDEVICE_END_VERTICES UINT32_C(0x8288D8F8)", API)

    def test_both_post_call_sites_are_hooked_once(self):
        hooks = [h for h in CONFIG.get("hook", []) if h.get("call") == "HulkCaptureEndVertices"]
        self.assertEqual(len(hooks), 2)
        self.assertEqual({h["at"] for h in hooks}, EXPECTED_HOOKS)
        for hook in hooks:
            self.assertFalse(hook.get("after", False))
            self.assertNotIn("on_true", hook)
            self.assertNotIn("on_false", hook)
            self.assertEqual(hook["regs"], EXPECTED_REGS)

    def test_hook_runs_existing_capture_and_fails_closed(self):
        self.assertIn("#include \"sdk/hulk_eor_guest_bridge.h\"", HOOK_SOURCE)
        self.assertIn("#include \"gpu/backend.h\"", HOOK_SOURCE)
        self.assertIn("PPC_HOST_API void HulkCaptureEndVertices(PPCContext& ctx, uint8_t* base)", HOOK_SOURCE)
        self.assertIn("DispatchSourceCall(\n        HULK_XEX_D3DDEVICE_END_VERTICES, ctx, base)", HOOK_SOURCE)
        self.assertIn("HulkXexConsumePendingVerticesV1(", HOOK_SOURCE)
        self.assertLess(HOOK_SOURCE.index("DispatchSourceCall("),
                        HOOK_SOURCE.index("HulkXexConsumePendingVerticesV1("))
        self.assertIn("status == HULK_XEX_BRIDGE_CAPTURE_DISABLED", HOOK_SOURCE)
        self.assertIn("status == HULK_XEX_BRIDGE_OK ? 1 : 0", HOOK_SOURCE)
        self.assertIn("gpu::NoRenderer();", HOOK_SOURCE)
        self.assertIn("case HULK_XEX_D3DDEVICE_END_VERTICES:", NATIVE_BRIDGE)
        self.assertIn("CapturePpcDrawWithContext(Kind::EndVertices,function,context,base)", NATIVE_BRIDGE)

    def test_original_guest_helper_completes_before_the_host_hook(self):
        self.assertIn("immediately after the original", HOOK_SOURCE)
        self.assertIn("EndVertices helper returns", HOOK_SOURCE)
        self.assertNotIn(0x8288D8F8, EXPECTED_HOOKS)

if __name__ == "__main__":
    unittest.main()
