#pragma once
// Independent NativePC Win32 window owner. No SDL, ReXGlue, XDK or guest HWND
// is required. All client sizes and mouse coordinates are physical pixels.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace hulk::eor::win32 {

struct NativePcWindowDesc {
  std::wstring title=L"The Incredible Hulk";
  std::uint32_t client_width=1280;
  std::uint32_t client_height=720;
  bool resizable=true;
  bool visible=true;
};

struct NativePcWindowMetrics {
  std::uint32_t client_width=0;
  std::uint32_t client_height=0;
  std::uint32_t dpi=96;
  bool focused=false;
  bool minimized=false;
  bool fullscreen=false;
  bool open=false;
};

struct NativePcInputState {
  std::array<std::uint64_t,4> keys{};
  std::array<std::uint64_t,8> scan_codes{};
  std::uint32_t mouse_buttons=0;
  std::int32_t mouse_x=0;
  std::int32_t mouse_y=0;
};

class NativePcWin32Window final {
 public:
  NativePcWin32Window() noexcept=default;
  ~NativePcWin32Window() noexcept;
  NativePcWin32Window(const NativePcWin32Window&)=delete;
  NativePcWin32Window& operator=(const NativePcWin32Window&)=delete;
  NativePcWin32Window(NativePcWin32Window&&)=delete;
  NativePcWin32Window& operator=(NativePcWin32Window&&)=delete;

  // Create and all message/resize/fullscreen calls are owned by the creating
  // thread. Shutdown may be requested from another thread; HWND state remains
  // alive until its WM_NCDESTROY callback releases the window reference.
  [[nodiscard]] bool Create(const NativePcWindowDesc& desc={}) noexcept;
  [[nodiscard]] bool PumpMessages() noexcept;
  [[nodiscard]] bool WaitAndPump(std::uint32_t timeout_ms) noexcept;
  void Shutdown() noexcept;

  [[nodiscard]] bool ResizeClient(std::uint32_t width,
                                  std::uint32_t height) noexcept;
  [[nodiscard]] bool SetMouseCapture(bool enabled) noexcept;
  [[nodiscard]] bool SetFullscreen(bool enabled) noexcept;
  [[nodiscard]] bool ToggleFullscreen() noexcept;
  [[nodiscard]] bool SetTitle(const std::wstring& title) noexcept;

  [[nodiscard]] void* NativeHandle() const noexcept;
  [[nodiscard]] NativePcWindowMetrics Metrics() const noexcept;
  [[nodiscard]] NativePcInputState Input() const noexcept;
  void ConsumeRawMouseDelta(std::int64_t& dx,std::int64_t& dy) noexcept;
  [[nodiscard]] std::int32_t ConsumeWheelDelta() noexcept;
  [[nodiscard]] bool IsOpen() const noexcept;
  [[nodiscard]] const std::string& FailureReason() const noexcept {
    return failure_reason_;
  }

 public:
  // Win32 callback entry; exposed only so the process-wide class registrar can
  // bind the real WndProc without a global/static singleton.
  static LRESULT CALLBACK WindowProc(HWND hwnd,UINT message,
                                     WPARAM wparam,LPARAM lparam) noexcept;

 private:
  struct State;
  State* state_=nullptr;
  std::string failure_reason_;

  static void AddReference(State* state) noexcept;
  static void ReleaseReference(State* state) noexcept;
  static bool ApplyFullscreen(State& state,bool enabled) noexcept;
  static void UpdateClientMetrics(State& state) noexcept;
  [[nodiscard]] bool IsOwnerThread() const noexcept;
};

} // namespace hulk::eor::win32
