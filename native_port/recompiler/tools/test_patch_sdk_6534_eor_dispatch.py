import re
import sys
import unittest
from pathlib import Path

from patch_sdk_6534 import (
    patch,
    blob_hash,
    BLOB,
    SDK_REV,

    EOR_DISPATCH_PAIRS,
    EOR_DISPATCH_ENTRY_PREVIOUS,
    STATE_SETTER_HOOKS_OLD,
    STATE_SETTER_HOOKS_NEW,
    PENDING_DISCARD_OLD,
    PENDING_DISCARD_NEW,
    PENDING_EXPORT_OLD,
    PENDING_EXPORT_NEW,
    SWAP_OLD,
    SWAP_NEW,
    BOUND_INDEX_OLD,
    BOUND_INDEX_NEW,
    BEGIN_UP_OLD,
    BEGIN_UP_NEW,
    WAIT_OLD,
    WAIT_NEW,
    SHADER_KNOWN_OLD,
    SHADER_KNOWN_NEW,
    SHADER_CACHE_OLD,
    SHADER_CACHE_NEW,
    patch_eor_dispatch,
    unpatch_eor_dispatch,
)

SDK_ROOT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else None


class EorHleDispatchTests(unittest.TestCase):
    def test_d3d9_patch_hash_is_pinned_to_the_same_sdk_revision_as_cmake(self):
        cmake = Path(__file__).resolve().parent.parent / "CMakeLists.txt"
        source = cmake.read_text(encoding="utf-8")
        match = re.search(r"set\(HULK_XEX_SDK_REV ([0-9a-f]{40})\)", source)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), SDK_REV)
        self.assertEqual(
            BLOB,
            "bd5c68091c64fcd62b005dacad9e2a2c93b4e137",
        )

    def test_blob_hash_matches_git_blob_object_hash(self):
        self.assertEqual(
            blob_hash(""),
            "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391",
        )
        self.assertEqual(
            blob_hash("abc"),
            "f2ba8f84ab5c1bce84a7b441cb1959cfc7093b7f",
        )
        self.assertRegex(BLOB, r"^[0-9a-f]{40}$")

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

    def test_unpatch_strips_only_guard_after_independent_body_edits(self):
        source = "\n\n".join(after for _, after in EOR_DISPATCH_PAIRS)
        marker = "    Draw(a[0], d, a[3], *bytes, a[4]);\n"
        self.assertEqual(source.count(marker), 1)
        edited = source.replace(
            marker,
            "    // Independent USA bounds validation retained.\n" + marker,
            1,
        )
        normalized = unpatch_eor_dispatch(edited)
        self.assertIn("// Independent USA bounds validation retained.", normalized)
        for _, handler in EOR_DISPATCH_PAIRS:
            self.assertEqual(normalized.count(handler), 0)
        self.assertNotIn("DispatchSourceCall(", normalized)
        self.assertIn("Draw(a[0], d, a[3], *bytes, a[4]);", normalized)

    def test_unrecognized_or_duplicate_hle_source_is_rejected(self):
        source = "\n\n".join(before for before, _ in EOR_DISPATCH_PAIRS)
        missing = source.replace(EOR_DISPATCH_PAIRS[0][0], "", 1)
        with self.assertRaises(ValueError):
            patch_eor_dispatch(missing)
        duplicate = source + "\n" + EOR_DISPATCH_PAIRS[0][0]
        with self.assertRaises(ValueError):
            patch_eor_dispatch(duplicate)

    def test_routes_fail_closed_without_an_sdk_renderer_fallback(self):
        for _, after in EOR_DISPATCH_PAIRS:
            self.assertIn("HULK_XEX_BRIDGE_OK", after)
            self.assertIn("NativeEorCaptureRequired();", after)
            self.assertNotIn("HULK_XEX_BRIDGE_CAPTURE_DISABLED", after)
            self.assertNotIn("HULK_XEX_BRIDGE_UNHANDLED", after)
            self.assertNotIn("gpu::NoRenderer()", after)
            self.assertIn("mem::Base()", after)

    def test_gpu_dispatch_does_not_bypass_guest_argument_validation(self):
        by_id = {next(token for token in ("DRAW_INDEXED_VERTICES_UP", "DRAW_VERTICES_UP", "DRAW_INDEXED_VERTICES", "DRAW_VERTICES", "CLEAR_F", "RESOLVE") if token in after): after
                 for _, after in EOR_DISPATCH_PAIRS}
        self.assertLess(by_id["DRAW_INDEXED_VERTICES"].index("HulkShaderRange(begin"),
                        by_id["DRAW_INDEXED_VERTICES"].index("DispatchSourceCall("))
        self.assertLess(by_id["DRAW_VERTICES_UP"].index("ValidVertexRange"),
                        by_id["DRAW_VERTICES_UP"].index("DispatchSourceCall("))
        self.assertLess(by_id["DRAW_INDEXED_VERTICES_UP"].index("PlanIndexedUp"),
                        by_id["DRAW_INDEXED_VERTICES_UP"].index("DispatchSourceCall("))
        self.assertLess(by_id["DRAW_INDEXED_VERTICES_UP"].index("ReadEngineIndex"),
                        by_id["DRAW_INDEXED_VERTICES_UP"].index("DispatchSourceCall("))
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
        # Original marker comments are deliberately retained inside their
        # replacements so patch_sdk_6534 can normalize the patched SDK.
        self.assertEqual(source.count(STATE_SETTER_HOOKS_OLD), 1)
        self.assertEqual(source.count(PENDING_DISCARD_NEW), 1)
        self.assertEqual(source.count(PENDING_DISCARD_OLD), 1)
        self.assertEqual(source.count(PENDING_EXPORT_NEW), 1)
        self.assertEqual(source.count(PENDING_EXPORT_OLD), 1)
        self.assertEqual(source.count(SWAP_NEW), 1)
        self.assertEqual(source.count(SWAP_OLD), 0)
        # Bound indexed Draw is intentionally replaced by its EoR-dispatch
        # wrapper and is checked above through EOR_DISPATCH_PAIRS.
        for handler in (BEGIN_UP_NEW, WAIT_NEW, SHADER_KNOWN_NEW, SHADER_CACHE_NEW):
            self.assertEqual(source.count(handler), 1)

    def test_current_pinned_d3d9_rebase_preserves_sdk_contracts(self):
        # OLD templates must match the SHA-pinned upstream SDK source.
        # Native-safe replacements remain in the corresponding NEW templates.
        self.assertIn("uint32_t ib = R32(a[0] + kDevIndices);", BOUND_INDEX_OLD)
        self.assertNotIn("IndexedArgs(a, d)", BOUND_INDEX_OLD)
        self.assertIn("DecodeEngineIndexAllocation", BOUND_INDEX_NEW)
        self.assertIn("EngineIndexRangeFits", BOUND_INDEX_NEW)

        self.assertIn("if (!Snapshot(dev, d, room, bytes, stride, p.draw)) return 0;", BEGIN_UP_OLD)
        self.assertNotIn("gpu::g_calls", BEGIN_UP_OLD)
        self.assertNotIn("gpu::g_calls", BEGIN_UP_NEW)
        self.assertNotIn("NoteLeftOut", BEGIN_UP_NEW)
        self.assertIn("if (!Snapshot(dev, d, room, plan->vertex_bytes, a[6], p.draw)) return 0;", BEGIN_UP_NEW)

        self.assertIn("g_backend->PassSignals()", WAIT_OLD)
        self.assertIn("HulkWatchdogRange", WAIT_NEW)

        self.assertIn("R32(object + (vertex ? kVsCode : kPsCode))", SHADER_KNOWN_OLD)
        self.assertIn("it->second.code == R32(uint32_t(field))", SHADER_KNOWN_NEW)
        self.assertIn("it->second.code == code", SHADER_CACHE_OLD)
        self.assertNotIn("SameObject(it->second, object, vertex)", SHADER_CACHE_OLD)
        self.assertNotIn("SameObject", SHADER_CACHE_NEW)
        self.assertNotIn("BoundShader", SHADER_CACHE_NEW)
        self.assertNotIn("e.bound", SHADER_CACHE_NEW)
        self.assertIn("it->second.code == code", SHADER_CACHE_NEW)
        self.assertIn("HulkShaderRange(field, 4)", SHADER_KNOWN_NEW)

        self.assertIn("Backend()->Present(front)", SWAP_OLD)
        self.assertIn("GUEST_ORIG(D3DDevice_Swap)(ctx, base);", SWAP_NEW)
        self.assertIn("HulkXexConsumePendingVerticesV1", SWAP_NEW)
        self.assertNotIn("Backend()->Present(front)", SWAP_NEW)
        # The pinned upstream SDK has no SwapCallback or TitleRate symbols.
        # Vblank callbacks belong to QueueVblank in D3D_InterruptHandler;
        # swap pacing must use the SDK's parameterless app::Pace().
        self.assertIn("app::Pace();", SWAP_NEW)
        self.assertNotIn("SwapCallback(", SWAP_NEW)
        self.assertNotIn("TitleRate(", SWAP_NEW)
    def test_routes_use_only_supported_source_call_ids(self):
        expected = (
            "HULK_XEX_D3DDEVICE_DRAW_VERTICES",
            "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES",
            "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP",
            "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP",
            "HULK_XEX_D3DDEVICE_CLEAR_F",
            "HULK_XEX_D3DDEVICE_RESOLVE",
        )
        actual = tuple(after.split("DispatchSourceCall(", 1)[1].split(",", 1)[0].strip()
                       for _, after in EOR_DISPATCH_PAIRS)
        self.assertEqual(actual, expected)


    def test_endvertices_pending_allocation_has_one_renderer_owner(self):
        self.assertIn("g_pending.erase(it);", PENDING_DISCARD_NEW)
        self.assertIn("g_pending_count.store(g_pending.size(), std::memory_order_release);", PENDING_DISCARD_NEW)
        self.assertIn("const bool completed = VerticesEnded(dev);", PENDING_DISCARD_NEW)
        self.assertIn("const bool recording = it->second.buffer != 0;", PENDING_DISCARD_NEW)
        self.assertIn("captured_by_eor ?\n            HULK_XEX_BRIDGE_OK : HULK_XEX_BRIDGE_UNHANDLED", PENDING_DISCARD_NEW)
        self.assertIn("d3d::DiscardCompletedPendingVertices(dev, captured_by_eor != 0)", PENDING_EXPORT_NEW)
        self.assertIn("extern \"C\" int32_t HulkXexConsumePendingVerticesV1", PENDING_EXPORT_NEW)

    def test_direct_swap_preserves_original_guest_body_and_has_one_presenter(self):
        guest_body = SWAP_NEW.index("GUEST_ORIG(D3DDevice_Swap)(ctx, base);")
        pending_guard = SWAP_NEW.index("HulkXexConsumePendingVerticesV1(dev, 0)")
        present_dispatch = SWAP_NEW.index("HULK_XEX_D3DDEVICE_SWAP, original, base")
        self.assertLess(guest_body, pending_guard)
        self.assertLess(pending_guard, present_dispatch)
        direct = SWAP_NEW[SWAP_NEW.index("PPCContext original = ctx;"):]
        self.assertNotIn("Backend()->Present(front)", SWAP_NEW)
        self.assertNotIn("Backend()->", SWAP_NEW)
        self.assertIn("g_host_services.Enabled()", SWAP_NEW)
        self.assertIn("NativeEorCaptureRequired();", SWAP_NEW[:SWAP_NEW.index("PPCContext original = ctx;")])
        self.assertEqual(SWAP_NEW.count("GUEST_ORIG(D3DDevice_Swap)(ctx, base);"), 1)

    def test_sdk_backend_is_unavailable_and_cannot_construct_threaded_renderer(self):
        from patch_sdk_6534 import BACKEND_NEW
        self.assertIn("NativeEorCaptureRequired();", BACKEND_NEW)
        self.assertNotIn("gpu::Threaded(", BACKEND_NEW)
        self.assertNotIn("gpu::NoRenderer(", BACKEND_NEW)
        self.assertNotIn("Backend()->Present(", SWAP_NEW)

    def test_xenos_shader_translation_and_metadata_are_cpu_only(self):
        from patch_sdk_6534 import SHADER_METADATA_NEW, SNAPSHOT_BACKEND_NEW
        self.assertIn("gpu::NewShader(", SHADER_METADATA_NEW)
        self.assertIn("std::string hlsl;\n    e.shader = gpu::NewShader(", SHADER_METADATA_NEW)
        self.assertIn("gpu::ShaderStage::Pixel,\n                              code.data()", SHADER_METADATA_NEW)
        self.assertNotIn(r"std::string hlsl;\n", SHADER_METADATA_NEW)
        self.assertNotIn(r"gpu::ShaderStage::Pixel,\n", SHADER_METADATA_NEW)
        self.assertNotIn("Backend()->CreateShader(", SHADER_METADATA_NEW)
        self.assertNotIn("const gpu::ShaderInfo& info = vs.shader->info;", SHADER_METADATA_NEW)
        self.assertNotIn("Backend()", SNAPSHOT_BACKEND_NEW)
        self.assertIn("const gpu::ShaderInfo& vs_info = r.state.vs->info;", SNAPSHOT_BACKEND_NEW)
        self.assertIn("const gpu::ShaderInfo& ps_info = r.state.ps->info;", SNAPSHOT_BACKEND_NEW)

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
            self.assertIn("NativeEorCaptureRequired();", wrapper)
            self.assertNotIn("HULK_XEX_BRIDGE_CAPTURE_DISABLED", wrapper)
            self.assertNotIn("gpu::NoRenderer();", wrapper)
            self.assertNotIn("ctx = original", wrapper)
            self.assertNotIn("ctx.r[3] =", wrapper)

if __name__ == "__main__":
    unittest.main()
