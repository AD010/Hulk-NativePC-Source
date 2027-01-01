#include "eor_native_pc_win32_window.h"

#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <limits>
#include <new>
#include <string_view>

namespace hulk::eor::win32 {
namespace {
constexpr wchar_t kWindowClassName[]=L"Hulk.NativePC.Win32Window.v1";
constexpr std::uint32_t kMaximumClientExtent=16384;
constexpr std::uint32_t kMinimumClientWidth=640;
constexpr std::uint32_t kMinimumClientHeight=480;
constexpr std::uint32_t kMouseLeft=1u<<0;
constexpr std::uint32_t kMouseRight=1u<<1;
constexpr std::uint32_t kMouseMiddle=1u<<2;
constexpr std::uint32_t kMouseX1=1u<<3;
constexpr std::uint32_t kMouseX2=1u<<4;

class ThreadDpiContext final {
 public:
  ThreadDpiContext() noexcept
      :previous_(SetThreadDpiAwarenessContext(
          DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {}
  ~ThreadDpiContext() noexcept {
    if(previous_)SetThreadDpiAwarenessContext(previous_);
  }
  [[nodiscard]] bool Active() const noexcept {return previous_!=nullptr;}
 private:
  DPI_AWARENESS_CONTEXT previous_=nullptr;
};

void SetKey(NativePcInputState& input,WPARAM key,bool down) noexcept {
  if(key>=256)return;
  const auto value=static_cast<std::uint32_t>(key);
  const auto mask=std::uint64_t{1}<<(value&63u);
  auto& word=input.keys[value>>6u];
  if(down)word|=mask;else word&=~mask;
}
void SetScanCode(NativePcInputState& input,std::uint32_t code,bool down) noexcept {
  if(code>=512u)return;
  const auto mask=std::uint64_t{1}<<(code&63u);
  auto& word=input.scan_codes[code>>6u];
  if(down)word|=mask;else word&=~mask;
}
void ClearInput(NativePcInputState& input) noexcept {
  input.keys.fill(0);
  input.scan_codes.fill(0);
  input.mouse_buttons=0;
}
bool ClipToClient(HWND hwnd) noexcept {
  RECT client{};
  if(!hwnd || !IsWindow(hwnd) || !GetClientRect(hwnd,&client) ||
     client.right<=client.left || client.bottom<=client.top)return false;
  POINT top_left{client.left,client.top};
  POINT bottom_right{client.right,client.bottom};
  if(!ClientToScreen(hwnd,&top_left) || !ClientToScreen(hwnd,&bottom_right))
    return false;
  const RECT clip{top_left.x,top_left.y,bottom_right.x,bottom_right.y};
  return ClipCursor(&clip)!=FALSE;
}
void UnregisterRawInput() noexcept {
  std::array<RAWINPUTDEVICE,2> devices{};
  devices[0].usUsagePage=0x01;
  devices[0].usUsage=0x02;
  devices[0].dwFlags=RIDEV_REMOVE;
  devices[0].hwndTarget=nullptr;
  devices[1].usUsagePage=0x01;
  devices[1].usUsage=0x06;
  devices[1].dwFlags=RIDEV_REMOVE;
  devices[1].hwndTarget=nullptr;
  (void)RegisterRawInputDevices(
      devices.data(),static_cast<UINT>(devices.size()),sizeof(RAWINPUTDEVICE));
}
bool SetWindowLongPtrChecked(HWND hwnd,int index,LONG_PTR value) noexcept {
  SetLastError(ERROR_SUCCESS);
  const auto previous=SetWindowLongPtrW(hwnd,index,value);
  return previous!=0 || GetLastError()==ERROR_SUCCESS;
}
bool RegisterWindowClass(HINSTANCE instance,std::string& reason) noexcept {
  WNDCLASSEXW wc{};
  wc.cbSize=sizeof(wc);
  wc.style=CS_HREDRAW|CS_VREDRAW|CS_OWNDC;
  wc.lpfnWndProc=&NativePcWin32Window::WindowProc;
  wc.hInstance=instance;
  // IDC_ARROW expands through MAKEINTRESOURCEA when UNICODE is not
  // defined. LoadCursorW requires the explicitly wide resource identifier.
  wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
  wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
  wc.lpszClassName=kWindowClassName;
  if(RegisterClassExW(&wc))return true;
  if(GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) {
    reason="RegisterClassExW failed";
    return false;
  }
  WNDCLASSEXW existing{};
  existing.cbSize=sizeof(existing);
  if(!GetClassInfoExW(instance,kWindowClassName,&existing) ||
     existing.lpfnWndProc!=&NativePcWin32Window::WindowProc) {
    reason="Existing NativePC window class has a different window procedure";
    return false;
  }
  return true;
}
} // namespace

struct NativePcWin32Window::State {
  std::atomic<std::uint32_t> references{1};
  std::atomic<HWND> hwnd{nullptr};
  std::atomic<bool> open{false};
  DWORD owner_thread=0;
  HINSTANCE instance=nullptr;
  NativePcWindowMetrics metrics{};
  NativePcInputState input{};
  std::int64_t raw_mouse_dx=0;
  std::int64_t raw_mouse_dy=0;
  std::int32_t wheel_delta=0;
  bool window_reference_attached=false;
  bool window_reference_released_by_callback=false;
  bool raw_input_registered=false;
  bool mouse_captured=false;
  DPI_AWARENESS_CONTEXT previous_dpi_context=nullptr;
  bool dpi_context_installed=false;
  bool tracking_mouse=false;
  bool fullscreen=false;
  bool resizable=true;
  DWORD windowed_style=WS_OVERLAPPEDWINDOW;
  DWORD windowed_ex_style=WS_EX_APPWINDOW;
  WINDOWPLACEMENT windowed_placement{sizeof(WINDOWPLACEMENT)};
  std::wstring title=L"The Incredible Hulk";
};

NativePcWin32Window::~NativePcWin32Window() noexcept {Shutdown();}

void NativePcWin32Window::AddReference(State* state) noexcept {
  if(state)state->references.fetch_add(1,std::memory_order_relaxed);
}
void NativePcWin32Window::ReleaseReference(State* state) noexcept {
  if(state && state->references.fetch_sub(1,std::memory_order_acq_rel)==1)
    delete state;
}

bool NativePcWin32Window::IsOwnerThread() const noexcept {
  return state_ && state_->owner_thread==GetCurrentThreadId();
}

bool NativePcWin32Window::Create(const NativePcWindowDesc& desc) noexcept {
  if(state_) {
    failure_reason_="NativePC Win32 window is already created";
    return false;
  }
  if(desc.title.empty() || desc.client_width<kMinimumClientWidth ||
     desc.client_height<kMinimumClientHeight ||
     desc.client_width>kMaximumClientExtent ||
     desc.client_height>kMaximumClientExtent) {
    failure_reason_="NativePC window title or physical client dimensions are invalid";
    return false;
  }

  auto* state=new(std::nothrow) State();
  if(!state) {
    failure_reason_="NativePC window state allocation failed";
    return false;
  }
  state->owner_thread=GetCurrentThreadId();
  state->instance=GetModuleHandleW(nullptr);
  state->title=desc.title;
  state->resizable=desc.resizable;
  state->metrics.dpi=96;
  state_=state;

  // Keep the creating thread Per-Monitor-V2 for the entire HWND
  // lifetime. Restoring immediately after CreateWindowEx would virtualize
  // WM_SIZE/GetClientRect coordinates again when the message loop resumes.
  state->previous_dpi_context=SetThreadDpiAwarenessContext(
      DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if(!state->previous_dpi_context) {
    failure_reason_="Per-Monitor-V2 thread DPI awareness is unavailable";
    Shutdown();
    return false;
  }
  state->dpi_context_installed=true;
  if(!RegisterWindowClass(state->instance,failure_reason_)) {
    Shutdown();
    return false;
  }

  state->windowed_style=WS_OVERLAPPEDWINDOW;
  if(!desc.resizable)
    state->windowed_style&=~(WS_THICKFRAME|WS_MAXIMIZEBOX);
  state->windowed_ex_style=WS_EX_APPWINDOW;
  const auto dpi=GetDpiForSystem();
  state->metrics.dpi=dpi?dpi:96u;

  RECT bounds{0,0,static_cast<LONG>(desc.client_width),
                    static_cast<LONG>(desc.client_height)};
  if(!AdjustWindowRectExForDpi(&bounds,state->windowed_style,FALSE,
                               state->windowed_ex_style,state->metrics.dpi)) {
    failure_reason_="AdjustWindowRectExForDpi failed for the requested physical client size";
    Shutdown();
    return false;
  }

  // CW_USEDEFAULT can make Windows ignore nWidth/nHeight for a top-level
  // window and select a default size. Use an explicit position in the
  // primary display's work area so the requested physical size is honored.
  MONITORINFO monitor_info{};
  monitor_info.cbSize=sizeof(monitor_info);
  const auto primary_monitor=MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY);
  if(!primary_monitor || !GetMonitorInfoW(primary_monitor,&monitor_info)) {
    failure_reason_="GetMonitorInfoW failed for the primary display";
    Shutdown();
    return false;
  }
  const LONG outer_width=bounds.right-bounds.left;
  const LONG outer_height=bounds.bottom-bounds.top;
  const LONG work_width=(std::max)(0L,monitor_info.rcWork.right-monitor_info.rcWork.left);
  const LONG work_height=(std::max)(0L,monitor_info.rcWork.bottom-monitor_info.rcWork.top);
  const LONG window_x=monitor_info.rcWork.left+(work_width-outer_width)/2;
  const LONG window_y=monitor_info.rcWork.top+(work_height-outer_height)/2;

  AddReference(state); // The HWND owns a reference until WM_NCDESTROY.
  const DWORD style=state->windowed_style;
  HWND hwnd=CreateWindowExW(
      state->windowed_ex_style,kWindowClassName,state->title.c_str(),style,
      window_x,window_y,outer_width,outer_height,
      nullptr,nullptr,state->instance,state);
  if(!hwnd) {
    // If WM_NCDESTROY already ran it released this reference and cleared the
    // attachment bit. Otherwise CreateWindowExW failed before the HWND took
    // ownership, so retire that reference here before dropping the owner.
    if(!state->window_reference_released_by_callback) {
      state->window_reference_attached=false;
      ReleaseReference(state);
    }
    failure_reason_="CreateWindowExW failed for the NativePC game window";
    Shutdown();
    return false;
  }
  state->hwnd.store(hwnd,std::memory_order_release);
  state->open.store(true,std::memory_order_release);

  // GetDpiForSystem() above is only a pre-creation estimate. Recompute the
  // non-client frame using the DPI Windows actually assigned to this HWND.
  const auto hwnd_dpi=GetDpiForWindow(hwnd);
  RECT hwnd_bounds{0,0,static_cast<LONG>(desc.client_width),
                        static_cast<LONG>(desc.client_height)};
  if(!hwnd_dpi ||
     !AdjustWindowRectExForDpi(&hwnd_bounds,state->windowed_style,FALSE,
                               state->windowed_ex_style,hwnd_dpi)) {
    failure_reason_="AdjustWindowRectExForDpi failed for the created HWND DPI";
    Shutdown();
    return false;
  }
  RECT current_window{};
  if(!GetWindowRect(hwnd,&current_window) ||
     !SetWindowPos(hwnd,nullptr,current_window.left,current_window.top,
         hwnd_bounds.right-hwnd_bounds.left,hwnd_bounds.bottom-hwnd_bounds.top,
         SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED)) {
    failure_reason_="SetWindowPos failed while applying physical client dimensions";
    Shutdown();
    return false;
  }
  UpdateClientMetrics(*state);
  if(state->metrics.client_width!=desc.client_width ||
     state->metrics.client_height!=desc.client_height) {
    failure_reason_=
        "NativePC initial client size mismatch at HWND DPI "+
        std::to_string(hwnd_dpi)+": got "+
        std::to_string(state->metrics.client_width)+"x"+
        std::to_string(state->metrics.client_height)+", requested "+
        std::to_string(desc.client_width)+"x"+
        std::to_string(desc.client_height);
    Shutdown();
    return false;
  }

  state->windowed_placement.length=sizeof(WINDOWPLACEMENT);
  if(!GetWindowPlacement(hwnd,&state->windowed_placement)) {
    failure_reason_="GetWindowPlacement failed after initial physical client sizing";
    Shutdown();
    return false;
  }
  std::array<RAWINPUTDEVICE,2> raw_devices{};
  // Usage page 1 / usage 2: relative mouse. Usage 6: physical keyboard.
  // Input is delivered only to the active game window; no background sink.
  raw_devices[0].usUsagePage=0x01;
  raw_devices[0].usUsage=0x02;
  raw_devices[0].dwFlags=RIDEV_DEVNOTIFY;
  raw_devices[0].hwndTarget=hwnd;
  raw_devices[1].usUsagePage=0x01;
  raw_devices[1].usUsage=0x06;
  raw_devices[1].dwFlags=RIDEV_DEVNOTIFY;
  raw_devices[1].hwndTarget=hwnd;
  state->raw_input_registered=RegisterRawInputDevices(
      raw_devices.data(),static_cast<UINT>(raw_devices.size()),
      sizeof(RAWINPUTDEVICE))!=FALSE;
  if(!state->raw_input_registered) {
    failure_reason_="RegisterRawInputDevices failed for the NativePC mouse/keyboard";
    Shutdown();
    return false;
  }
  if(desc.visible) {
    ShowWindow(hwnd,SW_SHOWNORMAL);
    UpdateWindow(hwnd);
  }
  // Showing may synchronously send WM_SIZE/WM_DPICHANGED. Publish a fresh
  // physical client rectangle only after that transition has completed.
  UpdateClientMetrics(*state);
  if(state->metrics.client_width!=desc.client_width ||
     state->metrics.client_height!=desc.client_height) {
    failure_reason_="NativePC physical client size changed while showing the window";
    Shutdown();
    return false;
  }
  failure_reason_.clear();
  return true;
}

void NativePcWin32Window::UpdateClientMetrics(State& state) noexcept {
  const auto hwnd=state.hwnd.load(std::memory_order_acquire);
  if(!hwnd || !IsWindow(hwnd))return;
  RECT client{};
  if(!GetClientRect(hwnd,&client))return;
  state.metrics.client_width=static_cast<std::uint32_t>(
      (std::max)(0L,client.right-client.left));
  state.metrics.client_height=static_cast<std::uint32_t>(
      (std::max)(0L,client.bottom-client.top));
  const auto dpi=GetDpiForWindow(hwnd);
  if(dpi)state.metrics.dpi=dpi;
  state.metrics.focused=GetFocus()==hwnd;
  state.metrics.minimized=IsIconic(hwnd)!=FALSE;
  state.metrics.fullscreen=state.fullscreen;
  state.metrics.open=state.open.load(std::memory_order_acquire);
}

LRESULT CALLBACK NativePcWin32Window::WindowProc(
    HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam) noexcept {
  auto* state=reinterpret_cast<State*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
  if(message==WM_NCCREATE) {
    const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lparam);
    state=static_cast<State*>(create?create->lpCreateParams:nullptr);
    if(!state)return FALSE;
    SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
    state->hwnd.store(hwnd,std::memory_order_release);
    state->window_reference_attached=true;
  }
  if(!state)return DefWindowProcW(hwnd,message,wparam,lparam);

  switch(message) {
    case WM_SIZE:
      state->metrics.minimized=(wparam==SIZE_MINIMIZED);
      UpdateClientMetrics(*state);
      if(wparam==SIZE_MINIMIZED && state->mouse_captured) {
        ClipCursor(nullptr);
        state->mouse_captured=false;
        if(GetCapture()==hwnd)ReleaseCapture();
      } else if(state->mouse_captured && !ClipToClient(hwnd)) {
        ClipCursor(nullptr);
        state->mouse_captured=false;
        if(GetCapture()==hwnd)ReleaseCapture();
      }
      return 0;
    case WM_MOVE:
      if(state->mouse_captured && !ClipToClient(hwnd)) {
        ClipCursor(nullptr);
        state->mouse_captured=false;
        if(GetCapture()==hwnd)ReleaseCapture();
      }
      return 0;
    case WM_DPICHANGED: {
      const auto new_dpi=HIWORD(wparam);
      if(new_dpi)state->metrics.dpi=new_dpi;
      const auto* suggested=reinterpret_cast<const RECT*>(lparam);
      if(suggested && !state->fullscreen) {
        RECT bounds{0,0,static_cast<LONG>(state->metrics.client_width),
                          static_cast<LONG>(state->metrics.client_height)};
        const auto style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE));
        const auto ex_style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE));
        if(AdjustWindowRectExForDpi(&bounds,style,FALSE,ex_style,new_dpi)) {
          SetWindowPos(hwnd,nullptr,suggested->left,suggested->top,
              bounds.right-bounds.left,bounds.bottom-bounds.top,
              SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
        } else {
          SetWindowPos(hwnd,nullptr,suggested->left,suggested->top,
              suggested->right-suggested->left,suggested->bottom-suggested->top,
              SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
        }
      }
      UpdateClientMetrics(*state);
      return 0;
    }
    case WM_SETFOCUS:
      state->metrics.focused=true;
      return 0;
    case WM_KILLFOCUS:
      state->metrics.focused=false;
      // A background game must not retain a desktop-wide pointer clip or
      // capture. Release both before clearing all logical key/button state.
      ClipCursor(nullptr);
      state->mouse_captured=false;
      if(GetCapture()==hwnd)ReleaseCapture();
      ClearInput(state->input);
      return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
      SetKey(state->input,wparam,true);
      if(message==WM_SYSKEYDOWN && wparam==VK_RETURN && (lparam&(1LL<<29))) {
        ApplyFullscreen(*state,!state->fullscreen);
        return 0;
      }
      break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
      SetKey(state->input,wparam,false);
      break;
    case WM_MOUSEMOVE:
      state->input.mouse_x=GET_X_LPARAM(lparam);
      state->input.mouse_y=GET_Y_LPARAM(lparam);
      if(!state->tracking_mouse) {
        TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT),TME_LEAVE,hwnd,0};
        state->tracking_mouse=TrackMouseEvent(&tracking)!=FALSE;
      }
      break;
    case WM_MOUSELEAVE:
      state->tracking_mouse=false;
      break;
    case WM_MOUSEWHEEL: {
      const auto delta=GET_WHEEL_DELTA_WPARAM(wparam);
      const auto sum=static_cast<std::int64_t>(state->wheel_delta)+delta;
      state->wheel_delta=static_cast<std::int32_t>(std::clamp<std::int64_t>(
          sum,std::numeric_limits<std::int32_t>::min(),
          std::numeric_limits<std::int32_t>::max()));
      return 0;
    }
    case WM_LBUTTONDOWN:
      state->input.mouse_buttons|=kMouseLeft;
      if(!state->mouse_captured)SetCapture(hwnd);
      return 0;
    case WM_LBUTTONUP:
      state->input.mouse_buttons&=~kMouseLeft;
      if(!state->input.mouse_buttons && !state->mouse_captured)ReleaseCapture();
      return 0;
    case WM_RBUTTONDOWN:
      state->input.mouse_buttons|=kMouseRight;
      if(!state->mouse_captured)SetCapture(hwnd);
      return 0;
    case WM_RBUTTONUP:
      state->input.mouse_buttons&=~kMouseRight;
      if(!state->input.mouse_buttons && !state->mouse_captured)ReleaseCapture();
      return 0;
    case WM_MBUTTONDOWN:
      state->input.mouse_buttons|=kMouseMiddle;
      if(!state->mouse_captured)SetCapture(hwnd);
      return 0;
    case WM_MBUTTONUP:
      state->input.mouse_buttons&=~kMouseMiddle;
      if(!state->input.mouse_buttons && !state->mouse_captured)ReleaseCapture();
      return 0;
    case WM_XBUTTONDOWN:
      state->input.mouse_buttons|=(HIWORD(wparam)==XBUTTON1?kMouseX1:kMouseX2);
      if(!state->mouse_captured)SetCapture(hwnd);
      return TRUE;
    case WM_XBUTTONUP:
      state->input.mouse_buttons&=~(HIWORD(wparam)==XBUTTON1?kMouseX1:kMouseX2);
      if(!state->input.mouse_buttons && !state->mouse_captured)ReleaseCapture();
      return TRUE;
    case WM_CAPTURECHANGED:
      if(reinterpret_cast<HWND>(lparam)!=hwnd) {
        state->input.mouse_buttons=0;
        if(state->mouse_captured) {
          ClipCursor(nullptr);
          state->mouse_captured=false;
        }
      }
      return 0;
    case WM_GETMINMAXINFO:
      if(state->resizable && !state->fullscreen) {
        auto* limits=reinterpret_cast<MINMAXINFO*>(lparam);
        RECT minimum{0,0,static_cast<LONG>(kMinimumClientWidth),
                          static_cast<LONG>(kMinimumClientHeight)};
        RECT maximum{0,0,static_cast<LONG>(kMaximumClientExtent),
                          static_cast<LONG>(kMaximumClientExtent)};
        const auto style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE));
        const auto ex_style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE));
        const auto dpi=GetDpiForWindow(hwnd);
        const auto window_dpi=dpi?dpi:96u;
        if(AdjustWindowRectExForDpi(&minimum,style,FALSE,ex_style,window_dpi)) {
          limits->ptMinTrackSize.x=minimum.right-minimum.left;
          limits->ptMinTrackSize.y=minimum.bottom-minimum.top;
        }
        // The system's default maximum track size is the current work area.
        // That silently clamps a 1280x720 client to the 1024-wide virtual
        // desktop used by some headless Windows runners (and prevents the
        // game's supported high-resolution window sizes). Keep the logical
        // maximum explicit and let Windows position the oversized window;
        // fullscreen/maximize still use the monitor work area normally.
        if(AdjustWindowRectExForDpi(&maximum,style,FALSE,ex_style,window_dpi)) {
          limits->ptMaxTrackSize.x=maximum.right-maximum.left;
          limits->ptMaxTrackSize.y=maximum.bottom-maximum.top;
        }
        return 0;
      }
      break;
    case WM_INPUT: {
      RAWINPUT input{};
      UINT size=sizeof(input);
      const auto read=GetRawInputData(
          reinterpret_cast<HRAWINPUT>(lparam),RID_INPUT,
          &input,&size,sizeof(RAWINPUTHEADER));
      if(read==size) {
        if(input.header.dwType==RIM_TYPEMOUSE &&
           !(input.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)) {
          state->raw_mouse_dx+=input.data.mouse.lLastX;
          state->raw_mouse_dy+=input.data.mouse.lLastY;
        } else if(input.header.dwType==RIM_TYPEKEYBOARD) {
          const auto& key=input.data.keyboard;
          std::uint32_t scan=key.MakeCode&0x7Fu;
          if(key.Flags&RI_KEY_E0)scan|=0x80u;
          if(key.Flags&RI_KEY_E1)scan|=0x100u;
          const bool down=(key.Flags&RI_KEY_BREAK)==0;
          SetScanCode(state->input,scan,down);
        }
      }
      return DefWindowProcW(hwnd,message,wparam,lparam);
    }
    case WM_CLOSE:
      state->open.store(false,std::memory_order_release);
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      state->open.store(false,std::memory_order_release);
      state->metrics.open=false;
      PostQuitMessage(0);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_NCDESTROY: {
      if(state->mouse_captured)ClipCursor(nullptr);
      state->mouse_captured=false;
      if(state->raw_input_registered) {
        UnregisterRawInput();
        state->raw_input_registered=false;
      }
      SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
      state->hwnd.store(nullptr,std::memory_order_release);
      state->open.store(false,std::memory_order_release);
      state->metrics.open=false;
      const auto result=DefWindowProcW(hwnd,message,wparam,lparam);
      // WM_NCDESTROY runs on the owner thread even when Shutdown was
      // requested elsewhere. Restore that thread's prior DPI context only
      // after Windows has fully detached this HWND.
      if(state->dpi_context_installed) {
        SetThreadDpiAwarenessContext(state->previous_dpi_context);
        state->previous_dpi_context=nullptr;
        state->dpi_context_installed=false;
      }
      if(state->window_reference_attached) {
        state->window_reference_attached=false;
        state->window_reference_released_by_callback=true;
        ReleaseReference(state);
      }
      return result;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd,message,wparam,lparam);
}

bool NativePcWin32Window::PumpMessages() noexcept {
  if(!state_ || !IsOwnerThread())return false;
  MSG message{};
  while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
    if(message.message==WM_QUIT) {
      state_->open.store(false,std::memory_order_release);
      state_->metrics.open=false;
      break;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  UpdateClientMetrics(*state_);
  return state_->open.load(std::memory_order_acquire);
}

bool NativePcWin32Window::WaitAndPump(std::uint32_t timeout_ms) noexcept {
  if(!state_ || !IsOwnerThread())return false;
  const auto result=MsgWaitForMultipleObjectsEx(
      0,nullptr,timeout_ms,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
  if(result==WAIT_FAILED) {
    failure_reason_="MsgWaitForMultipleObjectsEx failed";
    return false;
  }
  return PumpMessages();
}

bool NativePcWin32Window::ResizeClient(
    std::uint32_t width,std::uint32_t height) noexcept {
  if(!state_ || !IsOwnerThread() || state_->fullscreen ||
     width<kMinimumClientWidth || height<kMinimumClientHeight ||
     width>kMaximumClientExtent || height>kMaximumClientExtent) {
    failure_reason_="ResizeClient rejected invalid size, owner thread or fullscreen state";
    return false;
  }
  const auto hwnd=state_->hwnd.load(std::memory_order_acquire);
  if(!hwnd || !IsWindow(hwnd))return false;
  ThreadDpiContext dpi_scope;
  if(!dpi_scope.Active())return false;
  RECT bounds{0,0,static_cast<LONG>(width),static_cast<LONG>(height)};
  const auto style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE));
  const auto ex_style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE));
  const auto dpi=GetDpiForWindow(hwnd);
  if(!AdjustWindowRectExForDpi(&bounds,style,FALSE,ex_style,dpi?dpi:96u))return false;
  RECT current{};
  if(!GetWindowRect(hwnd,&current))return false;
  if(!SetWindowPos(hwnd,nullptr,current.left,current.top,
      bounds.right-bounds.left,bounds.bottom-bounds.top,
      SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))return false;
  UpdateClientMetrics(*state_);
  return state_->metrics.client_width==width &&
         state_->metrics.client_height==height;
}

bool NativePcWin32Window::SetMouseCapture(bool enabled) noexcept {
  if(!state_ || !IsOwnerThread()) {
    failure_reason_="SetMouseCapture must run on the window owner thread";
    return false;
  }
  auto& state=*state_;
  const auto hwnd=state.hwnd.load(std::memory_order_acquire);
  if(!hwnd || !IsWindow(hwnd)) {
    failure_reason_="SetMouseCapture requires an active NativePC window";
    return false;
  }
  if(enabled && (GetForegroundWindow()!=hwnd || !state.metrics.focused)) {
    failure_reason_="SetMouseCapture requires the focused foreground NativePC window";
    return false;
  }
  if(state.mouse_captured==enabled)return true;
  if(enabled) {
    ThreadDpiContext dpi_scope;
    if(!dpi_scope.Active())return false;
    if(!ClipToClient(hwnd)) {
      failure_reason_="ClipCursor failed while capturing the NativePC pointer";
      return false;
    }
    SetCapture(hwnd);
    if(GetCapture()!=hwnd) {
      ClipCursor(nullptr);
      failure_reason_="SetCapture failed while capturing the NativePC pointer";
      return false;
    }
    state.mouse_captured=true;
  } else {
    ClipCursor(nullptr);
    state.mouse_captured=false;
    if(GetCapture()==hwnd) {
      state.input.mouse_buttons=0;
      ReleaseCapture();
    }
  }
  failure_reason_.clear();
  return true;
}

bool NativePcWin32Window::ApplyFullscreen(State& state,bool enabled) noexcept {
  if(state.fullscreen==enabled)return true;
  const auto hwnd=state.hwnd.load(std::memory_order_acquire);
  if(!hwnd || !IsWindow(hwnd))return false;
  ThreadDpiContext dpi_scope;
  if(!dpi_scope.Active())return false;

  RECT prior_rect{};
  if(!GetWindowRect(hwnd,&prior_rect))return false;
  const auto prior_style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_STYLE));
  const auto prior_ex_style=static_cast<DWORD>(GetWindowLongPtrW(hwnd,GWL_EXSTYLE));
  const auto restore_prior_frame=[&]() noexcept {
    (void)SetWindowLongPtrChecked(hwnd,GWL_STYLE,prior_style);
    (void)SetWindowLongPtrChecked(hwnd,GWL_EXSTYLE,prior_ex_style);
    (void)SetWindowPos(hwnd,nullptr,prior_rect.left,prior_rect.top,
        prior_rect.right-prior_rect.left,prior_rect.bottom-prior_rect.top,
        SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
  };

  if(enabled) {
    state.windowed_style=prior_style;
    state.windowed_ex_style=prior_ex_style;
    state.windowed_placement.length=sizeof(WINDOWPLACEMENT);
    if(!GetWindowPlacement(hwnd,&state.windowed_placement))return false;
    const auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(MONITORINFO)};
    if(!monitor || !GetMonitorInfoW(monitor,&info))return false;

    const auto style=(prior_style&~WS_OVERLAPPEDWINDOW)|WS_POPUP;
    const auto ex_style=prior_ex_style&~WS_EX_WINDOWEDGE;
    if(!SetWindowLongPtrChecked(hwnd,GWL_STYLE,style) ||
       !SetWindowLongPtrChecked(hwnd,GWL_EXSTYLE,ex_style) ||
       !SetWindowPos(hwnd,HWND_TOP,info.rcMonitor.left,info.rcMonitor.top,
          info.rcMonitor.right-info.rcMonitor.left,
          info.rcMonitor.bottom-info.rcMonitor.top,
          SWP_FRAMECHANGED|SWP_NOOWNERZORDER|SWP_NOACTIVATE)) {
      restore_prior_frame();
      return false;
    }
    state.fullscreen=true;
  } else {
    const auto placement=state.windowed_placement;
    if(!placement.length ||
       !SetWindowLongPtrChecked(hwnd,GWL_STYLE,state.windowed_style) ||
       !SetWindowLongPtrChecked(hwnd,GWL_EXSTYLE,state.windowed_ex_style) ||
       !SetWindowPlacement(hwnd,&state.windowed_placement) ||
       !SetWindowPos(hwnd,nullptr,0,0,0,0,
          SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER|
          SWP_NOACTIVATE|SWP_FRAMECHANGED)) {
      restore_prior_frame();
      return false;
    }
    state.fullscreen=false;
  }

  state.metrics.fullscreen=state.fullscreen;
  UpdateClientMetrics(state);
  if(state.mouse_captured && !ClipToClient(hwnd)) {
    ClipCursor(nullptr);
    state.mouse_captured=false;
    if(GetCapture()==hwnd)ReleaseCapture();
    return false;
  }
  return true;
}

bool NativePcWin32Window::SetFullscreen(bool enabled) noexcept {
  if(!state_ || !IsOwnerThread()) {
    failure_reason_="SetFullscreen must run on the window owner thread";
    return false;
  }
  const bool ok=ApplyFullscreen(*state_,enabled);
  if(!ok)failure_reason_="NativePC borderless fullscreen transition failed";
  else failure_reason_.clear();
  return ok;
}
bool NativePcWin32Window::ToggleFullscreen() noexcept {
  return SetFullscreen(!state_ || !state_->fullscreen);
}

bool NativePcWin32Window::SetTitle(const std::wstring& title) noexcept {
  if(!state_ || !IsOwnerThread() || title.empty())return false;
  const auto hwnd=state_->hwnd.load(std::memory_order_acquire);
  if(!hwnd || !SetWindowTextW(hwnd,title.c_str()))return false;
  state_->title=title;
  return true;
}

void NativePcWin32Window::ConsumeRawMouseDelta(
    std::int64_t& dx,std::int64_t& dy) noexcept {
  dx=dy=0;
  if(!state_ || !IsOwnerThread())return;
  dx=std::exchange(state_->raw_mouse_dx,0);
  dy=std::exchange(state_->raw_mouse_dy,0);
}
std::int32_t NativePcWin32Window::ConsumeWheelDelta() noexcept {
  if(!state_ || !IsOwnerThread())return 0;
  return std::exchange(state_->wheel_delta,0);
}
void* NativePcWin32Window::NativeHandle() const noexcept {
  return state_?state_->hwnd.load(std::memory_order_acquire):nullptr;
}
NativePcWindowMetrics NativePcWin32Window::Metrics() const noexcept {
  if(!state_ || !IsOwnerThread())return {};
  return state_->metrics;
}
NativePcInputState NativePcWin32Window::Input() const noexcept {
  if(!state_ || !IsOwnerThread())return {};
  return state_->input;
}
bool NativePcWin32Window::IsOpen() const noexcept {
  return state_ && state_->open.load(std::memory_order_acquire);
}
void NativePcWin32Window::Shutdown() noexcept {
  auto* state=state_;
  if(!state)return;
  state_=nullptr;
  const auto hwnd=state->hwnd.load(std::memory_order_acquire);
  if(hwnd && IsWindow(hwnd)) {
    if(state->owner_thread==GetCurrentThreadId()) {
      if(state->mouse_captured)ClipCursor(nullptr);
      state->mouse_captured=false;
      DestroyWindow(hwnd);
    } else {
      PostMessageW(hwnd,WM_CLOSE,0,0);
    }
  } else if(state->dpi_context_installed &&
            state->owner_thread==GetCurrentThreadId()) {
    SetThreadDpiAwarenessContext(state->previous_dpi_context);
    state->previous_dpi_context=nullptr;
    state->dpi_context_installed=false;
  }
  ReleaseReference(state);
}

} // namespace hulk::eor::win32
