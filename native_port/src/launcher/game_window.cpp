// The game's window:
//  * started by the TRG launcher, it comes to the front over anything open (the launcher allows it with
//    AllowSetForegroundWindow before it steps aside);
//  * the mouse cursor hides while the controller is used and comes back when the mouse moves.
// The window is SDL's; its window procedure is wrapped to answer WM_SETCURSOR while the cursor is hidden.
// Driven from the XInputGetState hook in input_hook.cpp, which the game polls many times a second.
// HULK_TEST_BACKGROUND=1 (test runs) leaves the window where it opens. On Linux this does nothing: gamescope and the
// desktop bring a new window forward themselves.

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "native_input_map.h"
#include <windowsx.h>
#endif

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <array>

#include "pc_menu.h"
#include "native_resolution.h"
#include "../native_resize_request.h"
#include "native_gpu_autodiag.h"
#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(bool, hulk_from_launcher);  // return_to_launcher.cpp

namespace hulk {
void NativeInputAttachWindow(void* window);
void NativeInputMouseButtonReleased(uint32_t button) noexcept;
void NativeInputQueueMouseButtonPress(uint32_t button);
void NativeInputToggleCapture();
void NativeInputSetCapture(bool enabled);
void NativeInputReleaseCapture();
bool NativeInputEnabled();
bool NativeInputCapturing();
bool NativeInputMenuPointerActive();
void NativeInputConsumeEscape(bool consumed);
void NativeInputQueueMenuKeyPress(uint32_t key);
void NativeInputClearQueuedMenuPresses() noexcept;
bool NativeInputEscapeConsumed();
void NativeInputWheel(int steps);
void NativeInputRawMouse(int dx, int dy);
#if defined(_WIN32)
namespace {

std::atomic<HWND> g_window{nullptr};
// Independent Vulkan startup supplies the actual swapchain HWND.
// Never infer the game's input target from an unrelated process window.
std::atomic<HWND> g_renderer_window{nullptr};
std::atomic<WNDPROC> g_old_proc{nullptr};
std::atomic<bool> g_hidden{false};
// One atomic host/source extent pair from the exclusive renderer's successful Present.
// Zero means the current native HUD viewport has not been established.
std::atomic<uint64_t> g_presented_native_extent{0};
// Restore mouse capture only if it was active before Alt+Tab or PC menu.
std::atomic<bool> g_restore_after_focus{false};
std::atomic<bool> g_restore_after_menu{false};

POINT g_last_mouse{-100000, -100000};
display::NativeResizeRequest g_pending_native_resize;

UINT NativeResizeMessage() noexcept {
  static const UINT message=RegisterWindowMessageW(L"Hulk.NativePC.PhysicalResize.v2");
  return message;
}
// Only a regular windowed client can be resized in place. Borderless and
// exclusive fullscreen retain their separate SDL display-mode ownership.
bool CanResizeWindowed(HWND hwnd) noexcept {
  if(!hwnd || !IsWindow(hwnd) || IsIconic(hwnd) || IsZoomed(hwnd))return false;
  const auto style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE));
  return (style&WS_CAPTION)==WS_CAPTION && !(style&WS_CHILD);
}
std::optional<display::HostSize> CurrentMonitorPhysicalSize(HWND hwnd) noexcept {
  const auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
  MONITORINFOEXW info{};
  info.cbSize=sizeof(info);
  if(!monitor || !GetMonitorInfoW(monitor,reinterpret_cast<MONITORINFO*>(&info)))return {};
  DEVMODEW mode{};
  mode.dmSize=sizeof(mode);
  if(!EnumDisplaySettingsW(info.szDevice,ENUM_CURRENT_SETTINGS,&mode) ||
     (mode.dmFields&(DM_PELSWIDTH|DM_PELSHEIGHT))!=(DM_PELSWIDTH|DM_PELSHEIGHT) ||
     !mode.dmPelsWidth || !mode.dmPelsHeight ||
     !display::IsHostSizeSetting(mode.dmPelsWidth,mode.dmPelsHeight))return {};
  return display::HostSize{mode.dmPelsWidth,mode.dmPelsHeight};
}
bool ApplyNativePhysicalSize(HWND hwnd,display::HostSize configured) {
  if(!hwnd || !IsWindow(hwnd) || IsIconic(hwnd) ||
     !display::IsHostSizeSetting(configured.width,configured.height))return false;
  // Automatic desktop size is a real selectable live setting, not an
  // invalid zero-sized client. Keep 0x0 in the CVar and persisted TOML.
  const auto desktop=(!configured.width && !configured.height)?
      CurrentMonitorPhysicalSize(hwnd):std::optional<display::HostSize>{};
  const auto target=display::ResolveHostSize(configured,desktop.value_or(display::HostSize{}));
  if(!target)return false;
  const auto requested=*target;
  struct PhysicalResizePixels {
    DPI_AWARENESS_CONTEXT previous=SetThreadDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ~PhysicalResizePixels() noexcept {
      if(previous)SetThreadDpiAwarenessContext(previous);
    }
  } physical;
  if(!physical.previous)return false;
  RECT old{},client{};
  if(!GetWindowRect(hwnd,&old) || !GetClientRect(hwnd,&client))return false;
  const auto old_w=rex::cvar::Query<int32_t>("window_width");
  const auto old_h=rex::cvar::Query<int32_t>("window_height");
  const auto commit=[&]() {
    if(rex::cvar::SetFlagByName("window_width",std::to_string(configured.width)) &&
       rex::cvar::SetFlagByName("window_height",std::to_string(configured.height))) {
      REXLOG_INFO("[HULK/DISPLAY] live client {}x{}; setting {}x{}",
                  requested.width,requested.height,configured.width,configured.height);
      return true;
    }
    (void)rex::cvar::SetFlagByName("window_width",std::to_string(old_w));
    (void)rex::cvar::SetFlagByName("window_height",std::to_string(old_h));
    return false;
  };
  // No window mutation is necessary if the actual physical client already
  // matches the chosen mode. This also covers desktop borderless fullscreen
  // toggling between an explicit native size and the automatic desktop.
  if(client.right-client.left==LONG(requested.width) &&
     client.bottom-client.top==LONG(requested.height))return commit();
  // Never steal SDL's exclusive/borderless mode ownership or resize a
  // maximized window. Such differing modes still need a mode transition.
  if(!CanResizeWindowed(hwnd))return false;
  RECT bounds{0,0,LONG(requested.width),LONG(requested.height)};
  const auto dpi=GetDpiForWindow(hwnd);
  if(!dpi || !AdjustWindowRectExForDpi(&bounds,
      static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE)),GetMenu(hwnd)!=nullptr,
      static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),dpi))return false;
  // Keep the last presented pointer geometry invalid during WM_SIZE.
  g_presented_native_extent.store(0,std::memory_order_release);
  if(!SetWindowPos(hwnd,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,
                   SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))return false;
  const bool exact=GetClientRect(hwnd,&client) &&
      client.right-client.left==LONG(requested.width) &&
      client.bottom-client.top==LONG(requested.height);
  if(exact && commit())return true;
  // A constrained or rejected native resize must not report a fake
  // applied mode. Restore the previous physical client and runtime flags.
  (void)rex::cvar::SetFlagByName("window_width",std::to_string(old_w));
  (void)rex::cvar::SetFlagByName("window_height",std::to_string(old_h));
  (void)SetWindowPos(hwnd,nullptr,old.left,old.top,old.right-old.left,old.bottom-old.top,
                     SWP_NOZORDER|SWP_NOACTIVATE);
  return false;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if(const auto resize=NativeResizeMessage();resize && msg==resize) {
    // The message owns no guest pointer. Skip superseded requests and
    // acknowledge only the exact generation that actually reached Win32.
    if(hwnd==g_window.load(std::memory_order_acquire) &&
       wp>0 && uint64_t(wp)<=UINT32_MAX && lp>=0 && uint64_t(lp)<=UINT32_MAX) {
      const display::NativeResizeRequest::Ticket request{uint32_t(wp),uint32_t(lp)};
      const display::HostSize size{request.dimensions&0xffffu,request.dimensions>>16u};
      if(g_pending_native_resize.Pending(request)) {
        try {
          if(!display::IsHostSizeSetting(size.width,size.height) ||
             !ApplyNativePhysicalSize(hwnd,size))
            REXLOG_WARN("[HULK/DISPLAY] live window resize unavailable; saved mode requires restart");
        } catch (...) {
          REXLOG_WARN("[HULK/DISPLAY] live window resize failed");
        }
        g_pending_native_resize.Finish(request);
      }
    }
    return 0;
  }
  // Latch a physical attack click even when its release arrives before
  // the next authorized game button consumer. Double-click messages are
  // the second physical down, not a separate synthetic button.
  if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK)NativeInputQueueMouseButtonPress(input::MouseLeft);
  if(msg==WM_RBUTTONDOWN || msg==WM_RBUTTONDBLCLK)NativeInputQueueMouseButtonPress(input::MouseRight);
  if(msg==WM_MBUTTONDOWN || msg==WM_MBUTTONDBLCLK)NativeInputQueueMouseButtonPress(input::MouseMiddle);
  // Rearm on physical release even if no game poll occurs between clicks.
  if(msg==WM_LBUTTONUP)NativeInputMouseButtonReleased(input::MouseLeft);
  if(msg==WM_RBUTTONUP)NativeInputMouseButtonReleased(input::MouseRight);
  if(msg==WM_MBUTTONUP)NativeInputMouseButtonReleased(input::MouseMiddle);
  // HULK/WINDOW-FOCUS-RECAPTURE: never accumulate RawInput while Windows
  // owns focus (Alt+Tab, Print Screen tools, minimize). Restore the exact
  // prior capture state, not a forced mouse lock on every return.
  if (msg == WM_KILLFOCUS) NativeInputClearQueuedMenuPresses();
  if (msg == WM_ACTIVATEAPP) {
    if (!wp) {
      NativeInputClearQueuedMenuPresses();
      NativeInputConsumeEscape(false);
      g_restore_after_focus.store(NativeInputCapturing(), std::memory_order_release);
      NativeInputReleaseCapture();
      g_hidden = false;
      g_last_mouse = POINT{-100000, -100000};
    } else if (g_restore_after_focus.exchange(false, std::memory_order_acq_rel) &&
               !PcMenuIsOpen()) {
      NativeInputSetCapture(true);
    }
  }
  if (msg == WM_CLOSE) {
    // HULK/AUTO-GPU-213-EXIT: include Alt+F4 and normal window closes.
    ReportAutomaticGpuDiagnostics();
  }
  if (msg == WM_SIZE || msg == WM_DESTROY ||
      msg == WM_DPICHANGED || msg == WM_DISPLAYCHANGE)
    g_presented_native_extent.store(0,std::memory_order_release);
  if (msg == WM_DESTROY) {
    // HULK/AUTO-GPU-211: the Xbox guest can hard-exit without calling
    // IncredibleHulkApp::OnShutdown. Emit once while Win32/logging is live.
    // This does not wait on GPU fences or alter render/camera state.
    ReportAutomaticGpuDiagnostics();
    NativeInputClearQueuedMenuPresses();
    NativeInputConsumeEscape(false);
    NativeInputReleaseCapture();
    g_restore_after_focus = false;
    g_restore_after_menu = false;
  }
  // F10 opens PC settings. Outside the overlay, the game owns Escape.
  const bool key_down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
  if (wp == VK_ESCAPE && NativeInputEscapeConsumed()) {
    if (msg == WM_KEYUP || msg == WM_SYSKEYUP) NativeInputConsumeEscape(false);
    if (key_down || msg == WM_KEYUP || msg == WM_SYSKEYUP) return 0;
  }
  const bool close_with_escape = msg == WM_KEYDOWN && wp == VK_ESCAPE &&
                                 !(lp & (1L << 29)) && PcMenuIsOpen();
  if ((PcDebugOverlayEnabled() && key_down && wp == VK_F10) || close_with_escape) {
    if (lp & (1L << 30)) return 0;
    if (close_with_escape) NativeInputConsumeEscape(true);
    const bool opening = !PcMenuIsOpen();
    NativeInputClearQueuedMenuPresses();
    if (opening)
      g_restore_after_menu.store(NativeInputCapturing(), std::memory_order_release);
    PcMenuToggle();
    REXLOG_INFO("[HULK/PCMENU] shortcut={} message={} open={}",
                wp == VK_F10 ? "F10" : "Escape",
                msg == WM_SYSKEYDOWN ? "WM_SYSKEYDOWN" : "WM_KEYDOWN",
                PcMenuIsOpen());
    if (PcMenuIsOpen()) NativeInputReleaseCapture();
    // Closing (by F10, the Resume button, or the title-bar X) uses the same
    // GameWindowMenuClosed path; it recaptures only when previously captured.
    g_hidden = false;
    SetCursor(LoadCursorA(nullptr, IDC_ARROW));
    PostMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd),
                 MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    return 0;
  }
  if (PcDebugOverlayEnabled() && (msg == WM_KEYUP || msg == WM_SYSKEYUP) && wp == VK_F10)
    return 0;
  // Publish a single complete physical event, including the Escape pause
  // fallback, after host shortcuts are handled. Ignore repeats and Alt.
  if(msg == WM_KEYDOWN && !(lp & (1L << 29)) && !(lp & (1L << 30)))
    NativeInputQueueMenuKeyPress(static_cast<uint32_t>(wp));
  // F11 only produces a GPU verification report if the observer is active.
  // Log delivery without swallowing the SDK's own F11 bind.
  if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp == VK_F11 &&
      !(lp & (1L << 30))) {
#if defined(HULK_EOR_ONLY)
    REXLOG_INFO("[HULK/EOR-WIN32] F11 pressed; independent renderer, no compatibility observer");
#else
    REXLOG_INFO("[HULK/PCMENU] F11 pressed NativeX={} verify_only={}",
                rex::cvar::Query<bool>("native_x_renderer"),
                rex::cvar::Query<bool>("hulk_native_x_verify_only"));
#endif
  }
  if (msg == WM_INPUT && NativeInputCapturing() && !NativeInputMenuPointerActive() &&
      GetForegroundWindow() == hwnd) {
    // A mouse RAWINPUT packet has a fixed C ABI size; avoid a heap allocation
    // and a separate size-query syscall for every motion message on SDL's UI
    // thread. Oversize HID packets are not mouse packets and are ignored.
    RAWINPUT raw{};
    UINT size = sizeof(raw);
    const UINT received = GetRawInputData(
        reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER));
    // Do not read mouse fields from a short or truncated input message.
    if (received != UINT(-1) &&
        received >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) &&
        raw.header.dwType == RIM_TYPEMOUSE &&
        !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
      NativeInputRawMouse(raw.data.mouse.lLastX, raw.data.mouse.lLastY);
    }
  }
  // Native game capture must not hide ReXGlue's F4 settings cursor.
  // F4 opens the host overlay; F8 can recapture after leaving the overlay.
  if (msg == WM_KEYDOWN && !(lp & (1L << 30)) &&
      (wp == VK_F8 || wp == VK_F4)) {
    if (wp == VK_F4) NativeInputReleaseCapture();
    else NativeInputToggleCapture();
    if (!NativeInputCapturing()) {
      g_hidden = false;
      SetCursor(LoadCursorA(nullptr, IDC_ARROW));
    }
    PostMessageW(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd),
                 MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
  }
  if (msg == WM_MOUSEWHEEL && NativeInputCapturing() && !NativeInputMenuPointerActive()) {
    static int wheel_remainder = 0; // SDL window thread
    wheel_remainder += GET_WHEEL_DELTA_WPARAM(wp);
    const int steps = wheel_remainder / WHEEL_DELTA;
    wheel_remainder -= steps * WHEEL_DELTA;
    if (steps) NativeInputWheel(steps);
  }
  if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
    if(NativeInputMenuPointerActive()){SetCursor(LoadCursorA(nullptr,IDC_ARROW));return TRUE;}
    if (NativeInputCapturing() || (g_hidden && !NativeInputEnabled())) {
      SetCursor(nullptr);
      return TRUE;
    }
    if (NativeInputEnabled()) {
      SetCursor(LoadCursorA(nullptr, IDC_ARROW));
      return TRUE;
    }
  }
  if (msg == WM_MOUSEMOVE) {
    const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (std::abs(p.x - g_last_mouse.x) + std::abs(p.y - g_last_mouse.y) > 2 && g_last_mouse.x > -100000)
      g_hidden = false;  // the mouse is used again: Windows shows the cursor at the next WM_SETCURSOR
    g_last_mouse = p;
  }
  const WNDPROC previous = g_old_proc.load(std::memory_order_acquire);
  const auto result=previous ? CallWindowProcW(previous, hwnd, msg, wp, lp)
                             : DefWindowProcW(hwnd, msg, wp, lp);
  if(msg==WM_NCDESTROY) {
    // Do not carry a destroyed window or old subclass procedure into
    // the next game window. Clear only the identities this callback owns.
    HWND expected=hwnd;
    if(g_window.compare_exchange_strong(expected,nullptr,std::memory_order_acq_rel)) {
      g_pending_native_resize.Reset();
      g_old_proc.store(nullptr,std::memory_order_release);
    }
    expected=hwnd;
    g_renderer_window.compare_exchange_strong(expected,nullptr,std::memory_order_acq_rel);
  }
  return result;
}

#if !defined(HULK_EOR_ONLY)
BOOL CALLBACK FindOwnWindow(HWND hwnd, LPARAM out) {
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
  *reinterpret_cast<HWND*>(out) = hwnd;
  return FALSE;
}
#endif

void Attach() {
  HWND hwnd=g_renderer_window.load(std::memory_order_acquire);
#if !defined(HULK_EOR_ONLY)
  if(!hwnd)EnumWindows(&FindOwnWindow, LPARAM(&hwnd));
#endif
  DWORD process=0;
  if(!hwnd || !IsWindow(hwnd) || !GetWindowThreadProcessId(hwnd,&process) ||
     process!=GetCurrentProcessId())return;
  // The old fallback is intentionally absent from the independent build.
  // Input, menu pointer and resize must all address the actual swapchain.
  if(g_window.load(std::memory_order_acquire)==hwnd)return;
  // Publish the existing procedure BEFORE substituting the thunk: Windows
  // may deliver a focus/resize/Alt+Tab message on the UI thread between the
  // SetWindowLongPtrW call and our next instruction. A null old-proc caused
  // an unsafe callback in that race.
  const WNDPROC original = reinterpret_cast<WNDPROC>(
      GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
  if (!original || original == &WindowProc) return;
  g_old_proc.store(original, std::memory_order_release);
  SetLastError(0);
  const auto previous = reinterpret_cast<WNDPROC>(
      SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WindowProc)));
  if (!previous) {
    // Restore bookkeeping when subclass installation fails.
    g_old_proc.store(nullptr, std::memory_order_release);
    return;
  }
  g_old_proc.store(previous, std::memory_order_release);
  g_window = hwnd;
  NativeInputAttachWindow(hwnd);
  static const bool test_background = std::getenv("HULK_TEST_BACKGROUND") != nullptr;
  if (REXCVAR_GET(hulk_from_launcher) && !test_background) {
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    BringWindowToTop(hwnd);
  }
}

}  // namespace

void GameWindowRegisterNativeWindow(void* handle) noexcept {
  const HWND hwnd=static_cast<HWND>(handle);
  DWORD process=0;
  if(!hwnd || !IsWindow(hwnd) || !GetWindowThreadProcessId(hwnd,&process) ||
     process!=GetCurrentProcessId())return;
  g_renderer_window.store(hwnd,std::memory_order_release);
}
// Clear only the HWND installed by this startup attempt. A newer owner may
// already have registered another window; never clear that replacement.
void GameWindowUnregisterNativeWindow(void* handle) noexcept {
  const HWND hwnd=static_cast<HWND>(handle);
  if(!hwnd)return;
  auto expected=hwnd;
  (void)g_renderer_window.compare_exchange_strong(expected,nullptr,
      std::memory_order_acq_rel,std::memory_order_acquire);
}
bool GameWindowQueueResolution(std::string_view value) {
  const auto requested=display::ParseHostSize(value);
  const HWND hwnd=g_window.load(std::memory_order_acquire);
  DWORD process=0;
  if(!requested || !hwnd || !IsWindow(hwnd) || IsIconic(hwnd) ||
     !GetWindowThreadProcessId(hwnd,&process) || process!=GetCurrentProcessId())return false;
  const auto message=NativeResizeMessage();
  if(!message)return false;
  const auto request=g_pending_native_resize.Begin(requested->width,requested->height);
  if(hwnd!=g_window.load(std::memory_order_acquire) ||
     !PostMessageW(hwnd,message,WPARAM(request.generation),LPARAM(request.dimensions))) {
    g_pending_native_resize.Finish(request);
    return false;
  }
  return true;
}
bool GameWindowResolutionPending(std::string_view value) {
  const auto size=display::ParseHostSize(value);
  const HWND hwnd=g_window.load(std::memory_order_acquire);
  return size && hwnd && IsWindow(hwnd) &&
      g_pending_native_resize.PendingSize(size->width,size->height);
}
std::string GameWindowNextResolution(std::string_view current,bool forward) {
  const HWND hwnd=g_window.load(std::memory_order_acquire);
  DWORD process=0;
  if(!hwnd || !GetWindowThreadProcessId(hwnd,&process) || process!=GetCurrentProcessId())return {};
  const auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
  MONITORINFOEXW info{};
  info.cbSize=sizeof(info);
  if(!monitor || !GetMonitorInfoW(monitor,reinterpret_cast<MONITORINFO*>(&info)))return {};
  std::vector<display::HostSize> modes;
  // Include the actual desktop even when the driver omits it from its
  // indexed mode list (common on internal laptop panels).
  DEVMODEW desktop{};
  desktop.dmSize=sizeof(desktop);
  if(EnumDisplaySettingsW(info.szDevice,ENUM_CURRENT_SETTINGS,&desktop) &&
     (desktop.dmFields&(DM_PELSWIDTH|DM_PELSHEIGHT))==(DM_PELSWIDTH|DM_PELSHEIGHT))
    modes.push_back({desktop.dmPelsWidth,desktop.dmPelsHeight});
  // Win32 enumerates actual physical modes of the window's display,
  // not console resolution presets or DPI-virtualized client pixels.
  for(DWORD i=0;i<4096;++i) {
    DEVMODEW mode{};
    mode.dmSize=sizeof(mode);
    if(!EnumDisplaySettingsW(info.szDevice,i,&mode))break;
    if((mode.dmFields&(DM_PELSWIDTH|DM_PELSHEIGHT))==(DM_PELSWIDTH|DM_PELSHEIGHT))
      modes.push_back({mode.dmPelsWidth,mode.dmPelsHeight});
  }
  return display::NextHostDisplayMode(modes,current,forward);
}
void GameWindowPublishNativeViewport(uint32_t width,uint32_t height,
    uint32_t source_width,uint32_t source_height) noexcept {
  const bool valid=width && height && source_width && source_height &&
      width<=16384u && height<=16384u && source_width<=16384u && source_height<=16384u;
  const uint64_t packed=valid?(uint64_t(width)<<48)|(uint64_t(height)<<32)|
      (uint64_t(source_width)<<16)|source_height:0u;
  g_presented_native_extent.store(packed,std::memory_order_release);
}
bool GameWindowNativeMenuPointer(float& x,float& y) {
  const HWND hwnd=g_window.load(std::memory_order_acquire);
  if(!hwnd || GetForegroundWindow()!=hwnd || IsIconic(hwnd))return false;
  // Match the native Vulkan host's physical-pixel client queries on
  // a DPI-scaled Windows desktop. Restore the original input thread
  // context on every return, including a failed cursor/window query.
  struct PhysicalPointerPixels {
    DPI_AWARENESS_CONTEXT previous=SetThreadDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ~PhysicalPointerPixels() noexcept {
      if(previous)SetThreadDpiAwarenessContext(previous);
    }
  } physical;
  RECT rc{};POINT p{};
  if(!GetClientRect(hwnd,&rc) || !GetCursorPos(&p) || !ScreenToClient(hwnd,&p))return false;
  const auto w=rc.right-rc.left,h=rc.bottom-rc.top;
  if(w<=0 || h<=0)return false;
  const auto presented=g_presented_native_extent.load(std::memory_order_acquire);
  if(presented) {
    const auto hit=display::MapPresentedNativeMenuPoint(
        presented,{uint32_t(w),uint32_t(h)},p.x,p.y);
    if(!hit)return false;
    x=(*hit)[0];y=(*hit)[1];return true;
  }
#if defined(HULK_EOR_ONLY)
  // Native EoR has no compatibility presenter. Never query retired
  // renderer flags or infer a hit target before the first real Present.
  return false;
#else
  display::FitResult fit{};
  if(int64_t(w)*9==int64_t(h)*16) {
    fit.width=uint32_t(w);fit.height=uint32_t(h);fit.valid=true;
  } else if(rex::cvar::Query<bool>("native_x_renderer") &&
            !rex::cvar::Query<bool>("native_x_renderer_fill_screen") &&
            !rex::cvar::Query<bool>("hulk_eor_vulkan_replay")) {
    fit=display::FitOriginalPicture(uint32_t(w),uint32_t(h));
  }
  if(!fit.valid)return false;
  x=float(double(p.x)-fit.x)/float(fit.width);
  y=float(double(p.y)-fit.y)/float(fit.height);
  return true;
#endif
}
bool GameWindowRequestClose() {
  const HWND hwnd=g_window.load(std::memory_order_acquire);
  DWORD process=0;
  if(!hwnd || !GetWindowThreadProcessId(hwnd,&process) || process!=GetCurrentProcessId())return false;
  return PostMessageW(hwnd,WM_CLOSE,0,0)!=0;
}

void GameWindowMenuClosed() {
  // HULK/MENU-FOCUS-RECAPTURE: restore the previous capture regardless of
  // whether the menu was closed by F10, the Resume button, or the X.
  const bool restore = g_restore_after_menu.exchange(false, std::memory_order_acq_rel);
  const HWND hwnd = g_window.load(std::memory_order_acquire);
  if (restore && hwnd && IsWindow(hwnd) && GetForegroundWindow() == hwnd)
    NativeInputSetCapture(true);
}

// `pad_used`: a connected controller's buttons or sticks changed since the last poll.
void GameWindowTick(bool pad_used) {
  static uint32_t polls = 0;
  if (!g_window || !IsWindow(g_window)) {
    if (!IsWindow(g_window)) g_window = nullptr;
    if (++polls % 16 == 0) Attach();  // the window appears a little after the game starts polling
    return;
  }
  if (pad_used && !g_hidden &&
      (NativeInputCapturing() || !NativeInputEnabled())) {
    g_hidden = true;
    POINT p;
    HWND hwnd = g_window;
    if (GetCursorPos(&p) && WindowFromPoint(p) == hwnd)  // refresh the cursor now, if it is over the game
      PostMessageW(hwnd, WM_SETCURSOR, WPARAM(hwnd), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
  }
}
#else
void GameWindowTick(bool) {}
void GameWindowMenuClosed() {}
bool GameWindowRequestClose() {return false;}
bool GameWindowNativeMenuPointer(float&,float&) {return false;}
std::string GameWindowNextResolution(std::string_view,bool) {return {};}
bool GameWindowQueueResolution(std::string_view) {return false;}
bool GameWindowResolutionPending(std::string_view) {return false;}
#endif

// What the input hook passes: the state it saw last for slot `user`, and whether it changed.
bool PadChanged(uint32_t user, const uint8_t* state16) {
  static uint8_t last[4][12];
  static bool have[4];
  if (user >= 4) return false;
  // Buttons, triggers and both sticks (bytes 4..15 of XINPUT_STATE), ignoring small stick noise.
  bool changed = !have[user] || std::memcmp(last[user], state16 + 4, 4) != 0;
  for (int axis = 0; axis < 4 && !changed; ++axis) {
    const int16_t now = int16_t(state16[8 + axis * 2] << 8 | state16[9 + axis * 2]);
    const int16_t was = int16_t(last[user][4 + axis * 2] << 8 | last[user][5 + axis * 2]);
    changed = std::abs(int(now) - int(was)) > 6000;
  }
  std::memcpy(last[user], state16 + 4, 12);
  const bool first = !have[user];
  have[user] = true;
  return changed && !first;
}

}  // namespace hulk
