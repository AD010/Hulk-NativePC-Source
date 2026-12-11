import sys
import unittest
from pathlib import Path

from patch_sdk_6534 import (
    patch,

    EOR_DISPATCH_PAIRS,
    EOR_DISPATCH_ENTRY_PREVIOUS,
    STATE_SETTER_HOOKS_OLD,
    STATE_SETTER_HOOKS_NEW,
    patch_eor_dispatch,
    unpatch_eor_dispatch,
)

SDK_ROOT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else None


class EorHleDispatchTests(unittest.TestCase):
    def test_exact_usa_hle_handlers_are_dispatched(self):
        source = "\n\n".join(before for before, _ in EOR_DISPATCH_PAIRS)
        patched = patch_eor_dispatch(source)
        for before, after in EOR_DISPATCH_PAIRS:
            self.assertEqual(patched.count(after), 1)
            self.assertEqual(patched.count(before), 0)
        self.assertEqual(patch_eor_dispatch(patched), patched)

    def test_dispatch_normalization_is_idempotent_and_accepts_old_entry_patch(self):
        source = "\n\n".join(before for before, _ in EOR_DISPATCH_PAIRS)
        patched = patch_eor_dispatch(source)
        self.assertEqual(unpatch_eor_dispatch(patched), source)
        legacy = "\n\n".join(after for _, after in EOR_DISPATCH_ENTRY_PREVIOUS)
        legacy_base = "\n\n".join(before for before, _ in EOR_DISPATCH_ENTRY_PREVIOUS)
        self.assertEqual(unpatch_eor_dispatch(legacy), legacy_base)
        self.assertEqual(patch_eor_dispatch(unpatch_eor_dispatch(patched)), patched)

    def test_unrecognized_or_duplicate_hle_source_is_rejected(self):
        source = "\n\n".join(before for before, _ in EOR_DISPATCH_PAIRS)
        missing = source.replace(EOR_DISPATCH_PAIRS[0][0], "", 1)
        with self.assertRaises(ValueError):
            patch_eor_dispatch(missing)
        duplicate = source + "\n" + EOR_DISPATCH_PAIRS[0][0]
        with self.assertRaises(ValueError):
            patch_eor_dispatch(duplicate)

    def test_routes_fail_closed_after_an_active_bridge_error(self):
        for _, after in EOR_DISPATCH_PAIRS:
            self.assertIn("HULK_XEX_BRIDGE_OK", after)
            self.assertIn("HULK_XEX_BRIDGE_CAPTURE_DISABLED", after)
            self.assertIn("HULK_XEX_BRIDGE_UNHANDLED", after)
            self.assertIn("gpu::NoRenderer()", after)
            self.assertIn("mem::Base()", after)

    def test_gpu_dispatch_does_not_bypass_guest_argument_validation(self):
        by_id = {next(token for token in ("DRAW_VERTICES_UP", "DRAW_INDEXED_VERTICES", "DRAW_VERTICES", "CLEAR_F", "RESOLVE") if token in after): after
                 for _, after in EOR_DISPATCH_PAIRS}
        self.assertLess(by_id["DRAW_INDEXED_VERTICES"].index("HulkShaderRange(begin"),
                        by_id["DRAW_INDEXED_VERTICES"].index("DispatchSourceCall("))
        self.assertLess(by_id["DRAW_VERTICES_UP"].index("ValidVertexRange"),
                        by_id["DRAW_VERTICES_UP"].index("DispatchSourceCall("))
        self.assertLess(by_id["CLEAR_F"].index("ReadRect"),
                        by_id["CLEAR_F"].index("DispatchSourceCall("))
        self.assertLess(by_id["RESOLVE"].index("c.stencil"),
                        by_id["RESOLVE"].index("DispatchSourceCall("))

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("CMake SDK argument not provided")
        source_path = SDK_ROOT / "runtime" / "xdk" / "d3d9.cpp"
        source = source_path.read_text(encoding="utf-8")
        self.assertEqual(patch(source), source)
        for _, handler in EOR_DISPATCH_PAIRS:
            self.assertEqual(source.count(handler), 1)
        self.assertEqual(source.count(STATE_SETTER_HOOKS_NEW), 1)
        self.assertEqual(source.count(STATE_SETTER_HOOKS_OLD), 0)

    def test_routes_use_only_supported_source_call_ids(self):
        expected = (
            "HULK_XEX_D3DDEVICE_DRAW_VERTICES",
            "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES",
            "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP",
            "HULK_XEX_D3DDEVICE_CLEAR_F",
            "HULK_XEX_D3DDEVICE_RESOLVE",
        )
        actual = tuple(after.split("DispatchSourceCall(", 1)[1].split(",", 1)[0].strip()
                       for _, after in EOR_DISPATCH_PAIRS)
        self.assertEqual(actual, expected)


    def test_render_target_setters_keep_original_cpu_state_execution(self):
        from patch_sdk_6534 import STATE_SETTER_HOOKS_OLD, STATE_SETTER_HOOKS_NEW

        self.assertIn(STATE_SETTER_HOOKS_OLD, STATE_SETTER_HOOKS_NEW)
        for name, call_id in (
            ("D3DDevice_SetRenderTarget", "HULK_XEX_D3DDEVICE_SET_RENDER_TARGET"),
            ("D3DDevice_SetDepthStencilSurface", "HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE"),
        ):
            start = STATE_SETTER_HOOKS_NEW.index(f"#ifdef SUB_{name}")
            end = STATE_SETTER_HOOKS_NEW.index("#endif", start)
            wrapper = STATE_SETTER_HOOKS_NEW[start:end]
            self.assertIn(f"PPC_EXTERN_FUNC(GUEST_ORIG({name}));", wrapper)
            self.assertIn(f"PPC_FUNC(GUEST({name}))", wrapper)
            self.assertIn("PPCContext original = ctx;", wrapper)
            original_call = wrapper.index(f"GUEST_ORIG({name})(ctx, base);")
            dispatch_call = wrapper.index(f"{call_id}, original, base")
            self.assertLess(wrapper.index("PPCContext original = ctx;"), original_call)
            self.assertLess(original_call, dispatch_call)
            self.assertIn("HULK_XEX_BRIDGE_CAPTURE_DISABLED", wrapper)
            self.assertIn("gpu::NoRenderer();", wrapper)
            self.assertNotIn("ctx = original", wrapper)
            self.assertNotIn("ctx.r[3] =", wrapper)

if __name__ == "__main__":
    unittest.main()
