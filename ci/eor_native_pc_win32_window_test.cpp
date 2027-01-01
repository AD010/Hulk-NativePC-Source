#include "../native_port/src/eor_native_pc_win32_window.h"
#include <cstdlib>
#include <iostream>

using hulk::eor::win32::NativePcWin32Window;
using hulk::eor::win32::NativePcWindowDesc;

namespace {
void Check(bool condition,const char* what) {
  if(!condition) {
    std::cerr<<"FAILED: "<<what<<"\n";
    std::abort();
  }
}
}

int main() {
  NativePcWin32Window window;
  NativePcWindowDesc desc;
  desc.client_width=1280;
  desc.client_height=720;
  desc.visible=false;
  if(!window.Create(desc)) {
    std::cerr<<"Create hidden Win32 window failed: "<<window.FailureReason()
             <<" (last-error="<<GetLastError()<<")\n";
    return EXIT_FAILURE;
  }
  Check(window.IsOpen(),"window open state");
  Check(window.NativeHandle()!=nullptr,"native HWND");
  Check(IsWindowVisible(static_cast<HWND>(window.NativeHandle()))==FALSE,
        "hidden window remains hidden before explicit show");
  auto metrics=window.Metrics();
  if(metrics.client_width!=1280 || metrics.client_height!=720) {
    std::cerr<<"Initial physical client size expected 1280x720, got "
             <<metrics.client_width<<"x"<<metrics.client_height
             <<" at "<<metrics.dpi<<" DPI\n";
  }
  Check(metrics.client_width==1280 && metrics.client_height==720,
        "physical client pixels on initial create");
  Check(metrics.dpi>=96,"per-monitor DPI context");

  Check(window.ResizeClient(1366,768),"resize physical client pixels");
  metrics=window.Metrics();
  Check(metrics.client_width==1366 && metrics.client_height==768,
        "physical client pixels after resize");

  auto hwnd=static_cast<HWND>(window.NativeHandle());
  ShowWindow(hwnd,SW_SHOWNORMAL);
  UpdateWindow(hwnd);
  Check(SetForegroundWindow(hwnd)!=FALSE,"activate native game window");
  SetFocus(hwnd);
  Check(window.PumpMessages(),"pump initial focus/input messages");
  Check(window.Metrics().focused,"foreground native game window has keyboard focus");

  SendMessageW(hwnd,WM_KEYDOWN,'W',0);
  Check((window.Input().keys['W'>>6]&(std::uint64_t{1}<<('W'&63)))!=0,
        "keyboard down state");
  SendMessageW(hwnd,WM_KEYUP,'W',0);
  Check((window.Input().keys['W'>>6]&(std::uint64_t{1}<<('W'&63)))==0,
        "keyboard up state");

  SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(41,73));
  const auto mouse=window.Input();
  Check(mouse.mouse_x==41 && mouse.mouse_y==73,"client-pixel mouse coordinates");
  SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
  Check(window.ConsumeWheelDelta()==WHEEL_DELTA,"mouse wheel delta");
  Check(window.ConsumeWheelDelta()==0,"mouse wheel delta consumed once");

  MINMAXINFO limits{};
  SendMessageW(hwnd,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&limits));
  Check(limits.ptMinTrackSize.x>=640 && limits.ptMinTrackSize.y>=480,
        "minimum physical client size");
  Check(limits.ptMaxTrackSize.x>1280 && limits.ptMaxTrackSize.y>720,
        "maximum physical client size does not clamp to desktop work area");
  Check(window.SetMouseCapture(true),"explicit raw mouse capture");
  Check(window.SetMouseCapture(false),"release raw mouse capture");

  Check(window.SetFullscreen(true),"borderless fullscreen enter");
  Check(window.Metrics().fullscreen,"fullscreen state");
  Check(window.SetFullscreen(false),"borderless fullscreen restore");
  Check(!window.Metrics().fullscreen,"windowed state restored");

  PostMessageW(hwnd,WM_CLOSE,0,0);
  window.PumpMessages();
  Check(!window.IsOpen(),"WM_CLOSE destroys and closes window");
  Check(window.NativeHandle()==nullptr,"HWND released after WM_NCDESTROY");
  std::cout<<"NativePC Win32 window, physical resize, DPI, keyboard, mouse and fullscreen passed\n";
  return 0;
}
