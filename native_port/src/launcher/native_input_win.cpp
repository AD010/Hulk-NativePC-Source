// Native Win32 keyboard and raw mouse bridge for the recompiled Hulk's XInput wrapper.
// Opt in with --hulk_native_mnk=true or HULK_NATIVE_MNK=1. F8 releases/captures mouse.
// If a verified camera layout is supplied, mouse deltas update guest yaw/pitch directly.
// Otherwise, the original right-stick fallback remains for playability.
#include "native_input_map.h"
#include "native_menu_press_latch.h"
#include "native_mouse_rearm.h"
#include "eor_native_ui_prompts.h"
#include "native_pc_bindings.h"
#include "native_pc_options_store.h"
#include "native_camera_direct.h"
#if defined(HULK_EOR_ONLY)
#include "../../dev/legacy_native_x/pc_menu.h"
#else
#include "pc_menu.h"
#endif
#include <rex/cvar.h>
#include <rex/logging.h>
#include <atomic>
#include <array>
#include <mutex>
#include <optional>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <string_view>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The EoR Windows NativePC target is a keyboard/mouse PC build, not a
// console-controller-first build. Own input slot zero by default so original
// UI prompts resolve to PC key art from the first frame. Other targets retain
// the historical opt-in behavior.
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
REXCVAR_DEFINE_BOOL(hulk_native_mnk, true, "Hulk",
                    "Use native Windows keyboard and Raw Input mouse for NativePC");
#else
REXCVAR_DEFINE_BOOL(hulk_native_mnk, false, "Hulk",
                    "Enable keyboard and Raw Input mouse bridge");
#endif
REXCVAR_DEFINE_BOOL(hulk_native_mnk_force, true, "Hulk",
                    "Native keyboard/mouse has priority over physical controller state");


// ReXGlue's existing F4 Settings overlay exposes these configurable PC bindings.
REXCVAR_DEFINE_DOUBLE(hulk_mouse_sensitivity, 4.0, "Hulk/PC Controls",
                      "Mouse look sensitivity (right stick fallback)").range(0.1, 20.0);
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_y, false, "Hulk/PC Controls",
                    "Invert vertical mouse motion");
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_x, false, "Hulk/PC Controls",
                    "Invert horizontal mouse motion");
REXCVAR_DEFINE_DOUBLE(hulk_mouse_horizontal_multiplier, 1.0, "Hulk/PC Controls",
                    "Horizontal mouse sensitivity multiplier (also for direct camera)").range(0.25, 4.0);
REXCVAR_DEFINE_DOUBLE(hulk_mouse_vertical_multiplier, 1.0, "Hulk/PC Controls",
                    "Vertical mouse sensitivity multiplier (also for direct camera)").range(0.25, 4.0);
REXCVAR_DEFINE_STRING(hulk_bind_forward, "W", "Hulk/PC Controls/Keys", "Move forward");
REXCVAR_DEFINE_STRING(hulk_bind_left, "A", "Hulk/PC Controls/Keys", "Move left");
REXCVAR_DEFINE_STRING(hulk_bind_backward, "S", "Hulk/PC Controls/Keys", "Move back");
REXCVAR_DEFINE_STRING(hulk_bind_right, "D", "Hulk/PC Controls/Keys", "Move right");
REXCVAR_DEFINE_STRING(hulk_bind_menu_up, "Up", "Hulk/PC Controls/Keys", "Menu up");
REXCVAR_DEFINE_STRING(hulk_bind_menu_down, "Down", "Hulk/PC Controls/Keys", "Menu down");
REXCVAR_DEFINE_STRING(hulk_bind_menu_left, "Left", "Hulk/PC Controls/Keys", "Menu left");
REXCVAR_DEFINE_STRING(hulk_bind_menu_right, "Right", "Hulk/PC Controls/Keys", "Menu right");
REXCVAR_DEFINE_STRING(hulk_bind_confirm, "Space", "Hulk/PC Controls/Keys", "Xbox A (confirm)");
REXCVAR_DEFINE_STRING(hulk_bind_back, "F", "Hulk/PC Controls/Keys", "Xbox B (back)");
REXCVAR_DEFINE_STRING(hulk_bind_primary, "MouseLeft", "Hulk/PC Controls/Keys", "Xbox X");
REXCVAR_DEFINE_STRING(hulk_bind_secondary, "MouseRight", "Hulk/PC Controls/Keys", "Xbox Y");
REXCVAR_DEFINE_STRING(hulk_bind_alt_back, "E", "Hulk/PC Controls/Keys", "Xbox B alternate");
REXCVAR_DEFINE_STRING(hulk_bind_lb, "Q", "Hulk/PC Controls/Keys", "Xbox LB");
REXCVAR_DEFINE_STRING(hulk_bind_rb, "R", "Hulk/PC Controls/Keys", "Xbox RB");
REXCVAR_DEFINE_STRING(hulk_bind_lt, "Shift", "Hulk/PC Controls/Keys", "Left trigger");
REXCVAR_DEFINE_STRING(hulk_bind_rt, "Ctrl", "Hulk/PC Controls/Keys", "Right trigger");
REXCVAR_DEFINE_STRING(hulk_bind_start, "Enter", "Hulk/PC Controls/Keys", "Xbox Start");
REXCVAR_DEFINE_STRING(hulk_bind_select, "Tab", "Hulk/PC Controls/Keys", "Xbox Back");
REXCVAR_DEFINE_STRING(hulk_bind_rstick_click, "MouseMiddle", "Hulk/PC Controls/Keys", "Right stick press");

// Wheel-driven walking like SCDA-XBERecomp. These values control actual analog
// XInput L-stick amplitude, not a timer or artificial animation multiplier.
REXCVAR_DEFINE_BOOL(hulk_wheel_adjust_speed, true, "Hulk/PC Controls/Movement",
                    "Wheel changes walking/running speed; off: wheel sends LB/RB");
REXCVAR_DEFINE_INT32(hulk_move_speed_level, 4, "Hulk/PC Controls/Movement",
                     "WASD movement speed: 0 walking through 4 full run").range(0, 4);
REXCVAR_DEFINE_DOUBLE(hulk_walk_min_strength, 0.36, "Hulk/PC Controls/Movement",
                      "Analog left-stick strength at walking level (adjust for game thresholds)")
    .range(0.26, 0.95);
REXCVAR_DEFINE_STRING(hulk_bind_walk, "C", "Hulk/PC Controls/Movement",
                      "Hold to walk slowly without changing saved speed");
#if defined(HULK_DEV_TOOLS)
REXCVAR_DEFINE_BOOL(hulk_mouse_diagnostics, true, "Hulk/PC Controls/Diagnostics",
                    "Report Win32 Raw Input and mapped stick motion every 5 seconds");
#endif

namespace hulk {
// Native pause can use Escape when no configured game action owns it.
bool NativeInputUsesEscape() {
  const auto escape=[](std::string_view names) {
    return options::AnyBindingKey(names, options::IsEscapeKey);
  };
  return
      escape(REXCVAR_GET(hulk_bind_forward)) ||
      escape(REXCVAR_GET(hulk_bind_backward)) ||
      escape(REXCVAR_GET(hulk_bind_left)) ||
      escape(REXCVAR_GET(hulk_bind_right)) ||
      escape(REXCVAR_GET(hulk_bind_menu_up)) ||
      escape(REXCVAR_GET(hulk_bind_menu_down)) ||
      escape(REXCVAR_GET(hulk_bind_menu_left)) ||
      escape(REXCVAR_GET(hulk_bind_menu_right)) ||
      escape(REXCVAR_GET(hulk_bind_confirm)) ||
      escape(REXCVAR_GET(hulk_bind_back)) ||
      escape(REXCVAR_GET(hulk_bind_primary)) ||
      escape(REXCVAR_GET(hulk_bind_secondary)) ||
      escape(REXCVAR_GET(hulk_bind_alt_back)) ||
      escape(REXCVAR_GET(hulk_bind_lb)) ||
      escape(REXCVAR_GET(hulk_bind_rb)) ||
      escape(REXCVAR_GET(hulk_bind_lt)) ||
      escape(REXCVAR_GET(hulk_bind_rt)) ||
      escape(REXCVAR_GET(hulk_bind_start)) ||
      escape(REXCVAR_GET(hulk_bind_select)) ||
      escape(REXCVAR_GET(hulk_bind_rstick_click)) ||
      escape(REXCVAR_GET(hulk_bind_walk));
}
namespace {
std::atomic<bool> g_capture{true};
std::atomic<uint64_t> g_menu_pointer_until{0};
// GetAsyncKeyState still sees the key after the host has consumed WM_KEYDOWN.
std::atomic<bool> g_host_escape{false};
// Publish physical title shortcuts, mapped actions and the pause fallback
// as one event. A poll must never observe just half of a Win32 keydown.
input::MenuInputQueue g_menu_events;
// Physical attack clicks can begin and end between game input polls.
// Separate from menu shortcuts: pointer ownership can discard them alone.
input::MenuPressLatch g_pending_mouse_actions;
input::PauseKeyPulse g_escape_pause;
std::mutex g_escape_pause_mutex;
void ResetFallbackPause() {
  std::lock_guard lock(g_escape_pause_mutex);
  g_escape_pause.Reset();
}
bool PollFallbackPause(bool allowed,bool queued) {
  std::lock_guard lock(g_escape_pause_mutex);
  return g_escape_pause.PollMessages(allowed,queued);
}
std::atomic<int32_t> g_dx{0}, g_dy{0};
#if defined(HULK_DEV_TOOLS)
std::atomic<uint32_t> g_raw_messages{0}, g_stick_motion_polls{0};
std::atomic<uint64_t> g_raw_abs_x{0}, g_raw_abs_y{0};
std::atomic<uint64_t> g_last_report{0};
#endif
std::atomic<int32_t> g_held_dx{0}, g_held_dy{0};
std::atomic<uint64_t> g_mouse_hold_until{0};
std::atomic<int> g_pending_wheel{0}, g_wheel_dir{0};
std::atomic<uint64_t> g_wheel_hold_until{0};
std::atomic<uint32_t> g_packet{0};
std::mutex g_state_mutex;
std::array<uint8_t, 12> g_last_pad{};
bool g_have_last_pad = false;
#if defined(_WIN32)
std::mutex inversion_mutex;
uint8_t* inversion_base=nullptr;
std::optional<camera::OriginalLookInversion> previous_inversion;
std::atomic<HWND> g_game_window{nullptr};
// A visible, non-minimized foreground game window owns native input.
// In particular, queued RawInput/scroll messages must not leak across Alt+Tab.
bool HostWindowAcceptsInput() noexcept {
  const HWND hwnd=g_game_window.load();
  return hwnd && GetForegroundWindow()==hwnd && IsWindowVisible(hwnd) && !IsIconic(hwnd);
}
bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
input::MouseRearm g_mouse_rearm;
// Sample every physical button, including one with no current game binding.
// A menu or inactive window can consume its press before gameplay resumes.
void ObserveSuppressedMouseButtons() noexcept {
  g_mouse_rearm.Accept(input::MouseLeft,Down(VK_LBUTTON),false);
  g_mouse_rearm.Accept(input::MouseRight,Down(VK_RBUTTON),false);
  g_mouse_rearm.Accept(input::MouseMiddle,Down(VK_MBUTTON),false);
}

int KeyboardBindingVk(std::string_view token) {
  if (token.size() == 1) {
    const char ch = char(std::toupper(static_cast<unsigned char>(token.front())));
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return ch;
  }
  const auto is = [&](std::string_view key) {
    return options::KeyNameEquals(token,key);
  };
  if (is("Space")) return VK_SPACE;
  if (is("Enter") || is("Return")) return VK_RETURN;
  if (is("Tab")) return VK_TAB;
  if (is("Shift")) return VK_SHIFT;
  if (is("Ctrl") || is("Control")) return VK_CONTROL;
  if (is("Alt")) return VK_MENU;
  if (is("Up")) return VK_UP;
  if (is("Down")) return VK_DOWN;
  if (is("Left")) return VK_LEFT;
  if (is("Right")) return VK_RIGHT;
  return 0;
}
bool BindTokenDown(std::string_view token) {
  if (token.empty()) return false;
  if (const int vk=KeyboardBindingVk(token)) return Down(vk);
  if (options::IsEscapeKey(token)) return !g_host_escape && !Down(VK_MENU) && Down(VK_ESCAPE);
  const auto is = [&](std::string_view key) {
    return options::KeyNameEquals(token,key);
  };
  // Capture is a property of the physical mouse, not of the original
  // action slot. A rebind to a keyboard key must remain usable with F8
  // capture released; a rebind to a mouse button must not leak menu clicks.
  if (is("MouseLeft") || is("MouseRight") || is("MouseMiddle")) {
    const bool captured=g_capture.load() && HostWindowAcceptsInput() &&
        GetTickCount64()>=g_menu_pointer_until.load(std::memory_order_relaxed);
    const uint32_t button=is("MouseLeft")?input::MouseLeft:
        is("MouseRight")?input::MouseRight:input::MouseMiddle;
    const int vk=is("MouseLeft")?VK_LBUTTON:is("MouseRight")?VK_RBUTTON:VK_MBUTTON;
    const bool down=Down(vk);
    // Observe release even when mouse action delivery is inhibited.
    return g_mouse_rearm.Accept(button,down,captured);
  }
  return false;
}
bool BindDown(std::string_view names) {
  return options::AnyBindingKey(names, BindTokenDown);
}
#endif
[[maybe_unused]] bool EnvEnabled() {
  const char* p = std::getenv("HULK_NATIVE_MNK");
  return p && (*p == '1' || *p == 'y' || *p == 'Y');
}
[[maybe_unused]] bool DirectMouseOnly() {
  const char* v = std::getenv("HULK_NATIVE_MOUSE_DIRECT_ONLY");
  return v && v[0] == '1';
}
[[maybe_unused]] float Sensitivity() {
  const char* p = std::getenv("HULK_NATIVE_MOUSE_SENSITIVITY");
  const float configured = static_cast<float>(REXCVAR_GET(hulk_mouse_sensitivity));
  const float fallback = std::isfinite(configured) ? std::clamp(configured, 0.1f, 20.0f) : 4.0f;
  if (!p) return fallback;
  char* end = nullptr;
  const float value = std::strtof(p, &end);
  return end == p || !std::isfinite(value) ? fallback : std::clamp(value, 0.1f, 20.f);
}
void ClearPendingMouseInput() noexcept {
  g_pending_mouse_actions.Clear();
  g_dx = g_dy = 0;
  g_held_dx = g_held_dy = 0;
  g_mouse_hold_until = 0;
  g_pending_wheel = g_wheel_dir = 0;
  g_wheel_hold_until = 0;
}
void StorePacket(uint8_t* state, uint32_t packet) {
  state[0] = uint8_t(packet >> 24);
  state[1] = uint8_t(packet >> 16);
  state[2] = uint8_t(packet >> 8);
  state[3] = uint8_t(packet);
}
}
void NativeInputConsumeEscape(bool consumed) {
  g_host_escape.store(consumed);
  g_menu_events.ClearPause();
  ResetFallbackPause();
}
bool NativeInputEnabled();
void NativeInputClearQueuedMenuPresses() noexcept {
  // Window focus can be lost and restored between two game polls.
  // Expire Escape with the other menu edges at the actual Win32 boundary,
  // not only when the game next observes an unfocused input sample.
  g_menu_events.Clear();
  g_pending_mouse_actions.Clear();
  ResetFallbackPause();
}
void NativeInputQueueMenuKeyPress(uint32_t key) {
#ifdef _WIN32
  if (!NativeInputEnabled() || !HostWindowAcceptsInput() || PcMenuIsOpen() ||
      key == 0 || key > 255u || Down(VK_MENU)) return;
  // These are the same explicit title shortcuts the VM owner already
  // recognized by GetAsyncKeyState. Retain short non-repeat presses.
  uint32_t frontend=0;
  switch(key) {
    case VK_ESCAPE:if(!g_host_escape.load())frontend=1u;break;
    case 'Y':frontend=2u;break;
    case 'N':frontend=4u;break;
    case VK_RETURN:case VK_SPACE:frontend=8u;break;
    case VK_LEFT:case VK_UP:frontend=16u;break;
    case VK_RIGHT:case VK_DOWN:frontend=32u;break;
    default:break;
  }
  const auto matches=[&](std::string_view token) {
    return KeyboardBindingVk(token)==static_cast<int>(key) ||
        (key==VK_ESCAPE && options::IsEscapeKey(token));
  };
  uint32_t actions=0;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_start),matches)) actions|=input::Enter;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_confirm),matches)) actions|=input::Space;
  // Preserve the same configurable actions as the held-state path.
  // The original VM may poll after a complete physical arrow/back tap.
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_menu_up),matches)) actions|=input::Up;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_menu_down),matches)) actions|=input::Down;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_menu_left),matches)) actions|=input::Left;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_menu_right),matches)) actions|=input::Right;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_back),matches)) actions|=input::E;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_alt_back),matches)) actions|=input::MouseRight;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_lb),matches)) actions|=input::Q;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_rb),matches)) actions|=input::R;
  // Keyboard-rebound attacks/triggers must survive a complete short tap,
  // exactly like the existing Start/Confirm path.
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_primary),matches)) actions|=input::MouseLeft;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_secondary),matches)) actions|=input::F;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_lt),matches)) actions|=input::Shift;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_rt),matches)) actions|=input::Ctrl;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_select),matches)) actions|=input::Tab;
  if (options::AnyBindingKey(REXCVAR_GET(hulk_bind_rstick_click),matches)) actions|=input::MouseMiddle;
  const bool pause=key==VK_ESCAPE && !g_host_escape.load() &&
      !Down(VK_CONTROL) && !Down(VK_MENU) && !NativeInputUsesEscape();
  g_menu_events.Queue(actions,frontend,pause);
#else
  (void)key;
#endif
}
// Called only by an authenticated original PC settings page before the
// normal input poll. Gameplay/title input retain their ordinary path.
// Observe without consuming a short Win32 Escape tap. The native page
// must first prove it still owns selector focus; otherwise ordinary
// gameplay/title input needs to retain this exact queued press.
// Read physical menu actions without consuming the retail queue. Only an
// authenticated menu owner may suppress their legacy serialization.
static uint32_t NativeInputPcMenuHeldImpl(bool mouse_only) {
#ifdef _WIN32
  uint32_t keys=0;
  const auto add=[&](std::string_view binding,uint32_t bit){
    const bool down=mouse_only?options::AnyBindingKey(binding,[](std::string_view token){
      return (options::KeyNameEquals(token,"MouseLeft") || options::KeyNameEquals(token,"MouseRight") ||
              options::KeyNameEquals(token,"MouseMiddle")) && BindTokenDown(token);
    }):BindDown(binding);
    if(down)keys|=bit;
  };
  add(REXCVAR_GET(hulk_bind_menu_up),input::Up);
  add(REXCVAR_GET(hulk_bind_menu_down),input::Down);
  add(REXCVAR_GET(hulk_bind_menu_left),input::Left);
  add(REXCVAR_GET(hulk_bind_menu_right),input::Right);
  add(REXCVAR_GET(hulk_bind_confirm),input::Space);
  add(REXCVAR_GET(hulk_bind_start),input::Enter);
  add(REXCVAR_GET(hulk_bind_back),input::E);
  add(REXCVAR_GET(hulk_bind_alt_back),input::MouseRight);
  return keys;
#else
  (void)mouse_only;return 0;
#endif
}
uint32_t NativeInputPcMenuHeld() {return NativeInputPcMenuHeldImpl(false);}
uint32_t NativeInputPcMenuMouseHeld() {return NativeInputPcMenuHeldImpl(true);}
input::MenuPollSnapshot NativeInputTakeMenuPollSnapshot() noexcept {
  return g_menu_events.Take();
}
bool NativeInputEscapeConsumed() { return g_host_escape.load(); }
bool NativeInputEnabled() {
#if defined(_WIN32)
  return EnvEnabled() || REXCVAR_GET(hulk_native_mnk);
#else
  return false;
#endif
}
// When the owner explicitly selects forced native keyboard/mouse, slot
// zero is a PC action source, not a physical or SDK virtual controller.
// The original Xam wrapper is only needed when controller input can win.
bool NativeInputOwnsSlotZero() {
#ifdef _WIN32
  return NativeInputEnabled() && REXCVAR_GET(hulk_native_mnk_force);
#else
  return false;
#endif
}
void NativeInputAttachWindow(void* window) {
#if defined(_WIN32)
  HWND hwnd = static_cast<HWND>(window);
  if (!hwnd) return;
  // A forced PC slot is already owned before the first Xam poll. Publish
  // that real policy now so the first frontend frame uses PC artwork.
  eor::ui::PublishPcPromptInput(NativeInputOwnsSlotZero());
  if (!NativeInputEnabled()) return;
  if(g_game_window.exchange(hwnd)!=hwnd) {
    g_menu_events.Clear();
    g_pending_mouse_actions.Clear();
    ResetFallbackPause();
  }
  RAWINPUTDEVICE device{};
  device.usUsagePage = 0x01;
  device.usUsage = 0x02; // mouse
  device.dwFlags = 0; // foreground only; retain legacy messages for SDL/other UI
  device.hwndTarget = hwnd;
  const bool ok = RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
  if (ok) {
    REXLOG_INFO("[HULK/INPUT] Win32 RawInput mouse registered on game window");
  } else {
    REXLOG_ERROR("[HULK/INPUT] Win32 RawInput mouse registration FAILED: Win32 error {}",
                 GetLastError());
  }
#else
  (void)window;
#endif
}
void NativeInputQueueMouseButtonPress(uint32_t button) {
#ifdef _WIN32
  const char* token=button==input::MouseLeft?"MouseLeft":
      button==input::MouseRight?"MouseRight":
      button==input::MouseMiddle?"MouseMiddle":nullptr;
  if(!token)return;
  const bool allowed=NativeInputEnabled() && HostWindowAcceptsInput() &&
      input::QueueGameplayPointerMotion(g_capture.load(),PcMenuIsOpen(),
          GetTickCount64()<g_menu_pointer_until.load(std::memory_order_relaxed));
  if(!g_mouse_rearm.Accept(button,true,allowed))return;
  const auto matches=[&](std::string_view value){return options::KeyNameEquals(value,token);};
  uint32_t actions=0;
  if(options::AnyBindingKey(REXCVAR_GET(hulk_bind_primary),matches))actions|=input::MouseLeft;
  if(options::AnyBindingKey(REXCVAR_GET(hulk_bind_secondary),matches))actions|=input::F;
  if(options::AnyBindingKey(REXCVAR_GET(hulk_bind_rstick_click),matches))actions|=input::MouseMiddle;
  if(actions)g_pending_mouse_actions.Queue(actions);
#else
  (void)button;
#endif
}
void NativeInputMouseButtonReleased(uint32_t button) noexcept {
#ifdef _WIN32
  g_mouse_rearm.OnRelease(button);
#else
  (void)button;
#endif
}
void NativeInputSetCapture(bool enabled) {
#ifdef _WIN32
  if(enabled && !g_capture.load()) {
    uint32_t held=0;
    if(Down(VK_LBUTTON))held|=input::MouseLeft;
    if(Down(VK_RBUTTON))held|=input::MouseRight;
    if(Down(VK_MBUTTON))held|=input::MouseMiddle;
    g_mouse_rearm.OnCapture(held);
  }
#endif
  g_capture.store(enabled);
  ClearPendingMouseInput();
}
void NativeInputToggleCapture() { NativeInputSetCapture(!g_capture.load()); }
void NativeInputReleaseCapture() { NativeInputSetCapture(false); }
bool NativeInputCapturing() { return g_capture && NativeInputEnabled(); }
bool NativeInputMenuPointerActive() {
#ifdef _WIN32
  return GetTickCount64()<g_menu_pointer_until.load(std::memory_order_relaxed);
#else
  return false;
#endif
}
void NativeInputSetMenuPointerActive(bool active) {
#ifdef _WIN32
  const bool owns_pointer=active && HostWindowAcceptsInput();
  const auto previous=g_menu_pointer_until.exchange(
      owns_pointer?GetTickCount64()+160:0,std::memory_order_relaxed);
  // Discard menu-owned deltas on both entry and release, including a
  // short menu interaction that did not overlap a game input poll.
  if(input::DiscardPointerMotionOnMenuUpdate(owns_pointer,previous!=0)) {
    ObserveSuppressedMouseButtons();
    ClearPendingMouseInput();
  }
#else
  (void)active;
#endif
}
void NativeInputWheel(int steps) {
#ifdef _WIN32
  if(!HostWindowAcceptsInput()) {ClearPendingMouseInput();g_menu_pointer_until=0;return;}
#endif
  if (!steps || !input::QueueGameplayPointerMotion(NativeInputCapturing(),
      PcMenuIsOpen(),NativeInputMenuPointerActive())) return;
  // Positive scroll = LB, negative = RB; keep the pulse long enough to
  // survive multiple XInput polls before the game updates its controls.
  // WM_MOUSEWHEEL may deliver multiple notches before the next game poll.
  // Preserve their sum instead of losing fast wheel motion.
  g_pending_wheel.fetch_add(std::clamp(steps, -10, 10));
}
void NativeInputRawMouse(int dx, int dy) {
#ifdef _WIN32
  if(!HostWindowAcceptsInput()) {ClearPendingMouseInput();g_menu_pointer_until=0;return;}
#endif
  if (!input::QueueGameplayPointerMotion(NativeInputCapturing(),
      PcMenuIsOpen(),NativeInputMenuPointerActive())) return;
  const int x = std::clamp(dx,-2000,2000);
  const int y = std::clamp(dy,-2000,2000);
  g_dx.fetch_add(x, std::memory_order_relaxed);
  g_dy.fetch_add(y, std::memory_order_relaxed);
#if defined(HULK_DEV_TOOLS)
  g_raw_messages.fetch_add(1, std::memory_order_relaxed);
  g_raw_abs_x.fetch_add(static_cast<uint64_t>(std::abs(x)), std::memory_order_relaxed);
  g_raw_abs_y.fetch_add(static_cast<uint64_t>(std::abs(y)), std::memory_order_relaxed);
#endif
}
// The original page may initialize before the first keyboard/gamepad poll.
// Restore once per original guest lifetime, using the same lock and state
// as the input bridge. Never overwrite a subsequent original menu change.
void RestoreOriginalCameraMenuOptions(uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base)return;
  try {
    std::lock_guard lock(inversion_mutex);
    if(inversion_base!=base) {
      inversion_base=base;previous_inversion.reset();
    }
    if(previous_inversion)return;
    const auto original=camera::ReadGameLookInversion(base);
    if(!original)return;
    const camera::OriginalLookInversion desired{
        REXCVAR_GET(hulk_mouse_invert_x),REXCVAR_GET(hulk_mouse_invert_y)};
    if(desired==*original || camera::WriteGameLookInversion(base,*original,desired))
      previous_inversion=desired;
  } catch (...) {}
#else
  (void)base;
#endif
}
// The original pause UI callback has already changed its own genuine
// game option. Persist that one axis without waiting for XInput polling,
// preserving the independent host setting on the other axis.
void CommitOriginalCameraMenuOption(bool yaw,bool value,uint8_t* base) noexcept {
#ifdef _WIN32
  try {
    std::lock_guard lock(inversion_mutex);
    const auto original=camera::ReadGameLookInversion(base);
    if(!original || (yaw?original->yaw:original->pitch)!=value)return;
    if(inversion_base!=base) {
      inversion_base=base;previous_inversion.reset();
    }
    if(yaw)REXCVAR_SET(hulk_mouse_invert_x,value);
    else REXCVAR_SET(hulk_mouse_invert_y,value);
    const bool saved=options::SaveOriginalLookInversion(
        yaw?std::optional<bool>{value}:std::nullopt,
        yaw?std::nullopt:std::optional<bool>{value});
    if(!previous_inversion)previous_inversion=*original;
    // On failure retain the changed axis as pending for the next poll.
    // The current original guest value is never undone by this mirror.
    if(yaw)previous_inversion->yaw=saved?value:!value;
    else previous_inversion->pitch=saved?value:!value;
    if(!saved)REXLOG_WARN("[HULK/INPUT] Original EoR menu option applied; PC TOML save failed");
  } catch (...) {}
#else
  (void)yaw;(void)value;(void)base;
#endif
}
// Called after the real Xam pad read; returns true when a virtual pad was supplied.
// Does not override a connected physical controller.
bool NativeInputFrontendKeyboardAllowed(bool real_pad_connected) {
#if defined(_WIN32)
  return NativeInputEnabled() && (!real_pad_connected || REXCVAR_GET(hulk_native_mnk_force)) &&
         HostWindowAcceptsInput() && !PcMenuIsOpen();
#else
  (void)real_pad_connected;return false;
#endif
}
bool NativeInputApply(uint32_t user, bool real_pad_connected, uint8_t* state, uint8_t* guest_base,
    bool neutral,uint32_t menu_keys,bool consume_menu_edges,const input::MenuPollSnapshot& snapshot) {
  if (user != 0 || !state) return false;
  if (!NativeInputEnabled()) {
    ResetFallbackPause();
    g_menu_events.Clear();
    g_pending_mouse_actions.Clear();
    eor::ui::PublishPcPromptInput(false);
    return false;
  }
  // The SDK can expose its own keyboard-as-XInput device (mnk_mode=true). In that case
  // Xam reports a connected pad and the previous bridge silently did nothing.
  // Do not override a physical controller unless the user opts in explicitly.
  if (real_pad_connected && !REXCVAR_GET(hulk_native_mnk_force)) {
    ResetFallbackPause();
    g_menu_events.Clear();
    g_pending_mouse_actions.Clear();
    eor::ui::PublishPcPromptInput(false);
    return false;
  }
  // Publish at arbitration, before any focus-loss/neutral/camera early
  // return. The original UI can render while no gameplay input is held.
  eor::ui::PublishPcPromptInput(true);
  input::Frame f{};
  if(neutral) {
    // An original UI owner consumed Escape. A held key must not become
    // a second Start when that owner closes before the next input poll.
    // An axis-only consumer never owns any of these discrete events.
    if(consume_menu_edges) {
      // The modal owns only the snapshot already taken at this poll.
      // Do not erase any new Win32 key arriving during a guest VM callback.
      ResetFallbackPause();
    }
#ifdef _WIN32
    ObserveSuppressedMouseButtons();
#endif
    // The verified original title confirmation owns the current input.
    // Mouse navigation is limited to original menu directional/Select input.
    ClearPendingMouseInput();
    // A queued selector pulse may survive WM_ACTIVATE/Alt+Tab. Do not
    // execute an original menu confirmation (including Exit) when the
    // game's window no longer owns keyboard and mouse input.
    if(NativeInputFrontendKeyboardAllowed(real_pad_connected))
      f.keys=menu_keys&(input::Up|input::Down|input::Space);
    input::EncodeLegacyXboxState(input::ResolveNativeActions(f),state);
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if(!g_have_last_pad || std::memcmp(g_last_pad.data(),state+4,g_last_pad.size())!=0) {
      std::memcpy(g_last_pad.data(),state+4,g_last_pad.size());
      g_have_last_pad=true;++g_packet;
    }
    StorePacket(state,g_packet.load());
    eor::ui::PublishPcPromptInput(true);
    return true;
  }
#if defined(_WIN32)
  // The original Pause/Game Settings and PC controls share the exact USA
  // camera option bytes when their source fingerprint is valid. RawInput
  // must NOT invert again: the original camera (or direct yaw/pitch) does it.
  bool original_inversion_bound=false;
  {
    std::lock_guard lock(inversion_mutex);
    if(inversion_base!=guest_base) {
      inversion_base=guest_base;
      previous_inversion.reset();
    }
    if(const auto original=camera::ReadGameLookInversion(guest_base)) {
      const camera::OriginalLookInversion pc{REXCVAR_GET(hulk_mouse_invert_x),
                                             REXCVAR_GET(hulk_mouse_invert_y)};
      const auto desired=camera::ReconcileLookInversion(previous_inversion,*original,pc);
      if(desired==*original || camera::WriteGameLookInversion(guest_base,*original,desired)) {
        if(pc.yaw!=desired.yaw)REXCVAR_SET(hulk_mouse_invert_x,desired.yaw);
        if(pc.pitch!=desired.pitch)REXCVAR_SET(hulk_mouse_invert_y,desired.pitch);
        // A change in the two source-pinned USA option bytes is the
        // original game's real menu action, not an ImGui substitute.
        // Persist just the axes changed by the guest, including false.
        // Initial load and host-only changes must not rewrite the file.
        if(previous_inversion) {
          const auto yaw=original->yaw!=previous_inversion->yaw ?
              std::optional<bool>{desired.yaw}:std::nullopt;
          const auto pitch=original->pitch!=previous_inversion->pitch ?
              std::optional<bool>{desired.pitch}:std::nullopt;
          if((yaw || pitch) && !options::SaveOriginalLookInversion(yaw,pitch))
            REXLOG_WARN("[HULK/INPUT] Original camera option applied; PC TOML save failed");
        }
        previous_inversion=desired;
        original_inversion_bound=true;
      } else {
        // Never double-invert an original camera during a concurrent
        // menu change. Resolve it from the current guest option next poll.
        original_inversion_bound=true;
      }
    } else previous_inversion.reset();
  }
  const bool focused = HostWindowAcceptsInput();
  if(!focused)g_menu_pointer_until=0;
  // Neutral Xbox state while the PC host menu captures keyboard/mouse;
  // gameplay input is untouched once the menu closes.
  const bool gameplay_input = focused && !PcMenuIsOpen();
  if(!gameplay_input || !g_capture.load() || NativeInputMenuPointerActive())
    ObserveSuppressedMouseButtons();
  if (gameplay_input) {
    const auto add = [&](std::string_view name, uint32_t bit) {
      if (BindDown(name)) f.keys |= bit;
    };
    add(REXCVAR_GET(hulk_bind_forward), input::W);
    add(REXCVAR_GET(hulk_bind_left), input::A);
    add(REXCVAR_GET(hulk_bind_backward), input::S);
    add(REXCVAR_GET(hulk_bind_right), input::D);
    add(REXCVAR_GET(hulk_bind_menu_up), input::Up);
    add(REXCVAR_GET(hulk_bind_menu_down), input::Down);
    add(REXCVAR_GET(hulk_bind_menu_left), input::Left);
    add(REXCVAR_GET(hulk_bind_menu_right), input::Right);
    add(REXCVAR_GET(hulk_bind_confirm), input::Space);
    add(REXCVAR_GET(hulk_bind_back), input::E);
    add(REXCVAR_GET(hulk_bind_secondary), input::F);
    add(REXCVAR_GET(hulk_bind_lb), input::Q);
    add(REXCVAR_GET(hulk_bind_rb), input::R);
    add(REXCVAR_GET(hulk_bind_lt), input::Shift);
    add(REXCVAR_GET(hulk_bind_rt), input::Ctrl);
    add(REXCVAR_GET(hulk_bind_start), input::Enter);
    if(consume_menu_edges) {
      f.keys |= snapshot.actions;
      const bool queued_pause=snapshot.pause;
      const bool allow_pause=!g_host_escape.load() && !Down(VK_MENU) &&
                             !Down(VK_CONTROL) && !NativeInputUsesEscape();
      if (PollFallbackPause(allow_pause,queued_pause))
        f.keys |= input::Enter; // one original Start/Pause pulse per physical Escape
    }
    add(REXCVAR_GET(hulk_bind_select), input::Tab);
    // Resolve every configurable action regardless of its default device.
    // BindTokenDown gates actual mouse buttons, while keyboard alternatives
    // remain usable with capture released. Only look and wheel need capture.
    add(REXCVAR_GET(hulk_bind_primary), input::MouseLeft);
    add(REXCVAR_GET(hulk_bind_alt_back), input::MouseRight);
    add(REXCVAR_GET(hulk_bind_rstick_click), input::MouseMiddle);
    if (g_capture && !NativeInputMenuPointerActive()) {
      // Analog-only/reentrant polls must not consume an attack pulse.
      // The ordinary held path still handles continuously held buttons.
      if(consume_menu_edges)f.keys|=g_pending_mouse_actions.Take();
      f.mouse_dx = g_dx.exchange(0);
      f.mouse_dy = g_dy.exchange(0);
      if (!original_inversion_bound && REXCVAR_GET(hulk_mouse_invert_x)) f.mouse_dx = -f.mouse_dx;
      if (!original_inversion_bound && REXCVAR_GET(hulk_mouse_invert_y)) f.mouse_dy = -f.mouse_dy;
      const auto now = static_cast<uint64_t>(GetTickCount64());
      const int wheel = g_pending_wheel.exchange(0);
      if (REXCVAR_GET(hulk_wheel_adjust_speed)) {
        g_wheel_hold_until.store(0);
        if (wheel) {
          const int current = std::clamp(REXCVAR_GET(hulk_move_speed_level), 0, 4);
          const int updated = std::clamp(current + wheel, 0, 4);
          if (updated != current) {
            REXCVAR_SET(hulk_move_speed_level, updated);
            REXLOG_INFO("[HULK/INPUT] Wheel speed level {} / 4, walking stick strength {:.3f}",
                        updated, input::MovementStrength(
                            updated, static_cast<float>(REXCVAR_GET(hulk_walk_min_strength))));
          }
          // Refresh the stick this same poll, not only from the next tick.
          const bool walking = BindDown(REXCVAR_GET(hulk_bind_walk));
          f.move_stick_strength = input::MovementStrength(
              walking ? 0 : updated, static_cast<float>(REXCVAR_GET(hulk_walk_min_strength)));
        }
      } else {
        // Compatibility option for LB/RB controls in the game; 90-ms pulse.
        if (wheel) {
          g_wheel_dir.store(wheel);
          g_wheel_hold_until.store(now + 90);
        }
        if (now < g_wheel_hold_until.load()) {
          if (g_wheel_dir.load() > 0) f.keys |= input::Q;
          if (g_wheel_dir.load() < 0) f.keys |= input::R;
        }
      }
    } else {
      ClearPendingMouseInput();
    }
    f.sensitivity = Sensitivity();
    // Relative axis sensitivity applies equally to the fallback and the
    // validated direct-camera path, preserving the legacy scalar by default.
    const auto multiplier = [](double value) -> float {
      return std::isfinite(value) ?
          static_cast<float>(std::clamp(value, 0.25, 4.0)) : 1.0f;
    };
    f.sensitivity_x = f.sensitivity * multiplier(REXCVAR_GET(hulk_mouse_horizontal_multiplier));
    f.sensitivity_y = f.sensitivity * multiplier(REXCVAR_GET(hulk_mouse_vertical_multiplier));
    // Walk modifier temporarily selects level 0; wheel controls the persistent
    // five-step level. Xbox left-stick remains the game's only movement input.
    const bool walking = BindDown(REXCVAR_GET(hulk_bind_walk));
    const float min = static_cast<float>(REXCVAR_GET(hulk_walk_min_strength));
    const int level = std::clamp(REXCVAR_GET(hulk_move_speed_level), 0, 4);
    f.move_stick_strength = input::MovementStrength(walking ? 0 : level, min);
  } else {
    // Do not replay a short Escape, look delta or wheel pulse after
    // opening F10 or changing foreground window.
    ResetFallbackPause();
    g_menu_events.Clear();
    ClearPendingMouseInput();
  }
#endif
  // In a *validated* direct-camera profile the mouse writes yaw/pitch in guest
  // camera state; zero the Xbox right stick so it cannot double-rotate.
  // No profile => keep the old input path unchanged for playability.
  const bool direct_camera = camera::ApplyToGameMemory(
      guest_base, f.mouse_dx, f.mouse_dy,
      f.sensitivity_x > 0.0f ? f.sensitivity_x / 4.0f : f.sensitivity / 4.0f,
      f.sensitivity_y > 0.0f ? f.sensitivity_y / 4.0f : f.sensitivity / 4.0f);
#if defined(_WIN32)
  // A game can poll XInput many times between rendered frames. Preserve small
  // mouse movements briefly *only for stick emulation*, not direct camera:
  // repeating guest yaw/pitch writes would over-rotate the native camera.
  if (!direct_camera && g_capture.load() && gameplay_input) {
    const auto now = static_cast<uint64_t>(GetTickCount64());
    if (f.mouse_dx || f.mouse_dy) {
      g_held_dx.store(f.mouse_dx);
      g_held_dy.store(f.mouse_dy);
      g_mouse_hold_until.store(now + 25);
    } else if (now < g_mouse_hold_until.load()) {
      f.mouse_dx = g_held_dx.load();
      f.mouse_dy = g_held_dy.load();
    }
  } else {
    g_mouse_hold_until.store(0);
  }
#endif
  f.mouse_as_right_stick = !direct_camera && !DirectMouseOnly();
  // Writes the actual big-endian XINPUT_STATE game buffer, not host SDL state.
  const auto native_actions=input::ResolveNativeActions(f);
  input::EncodeLegacyXboxState(native_actions,state);
#if defined(_WIN32) && defined(HULK_DEV_TOOLS)
  if (REXCVAR_GET(hulk_mouse_diagnostics)) {
    if (f.mouse_dx || f.mouse_dy) {
      g_stick_motion_polls.fetch_add(1, std::memory_order_relaxed);
    }
    const auto now = static_cast<uint64_t>(GetTickCount64());
    auto last = g_last_report.load(std::memory_order_relaxed);
    if (now > last + 5000 &&
        g_last_report.compare_exchange_strong(last, now, std::memory_order_relaxed)) {
      const int16_t rx = static_cast<int16_t>((uint16_t(state[12]) << 8) | state[13]);
      const int16_t ry = static_cast<int16_t>((uint16_t(state[14]) << 8) | state[15]);
      REXLOG_INFO("[HULK/INPUT] Win32 RawInput: messages={} |dx|={} |dy|={}, "
                  "mapped mouse polls={}, focused={}, capture={}, "
                  "XInput right-stick rx={} ry={}, left-stick strength={:.3f}",
                  g_raw_messages.exchange(0), g_raw_abs_x.exchange(0), g_raw_abs_y.exchange(0),
                  g_stick_motion_polls.exchange(0), focused, g_capture.load(),
                  rx, ry, f.move_stick_strength);
    }
  }
#endif
  {
    // XInput's packet number only advances when the game-visible buttons,
    // triggers or sticks change. Poll frequency must not manufacture inputs.
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if (!g_have_last_pad ||
        std::memcmp(g_last_pad.data(), state + 4, g_last_pad.size()) != 0) {
      std::memcpy(g_last_pad.data(), state + 4, g_last_pad.size());
      g_have_last_pad = true;
      ++g_packet;
    }
    StorePacket(state, g_packet.load());
  }
  eor::ui::PublishPcPromptInput(true);
  return true;
}
} // namespace hulk
