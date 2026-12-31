#!/usr/bin/env python3
"""Keep original USA source-call IDs, EoR role types and real dispatch routes in sync."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[3]
ROLE_MAP = {
    "HULK_XEX_D3DDEVICE_DRAW_VERTICES": "DrawVertices",
    "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES": "DrawIndexedVertices",
    "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP": "DrawIndexedVerticesUP",
    "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP": "DrawVerticesUP",
    "HULK_XEX_D3DDEVICE_END_VERTICES": "EndVertices",
    "HULK_XEX_D3DDEVICE_SET_RENDER_TARGET": "SetRenderTarget",
    "HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE": "SetDepthStencilSurface",
    "HULK_XEX_D3DDEVICE_CLEAR_F": "ClearF",
    "HULK_XEX_D3DDEVICE_RESOLVE": "Resolve",
    "HULK_XEX_D3DDEVICE_BEGIN_TILING": "BeginTiling",
    "HULK_XEX_D3DDEVICE_END_TILING": "EndTiling",
    "HULK_XEX_D3DDEVICE_SWAP": "Present",
}


class EorSourceCallRoleMapTests(unittest.TestCase):
    def test_every_guest_address_maps_to_a_real_enum_value(self):
        api = (ROOT / "native_port/src/xex_guest_runtime_api.h").read_text(encoding="utf-8")
        startup_header = (ROOT / "native_port/src/eor_native_startup.h").read_text(encoding="utf-8")
        host = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        enum_body = re.search(r"enum class OriginalSourceCall\s*:\s*uint8_t\s*\{(.*?)\};", startup_header, re.S)
        self.assertIsNotNone(enum_body, "OriginalSourceCall enum disappeared")
        enum_members = [x.strip() for x in enum_body.group(1).split(",") if x.strip()]
        enum_values = set(enum_members)
        # Preserve the original bridge role numeric ABI; additions append.
        self.assertEqual(
            enum_members[:14],
            [
                "None", "DrawVertices", "DrawIndexedVertices", "DrawVerticesUP",
                "EndVertices", "SetRenderTarget", "SetDepthStencilSurface",
                "ClearF", "Resolve", "BeginTiling", "EndTiling", "Present",
                "KickSegment", "NewSegment",
            ],
        )
        self.assertEqual(enum_members[14:], ["DrawIndexedVerticesUP"])
        body = re.search(r"OriginalSourceCall CompiledSourceCall\(uint32_t guest\) noexcept\s*\{(.*?)\n\}", host, re.S)
        self.assertIsNotNone(body, "CompiledSourceCall mapping disappeared")
        for macro, role in ROLE_MAP.items():
            self.assertRegex(api, rf"#define\s+{macro}\s+UINT32_C\(0x[0-9A-Fa-f]+\)")
            self.assertIn(role, enum_values, f"{role} missing from OriginalSourceCall")
            self.assertRegex(body.group(1), rf"case\s+{macro}\s*:\s*return\s+OriginalSourceCall::{role}\s*;")

    def test_startup_requires_the_same_exact_guest_address_set(self):
        source = (ROOT / "native_port/src/eor_win32_startup.cpp").read_text(encoding="utf-8")
        for macro in ROLE_MAP:
            self.assertIn(f"CompiledSourceCall({macro})", source)

    def test_up_draws_capture_live_shader_state_but_remain_fail_closed(self):
        capture = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        validation = (ROOT / "native_port/src/eor_xdk_draw_capture.cpp").read_text(encoding="utf-8")
        self.assertIn(
            "kind==Kind::DrawVerticesUP || kind==Kind::DrawIndexedVerticesUP",
            capture,
        )
        # Capturing live state is provenance only. UP buffer ownership and
        # direct caller ABI must still be proven before Vulkan admission.
        self.assertIn(
            "original.kind==Kind::DrawVerticesUP ||\n          original.kind==Kind::DrawIndexedVerticesUP",
            validation,
        )
        guard_start = validation.index("// Validate the verified USA 6534 function")
        guard_end = validation.index("} else if(event.function", guard_start)
        up_guard = validation[guard_start:guard_end]
        self.assertRegex(
            up_guard,
            r"original\\.kind==Kind::DrawVerticesUP\\s*\\|\\|\\s*"
            r"original\\.kind==Kind::DrawIndexedVerticesUP\\)\\)\\s*return false;",
        )

    def test_usa_up_draw_has_the_real_sdk_dispatch_and_capture_routes(self):
        patcher = (ROOT / "native_port/recompiler/tools/patch_sdk_6534.py").read_text(encoding="utf-8")
        capture = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        self.assertIn("DRAW_UP_EOR_NEW", patcher)
        self.assertIn("HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP", patcher)
        self.assertIn("CapturePpcDrawWithContext(Kind::DrawIndexedVerticesUP,function,context,base)", capture)
        self.assertIn("case OriginalSourceCall::DrawIndexedVerticesUP:", capture)


if __name__ == "__main__":
    unittest.main(verbosity=2)
