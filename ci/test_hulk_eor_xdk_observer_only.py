#!/usr/bin/env python3
"""Observer-only must never accidentally initialize a second Vulkan renderer."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
class TestEorObserverOnly(unittest.TestCase):
    def test_independent_xenos_observer_without_gpu_takeover(self):
        renderer=(ROOT/"native_port/src/native_x_renderer_hulk.cpp").read_text()
        hooks=(ROOT/"native_port/tools/gen_native_x_hooks.py").read_text()
        conf=(ROOT/"native_port/incredible_hulk.toml").read_text()
        # The observer is now a legacy diagnostic route, not the retail
        # default. Independent Windows EoR must capture the real Draws.
        self.assertIn('hulk_eor_xdk_capture = true',conf)
        self.assertIn('hulk_eor_vulkan_replay = true',conf)
        self.assertIn('hulk_eor_exclusive_vulkan = true',conf)
        self.assertNotIn('native_x_renderer =',conf)
        self.assertIn('hulk::eor::xdk::HasVerifiedSourceShaderPack() ||',renderer)
        self.assertIn('rex::cvar::SetFlagByName("hulk_eor_vulkan_replay","false")',renderer)
        self.assertLess(renderer.index('if(!available)'),renderer.index('if(direct_eor_requested && !native_requested)'))
        self.assertIn('const bool eor_observer_only =',renderer)
        self.assertIn('rex::cvar::Query<bool>("hulk_eor_xdk_capture")',renderer)
        self.assertIn('if (eor_observer_only) {',renderer)
        observer=renderer.split('if (eor_observer_only) {',1)[1].split('  std::error_code error;',1)[0]
        self.assertIn('nx::Install(g_profile.get());',observer)
        self.assertIn('return false;',observer)
        self.assertNotIn('native_x_renderer::Initialize',observer)
        self.assertNotIn('native_x_renderer::Renders()',observer)
        self.assertLess(renderer.index('if (eor_observer_only) {'),
                        renderer.index('native_x_renderer::Initialize('))
        self.assertIn('CapturePpcDraw',hooks)
        self.assertIn('CapturePpcCommand',hooks)
        self.assertIn('CommandKind::Present',hooks)
        self.assertIn('::hulk::eor::xdk::EndPpcHook(type); return;',hooks)
        self.assertIn('__imp__sub_##addr(ctx,base);',hooks)
    def test_independent_release_preserves_real_xdk_call_through(self):
        direct=(ROOT/"native_port/src/eor_win32_startup.cpp").read_text()
        legacy=(ROOT/"native_port/src/native_x_renderer_hulk.cpp").read_text()
        cmake=(ROOT/"native_port/CMakeLists.txt").read_text()
        hooks=(ROOT/"native_port/tools/gen_native_x_hooks.py").read_text()
        app=(ROOT/"native_port/src/incredible_hulk_app.h").read_text()
        # The independent startup now has its own translation unit. Require
        # both the build routing and compile-time exclusion of legacy code,
        # instead of searching a retired conditional inside the legacy TU.
        adapter=(ROOT/"native_port/src/main.cpp").read_text()
        self.assertIn("#if defined(_WIN32) && defined(HULK_EOR_ONLY)",adapter)
        self.assertIn("#if !defined(HULK_EOR_ONLY)",direct)
        self.assertIn("bool EorInitialize(",adapter)
        self.assertIn("bool StartNativeEorHost(",direct)
        self.assertIn("return StartNativeEorHost(std::move(services),cache,source_root);",adapter)
        self.assertIn("hulk::EorInitialize(",app)
        self.assertIn("#error Legacy compatibility startup",legacy)
        self.assertNotIn("bool EorInitialize(",legacy)
        self.assertIn("target_sources(incredible_hulk PRIVATE src/eor_win32_startup.cpp)",cmake)
        self.assertIn("target_sources(incredible_hulk PRIVATE src/native_x_hulk_profile.cpp src/native_x_renderer_hulk.cpp)",cmake)
        self.assertIn("graphics->provider()",adapter)
        self.assertIn("graphics->has_presentation() || graphics->presenter()",adapter)
        self.assertIn("[graphics]{return graphics->SetHostRendering(false);}",adapter)
        self.assertIn('[]{rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");}',adapter)
        self.assertIn("services.enable_capture();",direct)
        self.assertIn("if(!CaptureEnabled())",direct)
        self.assertIn("if(!services.relinquish_previous_graphics())",direct)
        self.assertLess(direct.index("services.enable_capture();"),direct.index("if(!CaptureEnabled())"))
        self.assertLess(direct.index("if(!services.relinquish_previous_graphics())"),
                        direct.index("host->Create(hwnd)"))
        self.assertLess(direct.index("host->Create(hwnd)"),direct.index("StartExclusiveEorFrames("))
        self.assertNotIn("native_x_renderer::Initialize",adapter)
        self.assertNotIn("native_x_renderer::Initialize",direct)
        self.assertNotIn("nx::Install",direct)
        self.assertIn('SetFlagByName("hulk_eor_exclusive_vulkan","true")',app)
        wrapper=hooks.split("#if defined(HULK_EOR_ONLY)",1)[1].split("#else",1)[0]
        capture=wrapper.index("CaptureOriginalSourceCall(role")
        original=wrapper.index("__imp__sub_##addr(ctx,base);")
        present=wrapper.index("FinishOriginalPresent();")
        self.assertLess(capture,original)
        self.assertLess(original,present)
        self.assertEqual(wrapper.count("__imp__sub_##addr(ctx,base);"),1)
        self.assertNotIn("native_x_renderer::detail",wrapper)

    def test_live_replay_refuses_unowned_frame_before_mailbox_take(self):
        source=(ROOT/"native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        replay=source.split("bool ReplayNextVerifiedPpcFrame(",1)[1].split(
            "void CapturePpcDraw(",1)[0]
        preflight=replay.split("std::shared_ptr<const Frame> preview;",1)[0]
        self.assertIn("!CaptureEnabled()",preflight)
        self.assertIn("!REXCVAR_GET(hulk_eor_vulkan_replay)",preflight)
        self.assertLess(preflight.index("!REXCVAR_GET(hulk_eor_vulkan_replay)"),
                        replay.index("std::shared_ptr<const Frame> preview;"))
        self.assertIn("REXCVAR_DEFINE_BOOL(hulk_eor_vulkan_replay, false",source)
        self.assertIn("!output.direct_engine_path_ready",preflight)
        self.assertIn("native::HasFullNativeCompositePixels(",preflight)
        self.assertIn("witnesses.empty()",preflight)
        self.assertIn("residents.empty()",preflight)
        self.assertIn("reflection.size()!=shaders.expected()",preflight)
        self.assertIn("delivered->overwritten_since_take",replay)
        self.assertIn("ValidateOriginalCommandTimeline(*preview)",replay)
        self.assertIn("gpu.CanReplayOriginalXdkTimeline(*preview)",replay)
        # A stale epoch is discarded by sequence before eligibility. Only
        # the successful take after preflight may authorize submission.
        handoff=replay.rindex("g_frames_for_native.TakeIfSequence(sequence)")
        eligibility=replay.index("gpu.CanReplayOriginalXdkTimeline(*preview)")
        self.assertLess(eligibility,handoff)
        self.assertLess(replay.index("preview.reset();",eligibility),handoff)
        self.assertLess(handoff,replay.index("native::ReplayDeliveredResourceScene("))
        discard=replay.index("g_frames_for_native.DiscardIfSequence(sequence)")
        self.assertLess(replay.index("preview.reset();", replay.index("if(missed)")),discard)
        self.assertLess(discard,eligibility)
        self.assertIn("catch (...)",replay)
        self.assertNotIn("native_x_renderer::Initialize(",replay)
        self.assertNotIn("device_->Present(",replay)
if __name__ == "__main__":
    unittest.main()
