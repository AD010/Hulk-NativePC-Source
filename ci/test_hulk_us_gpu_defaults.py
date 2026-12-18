#!/usr/bin/env python3
"""Gate USA region, baseline guest pacing and PC display defaults."""
from pathlib import Path
import re
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[1]

class TestHulkUsGpuDefaults(unittest.TestCase):
    def test_us_region_vsync_and_baseline_guest_pacing(self):
        config = tomllib.loads((ROOT / "native_port/incredible_hulk.toml").read_text(encoding="utf-8"))
        self.assertEqual(config["user_country"], 103)
        self.assertEqual(config["user_language"], 1)
        # Zero leaves the original game pacing intact; it is not a physics unlock.
        self.assertEqual(config["hulk_guest_swap_fps_cap"], 0)
        self.assertNotIn("gpu_guest_fps_limit", config)
        sdk_patch = (ROOT / "ci/patch_sdk_hulk_fps_probe.py").read_text()
        self.assertNotIn('REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap', sdk_patch)
        self.assertIn('rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap")', sdk_patch)
        # Only the native application owns the register call.
        app = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        self.assertEqual(app.count('REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap,'), 1)
        self.assertIs(config["hulk_native_pc_saves"], True)
        self.assertIs(config["vsync"], False)
        self.assertIs(config["vulkan_allow_present_mode_immediate"], True)
        self.assertIs(config["vulkan_allow_present_mode_mailbox"], True)
        self.assertIs(config["vulkan_allow_present_mode_fifo_relaxed"], False)
        self.assertEqual((config["window_width"], config["window_height"]), (0, 0))
        self.assertIs(config["hulk_eor_vulkan_replay"], True)
        self.assertIs(config["hulk_eor_exclusive_vulkan"], True)
        self.assertIs(config["hulk_eor_xdk_capture"], True)
        self.assertEqual(config["hulk_world_anisotropy"], 16)
        self.assertIs(config["hulk_world_full_mips"], True)
        self.assertIs(config["hulk_eor_spatial_aa"], False)
        capture = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn('REXCVAR_DEFINE_BOOL(hulk_eor_spatial_aa,false,', capture)
        self.assertIn('window->SetSpatialAa(requested);', capture)
        self.assertIn("RemoveRetiredDisplayOptions", (ROOT / "native_port/src/incredible_hulk_app.h").read_text())
        for key in config:
            self.assertFalse(key.startswith(("native_x_renderer", "bind_native_x_renderer_", "hulk_native_x_", "draw_resolution_scale_", "video_mode_")), key)
            self.assertNotIn(key, {"render_target_path_vulkan", "resolution_scale",
                                  "present_letterbox", "present_effect", "anisotropic_override"})
        startup = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        finalize = startup.split("OnFinalizePaths(", 1)[1].split("void OnPostLoadXexImage()", 1)[0]
        self.assertIn('SetFlagByName("hulk_eor_vulkan_replay","true")', finalize)
        self.assertIn('SetFlagByName("hulk_eor_exclusive_vulkan","true")', finalize)
        self.assertIn('SetFlagByName("native_x_renderer","false")', finalize)
        self.assertIn("independent Windows renderer policy rejected", finalize)
        auto_patch = (ROOT / "ci/patch_sdk_hulk_desktop_resolution.py").read_text()
        self.assertIn("SDL_GetCurrentDisplayMode", auto_patch)
        self.assertIn("HULK/DESKTOP-PIXELS", auto_patch)
        self.assertFalse(config.get("hulk_gpu_hook_probe", False))
        # Revert unbenchmarked 512 look-ahead; use D140's pinned 256
        # until a matched-case Vulkan benchmark proves a better window.
        # D140 records successful shader and PSO variants for subsequent
        # launches; do not rebuild this same game's pipelines every session.
        self.assertTrue(config["ignore_thread_affinities"])
        self.assertTrue(config["ignore_thread_priorities"])
        raw=(ROOT / "native_port/incredible_hulk.toml").read_text()
        # Descriptive TOML comments are valid; only commented-out settings
        # are forbidden because they look active but are silently ignored.
        commented_options = [row for row in raw.splitlines()
                             if re.match(r"^\s*#\s*[A-Za-z_][A-Za-z0-9_]*\s*=", row)]
        self.assertEqual(commented_options, [])
        self.assertEqual(config["hulk_bind_back"], "F")
        self.assertEqual(config["hulk_bind_secondary"], "MouseRight")
        self.assertNotIn("hulk_guest_thread_probe", config)
        thread_patch = (ROOT / "ci/patch_sdk_hulk_thread_probe.py").read_text()
        self.assertIn("HULK/CPU-THREAD-PROBE", thread_patch)
        self.assertIn("XSUCCEEDED(result)", thread_patch)
        self.assertIn('thread->SetAffinity(affinity);', thread_patch)
        self.assertIn("[HULK/PIPELINE-CACHE-203]", app)
        self.assertIn('rex::cvar::Query<bool>("native_x_renderer_pipeline_storage")', app)
        self.assertIn("!cache.empty()", app)
        self.assertLess(app.index("HULK/PIPELINE-CACHE-203"),
                        app.index('native_x_renderer::Initialize('))
        # 2x native geometry and valid Xbox mip chains are separate.
        # Xenos D44 AF override 4 is 8x on eligible samplers, never new
        # texture pixels. The lightweight mip audit is temporary for QA.
        # NativeX D140 computes its true raster size from the host
        # Vulkan swapchain for 16:9, 16:10, 4K and ultrawide outputs.
        # Guest output stays 1280x720 until game-owned projections are
        # explicitly reverse engineered; not emulator 720p upscaling.
        renderer = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        self.assertIn("[HULK/WIDESCREEN-GUARD]", renderer)
        self.assertIn("!candidate->profile.widens_cameras", renderer)
        self.assertIn('SetFlagByName("native_x_renderer_fill_screen", "false")', renderer)
        self.assertIn("[HULK/HOST-PIXELS]", renderer)
        self.assertLess(renderer.index("[HULK/HOST-PIXELS]"),
                        renderer.index("native_x_renderer::Initialize("))
        # User log203 proved that an older TOML or saved CVar can override
        # packaged scaling/AF/sharpness settings. Normalize unsupported
        # scaling names before NativeX reads its startup-only values.
        # #211 exposes stale older TOML 0.90 despite the F10 CAS UI max 0.50.
        # Runtime changes are bounded and validated before Vulkan starts.
        self.assertIn("HULK/QUALITY-211-CAS", app)
        self.assertIn('SetFlagByName(\n        "native_x_renderer_sharpness", replacement)', app)
        self.assertIn("std::isfinite(effective_sharpness)", app)
        self.assertLess(app.index("HULK/QUALITY-211-CAS"),
                        app.index("native_x_renderer::Initialize("))
        self.assertIn('requested_scaling != "bilinear"', app)
        self.assertIn('requested_scaling != "fsr"', app)
        self.assertIn('requested_scaling != "nis"', app)
        self.assertIn('rex::cvar::SetFlagByName("native_x_renderer_scaling", "bilinear")', app)
        self.assertIn("[HULK/QUALITY-203] effective scaling=", app)
        self.assertIn('rex::cvar::Query<int32_t>("native_x_renderer_upload_ahead")', app)
        self.assertLess(app.index("HULK/EFFECTIVE-QUALITY-203"),
                        app.index('native_x_renderer::Initialize('))
        fetch_patch = (ROOT / "ci/patch_native_x_hulk_draw_fetch_guard.py").read_text()
        self.assertIn("HULK/MIP-PROVENANCE", fetch_patch)
        self.assertIn("native_x_renderer_hulk_mip_probe", fetch_patch)
        import configparser
        scene_profile = configparser.ConfigParser(interpolation=None)
        scene_profile.read(ROOT / "native_port/dev/legacy_native_x/hulk_native_x_profile.ini")
        self.assertEqual(int(scene_profile["profile"]["scene_resolve_caller"], 0),
                         0x8263BF50)
        source = (ROOT / "native_port/dev/legacy_native_x/native_x_hulk_profile.cpp").read_text()
        self.assertIn("HULK/SCENE-RESOLVE-CALLER-6534", source)
        self.assertIn("v!=0x8263BF50u", source)
        self.assertEqual(config["hulk_city_lod_multiplier"], 5.0)
        self.assertEqual(config["hulk_original_fog_distance_multiplier"], 1)
        self.assertIs(config["hulk_original_havok_catchup"], False)
        self.assertNotIn("hulk_world_stream_trace", config)
        # Source verification and trace are developer-only: they execute
        # extra per-frame GPU/CPU observer work in the user's retail build.
        # Existing installations may retain a TOML enabling the D140 fast
        # path. Force full capture before Initialize computes g_lean.
        override = 'rex::cvar::SetFlagByName("native_x_renderer_lean_setters", "false")'
        self.assertIn(override, app)
        self.assertLess(app.index(override), app.index('native_x_renderer::Initialize('))
        # The D140 fast path must not survive a stale user TOML or failed
        # runtime override. A verified false value is a startup invariant.
        self.assertIn('if (rex::cvar::Query<bool>("native_x_renderer_lean_setters")) {', app)
        self.assertIn("Unsafe D140 lean setters remain enabled", app)
        self.assertIn("refusing native renderer initialization", app)
        self.assertIn("Full setter PM4 gap capture enforced (lean OFF)", app)
        self.assertLess(app.index("Unsafe D140 lean setters remain enabled"),
                        app.index('native_x_renderer::Initialize('))
        module = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        self.assertIn('if (verify_only && !native_x_renderer::Renders())', module)
        self.assertIn("[HULK/VERIFY] Xenos visible", module)
    def test_full_shader_bank_boot_authorizes_authenticated_scroll_projection(self):
        # The real private-bank regression proves the original 35507B65
        # shader/CTAB and 2560x1600 matrix adaptation. Guard the separate
        # application integration: ordinary retail startup must call that
        # *same* proof before publishing the loaded immutable shader bank.
        app = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        self.assertIn('#include "eor_live_projection.h"', app)
        body = app.split("void OnPostLoadXexImage() override {", 1)[1].split(
            "void OnCreateDialogs(", 1)[0]
        load = body.index("bank->Load(private_bank);")
        effects = body.index("eor_effects_ = std::move(effects);")
        reflection = body.index("eor_reflection_ = std::move(reflection);")
        call = body.index("aot::AuthorizeScrollProjection(")
        publish = body.index("eor_aot_ = std::move(bank);")
        self.assertEqual(body.count("aot::AuthorizeScrollProjection("), 1)
        self.assertLess(load, call)
        self.assertLess(effects, call)
        self.assertLess(reflection, call)
        self.assertLess(call, publish)
        self.assertIn("if (eor_effects_ && eor_reflection_)", body[reflection:publish])
        self.assertIn("source=initial_load", body[call:publish])
        self.assertIn("35507B65", body[call:publish])
        self.assertIn("AuthorizeScrollProjection(",
            (ROOT / "native_port/src/eor_live_projection.h").read_text())

    def test_win32_manifest_declares_native_os_and_dpi(self):
        import xml.etree.ElementTree as ET
        root=ET.parse(ROOT / "native_port/src/incredible_hulk.manifest").getroot()
        ns={"c":"urn:schemas-microsoft-com:compatibility.v1",
            "a":"urn:schemas-microsoft-com:asm.v3",
            "w":"http://schemas.microsoft.com/SMI/2016/WindowsSettings"}
        supported=root.find("c:compatibility/c:application/c:supportedOS", ns)
        self.assertIsNotNone(supported)
        self.assertEqual(supported.attrib["Id"], "{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}")
        settings=root.find("a:application/a:windowsSettings", ns)
        self.assertEqual(settings.find("w:longPathAware",ns).text,"true")
        self.assertIn("PerMonitorV2",settings.find("w:dpiAwareness",ns).text)
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("GetNativeSystemInfo(&system)",bridge)
        self.assertIn("GlobalMemoryStatusEx(&memory)",bridge)
        self.assertIn("host->Device()->GetAdapterInfo()",bridge)

    def test_asset_root_uses_pinned_usa_index_without_runtime_xex(self):
        source = (ROOT / "native_port/src/assets_locator.cpp").read_text(encoding="utf-8")
        self.assertNotIn("default.xex", source)
        self.assertNotIn("ContainsXex", source)
        self.assertNotIn("IsUsXex", source)
        self.assertIn("BCRYPT_SHA256_ALGORITHM", source)
        archive = (ROOT / "native_port/src/eor_archive.h").read_text()
        self.assertIn("ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d", archive)
        self.assertIn("hulk::eor::kUsaGlobalIndexSha256", source)
        self.assertIn("46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820", source)
        # Configured and automatically discovered roots must pass the
        # pinned USA INDEX.IND check AND the caller's complete-resource
        # predicate before audit/return. The picker applies the same predicate.
        import re
        # Both configured and preferred roots use the shared finish lambda.
        # Audit is deliberately centralized there so every accepted candidate
        # is logged after publication and before the single return path.
        self.assertEqual(source.count("if(acceptable(candidate))"), 2)
        self.assertIn("const auto finish=", source)
        finish = source.split("const auto finish=", 1)[1].split("\n  };", 1)[0]
        self.assertIn("AuditUsIndex(result,services);", finish)
        self.assertLess(finish.index("AuditUsIndex(result,services);"),
                        finish.index("return result;"))
        self.assertIn("finish(candidate,false)", source)
        self.assertIn("finish(candidate,true)", source)
        verifier = source.split("bool VerifyPinnedUsaIndex(", 1)[1].split("\n}", 1)[0]
        self.assertIn("MatchesSha256(index, kPinnedUsaIndexSha256)", verifier)
        contains = source.split("bool ContainsUsaIndex(", 1)[1].split("\n}", 1)[0]
        self.assertIn("layout::ContainsPinnedUsaIndex(folder,VerifyPinnedUsaIndex)", contains)
        self.assertIn("const auto acceptable=", source)
        self.assertIn("services.validate_data_root(folder)", source)
        self.assertIn("SelectUsaIndex(services.validate_data_root)", source)
        self.assertIn("The USA INDEX.IND is valid, but this folder does not contain the required original game resources", source)
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("comdlg32 bcrypt", cmake)

if __name__ == "__main__":
    unittest.main()
