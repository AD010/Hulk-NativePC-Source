#!/usr/bin/env python3
"""Regression: handle F10 Win32 system-key and log observer hotkey."""
from pathlib import Path
import unittest
R = Path(__file__).resolve().parents[1]

class TestWin32Menu(unittest.TestCase):
    def test_f10_system_key_reaches_pc_menu(self):
        win=(R/"native_port/src/launcher/game_window.cpp").read_text()
        self.assertIn("msg == WM_SYSKEYDOWN", win)
        self.assertIn("msg == WM_KEYDOWN", win)
        self.assertIn("msg == WM_SYSKEYUP", win)
        self.assertIn("wp == VK_F10", win)
        self.assertIn("[HULK/PCMENU] shortcut={} message={} open={}",win)
        self.assertIn("PcMenuToggle();",win)
        self.assertIn("NativeInputReleaseCapture();",win)
        self.assertIn("wp == VK_F11",win)
        self.assertIn("wp == VK_ESCAPE",win)
        self.assertIn("if (close_with_escape) NativeInputConsumeEscape(true);",win)
        self.assertIn("NativeInputEscapeConsumed()",win)
        self.assertIn("msg == WM_KEYDOWN && wp == VK_ESCAPE",win)
        self.assertIn("!(lp & (1L << 29))",win)
        inputcode=(R/"native_port/src/launcher/native_input_win.cpp").read_text()
        guard=inputcode.split("bool NativeInputUsesEscape() {",1)[1]
        guard=guard.split("\nnamespace {",1)[0]
        for name in ("hulk_bind_forward", "hulk_bind_backward", "hulk_bind_left", "hulk_bind_right", "hulk_bind_menu_up", "hulk_bind_menu_down", "hulk_bind_menu_left",
                     "hulk_bind_menu_right", "hulk_bind_confirm", "hulk_bind_back", "hulk_bind_primary", "hulk_bind_secondary", "hulk_bind_alt_back", "hulk_bind_lb",
                     "hulk_bind_rb", "hulk_bind_lt", "hulk_bind_rt", "hulk_bind_start", "hulk_bind_select", "hulk_bind_rstick_click", "hulk_bind_walk"):
            self.assertIn("REXCVAR_GET("+name+")",guard)
        self.assertIn("options::AnyBindingKey(names, options::IsEscapeKey)",guard)
        # The original Start fallback is now a pulse, not a held level.
        self.assertIn("const bool allow_pause=!g_host_escape.load() && !Down(VK_MENU) &&",inputcode)
        self.assertIn("!Down(VK_CONTROL) && !NativeInputUsesEscape();",inputcode)
        self.assertIn("if (PollFallbackPause(allow_pause,queued_pause))",inputcode)
        self.assertIn("return g_escape_pause.PollMessages(allowed,queued);", inputcode)
        self.assertIn("const bool queued_pause=snapshot.pause;", inputcode)
        self.assertIn("!g_host_escape && !Down(VK_MENU) && Down(VK_ESCAPE)",inputcode)
        launcher=(R/"native_port/src/launcher/return_to_launcher.cpp").read_text()
        self.assertIn("key.Seconds(!NativeInputEnabled() && EscHeld())",launcher)
        self.assertIn("F10: PC settings", (R/"native_port/dev/legacy_native_x/pc_menu.cpp").read_text())
        ui=(R/"native_port/dev/legacy_native_x/pc_menu.cpp").read_text()
        self.assertIn("visible.exchange(open",ui)
        self.assertIn("RequestPaint();",ui)
        self.assertIn("if (old && !open) GameWindowMenuClosed();", ui)
        self.assertIn("void GameWindowMenuClosed()", win)
        self.assertIn("g_restore_after_focus", win)
        self.assertIn("g_restore_after_menu", win)
        self.assertIn("msg == WM_ACTIVATEAPP", win)
        self.assertIn("received >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE)", win)
        self.assertIn("GetForegroundWindow() == hwnd", win)
        self.assertIn('ImGui::Button("Exit to Windows"',ui)
        app=(R/"native_port/src/incredible_hulk_app.h").read_text()
        self.assertIn("PC settings registered on F10",app)
        self.assertIn("window()->RequestClose();",app)
    def test_independent_input_window_uses_actual_vulkan_hwnd(self):
        win=(R/"native_port/src/launcher/game_window.cpp").read_text()
        independent=(R/"native_port/src/eor_win32_startup.cpp").read_text()
        legacy=(R/"native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        cmake=(R/"native_port/CMakeLists.txt").read_text()
        attach=win.split("void Attach() {",1)[1].split("}  // namespace",1)[0]
        self.assertIn("HWND hwnd=g_renderer_window.load",attach)
        self.assertIn("#if !defined(HULK_EOR_ONLY)\n  if(!hwnd)EnumWindows",attach)
        self.assertIn("process!=GetCurrentProcessId()",attach)
        self.assertIn("g_renderer_window.store(hwnd,std::memory_order_release)",win)
        self.assertIn("if(msg==WM_NCDESTROY)",win)
        self.assertIn("g_renderer_window.compare_exchange_strong(expected,nullptr",win)
        # The independent startup is now a separate translation unit.
        # Check both paths without requiring the retired shared implementation.
        self.assertIn("target_sources(incredible_hulk PRIVATE src/eor_win32_startup.cpp)",cmake)
        self.assertIn("#error Legacy compatibility startup",legacy)
        adapter=(R/"native_port/src/main.cpp").read_text()
        self.assertIn("bool EorInitialize(",adapter)
        self.assertIn("bool StartNativeEorHost(",independent)
        self.assertIn("return StartNativeEorHost(std::move(services),cache,source_root);",adapter)
        self.assertIn("[window]{return window->GetNativeWindowHandle();}",adapter)
        self.assertEqual(adapter.count("GameWindowRegisterNativeWindow(handle);"),1)
        self.assertIn("[](void* handle){GameWindowRegisterNativeWindow(handle);}",adapter)
        self.assertNotIn("GameWindowRegisterNativeWindow(",independent)
        self.assertEqual(independent.count("services.register_window(hwnd);"),1)
        hwnd=independent.index("auto* hwnd=services.acquire_window();")
        create=independent.index("host->Create(hwnd)")
        frames=independent.index("StartExclusiveEorFrames(",create)
        registration=independent.index("services.register_window(hwnd);")
        self.assertLess(hwnd,create)
        self.assertLess(create,frames)
        self.assertLess(frames,registration)
        self.assertIn("bool NativeXInitialize(",legacy)
        self.assertEqual(legacy.count("GameWindowRegisterNativeWindow(hwnd);"),1)
        hwnd=legacy.index("auto* hwnd=window->GetNativeWindowHandle();")
        create=legacy.index("host->Create(hwnd)")
        frames=legacy.index("StartExclusiveEorFrames(",create)
        registration=legacy.index("GameWindowRegisterNativeWindow(hwnd);")
        self.assertLess(hwnd,create)
        self.assertLess(create,frames)
        self.assertLess(frames,registration)

    def test_short_pause_press_survives_until_game_poll(self):
        win=(R/"native_port/src/launcher/game_window.cpp").read_text()
        code=(R/"native_port/src/launcher/native_input_win.cpp").read_text()
        self.assertIn("!(lp & (1L << 29)) && !(lp & (1L << 30))",win)
        self.assertIn("NativeInputQueueMenuKeyPress(static_cast<uint32_t>(wp));",win)
        self.assertNotIn("NativeInputQueuePausePress",win)
        queue=code.split("void NativeInputQueueMenuKeyPress(uint32_t key) {",1)[1].split("// Called only by an authenticated",1)[0]
        self.assertIn("!HostWindowAcceptsInput() || PcMenuIsOpen()",queue)
        self.assertIn("key==VK_ESCAPE && !g_host_escape.load()",queue)
        self.assertIn("!Down(VK_CONTROL) && !Down(VK_MENU) && !NativeInputUsesEscape()",queue)
        self.assertIn("g_menu_events.Queue(actions,frontend,pause);",queue)
        self.assertIn("const bool queued_pause=snapshot.pause;",code)
        self.assertIn("if (PollFallbackPause(allow_pause,queued_pause))",code)
        self.assertIn("f.keys |= input::Enter; // one original Start/Pause pulse per physical Escape",code)
        poll=code.split("bool PollFallbackPause(",1)[1].split("\n}",1)[0]
        self.assertIn("std::lock_guard lock(g_escape_pause_mutex);",poll)
        self.assertIn("return g_escape_pause.PollMessages(allowed,queued);",poll)
        self.assertNotIn("Down(VK_ESCAPE)",poll)
        reset=code.split("void ResetFallbackPause()",1)[1].split("\n}",1)[0]
        self.assertIn("std::lock_guard lock(g_escape_pause_mutex);",reset)
        self.assertIn("g_escape_pause.Reset();",reset)
        neutral=code.split("if(neutral) {",1)[1].split("#if defined(_WIN32)",1)[0]
        self.assertNotIn("g_menu_events.Clear",neutral)
        self.assertNotIn("g_menu_events.Take",neutral)
        self.assertLess(neutral.index("if(consume_menu_edges) {"), neutral.index("ResetFallbackPause();"))
        self.assertIn("if(consume_menu_edges) {",code)
        hook=(R/"native_port/src/launcher/input_hook.cpp").read_text()
        self.assertIn("OriginalAnalogOnlyPoll(",hook)
        self.assertIn("consume_menu_edges",hook)
        self.assertIn("g_host_escape.store(consumed);\n  g_menu_events.ClearPause();\n  ResetFallbackPause();",code)
        self.assertIn("!discrete_poll_active && !hulk::eor::input_source::OriginalAnalogOnlyPoll",hook)
        self.assertEqual(hook.count("snapshot=hulk::NativeInputTakeMenuPollSnapshot();"),1)
        self.assertLess(hook.index("snapshot=hulk::NativeInputTakeMenuPollSnapshot();"),
                        hook.index("last_frontend_modal=hulk::eor::xdk::TickOriginalFrontendExit"))
        bridge=(R/"native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("const uint32_t physical_keys=snapshot.frontend;",bridge)
        self.assertIn("const bool queued_escape=focused && snapshot.TakePause();",bridge)
        self.assertNotIn("NativeInputTakeQueuedPausePress",bridge)
        self.assertNotIn("NativeInputPcMenuQueued",bridge)
        runtime=(R/"native_port/tests/native_input_map_test.cpp").read_text()
        self.assertIn("CHECK(!pause.Poll(true,true,false));",runtime)
        self.assertIn("CHECK(pause.Poll(true,true,true));",runtime)
        self.assertIn("CHECK(!pause.Poll(false,true,true));",runtime)

    def test_short_attack_clicks_use_original_binding_and_authorized_poll(self):
        code=(R/"native_port/src/launcher/native_input_win.cpp").read_text()
        window=(R/"native_port/src/launcher/game_window.cpp").read_text()
        for name,button in (("L","MouseLeft"),("R","MouseRight"),("M","MouseMiddle")):
            self.assertIn(f"if(msg==WM_{name}BUTTONDOWN || msg==WM_{name}BUTTONDBLCLK)NativeInputQueueMouseButtonPress(input::{button});",window)
        queue=code.split("void NativeInputQueueMouseButtonPress(",1)[1].split("void NativeInputMouseButtonReleased(",1)[0]
        self.assertIn("HostWindowAcceptsInput()",queue)
        self.assertIn("input::QueueGameplayPointerMotion(g_capture.load(),PcMenuIsOpen(),",queue)
        self.assertIn("g_mouse_rearm.Accept(button,true,allowed)",queue)
        for key,action in (("primary","MouseLeft"),("secondary","F"),("rstick_click","MouseMiddle")):
            self.assertIn(f"AnyBindingKey(REXCVAR_GET(hulk_bind_{key}),matches))actions|=input::{action};",queue)
        self.assertIn("g_pending_mouse_actions.Queue(actions);",queue)
        self.assertIn("if(consume_menu_edges)f.keys|=g_pending_mouse_actions.Take();",code)
        clear=code.split("void ClearPendingMouseInput() noexcept {",1)[1].split("}",1)[0]
        self.assertIn("g_pending_mouse_actions.Clear();",clear)
        focus=code.split("void NativeInputClearQueuedMenuPresses() noexcept {",1)[1].split("}",1)[0]
        self.assertIn("g_pending_mouse_actions.Clear();",focus)
        keyboard=code.split("void NativeInputQueueMenuKeyPress(",1)[1].split("// Called only by an authenticated",1)[0]
        for key,action in (("primary","MouseLeft"),("secondary","F"),("lt","Shift"),("rt","Ctrl"),("select","Tab"),("rstick_click","MouseMiddle")):
            self.assertIn(f"AnyBindingKey(REXCVAR_GET(hulk_bind_{key}),matches)) actions|=input::{action};",keyboard)

    def test_observer_inactive_message(self):
        source=(R/"native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        # A source-only XDK observer may run with Xenos rendering; the
        # old unconditional F11-inactive log no longer describes this path.
        self.assertIn("optional XDK observer disabled",source)
        self.assertIn("const bool eor_observer_only =",source)
        self.assertIn("if (eor_observer_only) {",source)
        self.assertIn("Xenos remains presenter",source)

if __name__=="__main__":
    unittest.main()
