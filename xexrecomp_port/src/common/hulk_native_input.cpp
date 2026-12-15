#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "hulk_native_input.h"
#include "core/log.h"
#include "launcher/native_input_map.h"
#include "eor_native_ui_prompts.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <limits>

namespace hulk::xexrecomp::native_input {
namespace {
std::atomic<bool> g_focused{false};
std::atomic<bool> g_captured{false};
std::atomic<int32_t> g_mouse_dx{0},g_mouse_dy{0};
bool g_capture_requested=true;   // window thread only
bool g_registered=false;         // window thread only
int g_cursor_hide_calls=0;       // exactly the ShowCursor calls made by this bridge

void AddMouseDelta(std::atomic<int32_t>& target,LONG delta) noexcept {
    auto current=target.load(std::memory_order_relaxed);
    for(;;) {
        const int64_t sum=static_cast<int64_t>(current)+static_cast<int64_t>(delta);
        const auto next=static_cast<int32_t>(std::clamp<int64_t>(
            sum,std::numeric_limits<int32_t>::min(),
            std::numeric_limits<int32_t>::max()));
        if(target.compare_exchange_weak(current,next,std::memory_order_release,
                                        std::memory_order_relaxed))return;
    }
}

void ShowCursorOwned(bool hide) noexcept {
    if(hide) {
        if(g_cursor_hide_calls)return;
        // ShowCursor is a process counter, so remember every decrement and
        // undo exactly those increments on release/focus loss.
        while(ShowCursor(FALSE)>=0)++g_cursor_hide_calls;
    } else {
        while(g_cursor_hide_calls>0) {
            ShowCursor(TRUE);
            --g_cursor_hide_calls;
        }
    }
}

void ReleaseMouse() noexcept {
    ClipCursor(nullptr);
    ShowCursorOwned(false);
    g_captured.store(false,std::memory_order_release);
    g_mouse_dx.store(0,std::memory_order_release);
    g_mouse_dy.store(0,std::memory_order_release);
}

bool CaptureMouse(HWND hwnd) noexcept {
    if(!g_registered || !hwnd || !IsWindow(hwnd) ||
       !g_focused.load(std::memory_order_acquire) || !g_capture_requested)return false;
    RECT rect{};
    if(!GetClientRect(hwnd,&rect)||rect.right<=rect.left||rect.bottom<=rect.top)return false;
    SetLastError(ERROR_SUCCESS);
    const int translated=MapWindowPoints(hwnd,nullptr,reinterpret_cast<POINT*>(&rect),2);
    if(translated==0 && GetLastError()!=ERROR_SUCCESS)return false;
    if(!ClipCursor(&rect))return false;
    ShowCursorOwned(true);
    g_captured.store(true,std::memory_order_release);
    return true;
}

uint32_t ReadKeys() noexcept {
    uint32_t keys=0;
    const auto down=[](int vk) noexcept {
        return (GetAsyncKeyState(vk)&0x8000)!=0;
    };
    if(down('W'))keys|=hulk::input::W;
    if(down('A'))keys|=hulk::input::A;
    if(down('S'))keys|=hulk::input::S;
    if(down('D'))keys|=hulk::input::D;
    if(down(VK_UP))keys|=hulk::input::Up;
    if(down(VK_DOWN))keys|=hulk::input::Down;
    if(down(VK_LEFT))keys|=hulk::input::Left;
    if(down(VK_RIGHT))keys|=hulk::input::Right;
    if(down(VK_SPACE))keys|=hulk::input::Space;
    if(down('E')||down(VK_ESCAPE))keys|=hulk::input::E;
    if(down('F'))keys|=hulk::input::F;
    if(down('Q'))keys|=hulk::input::Q;
    if(down('R'))keys|=hulk::input::R;
    if(down(VK_SHIFT))keys|=hulk::input::Shift;
    if(down(VK_CONTROL))keys|=hulk::input::Ctrl;
    if(down(VK_TAB))keys|=hulk::input::Tab;
    if(down(VK_RETURN))keys|=hulk::input::Enter;
    if(down(VK_LBUTTON))keys|=hulk::input::MouseLeft;
    if(down(VK_RBUTTON))keys|=hulk::input::MouseRight;
    if(down(VK_MBUTTON))keys|=hulk::input::MouseMiddle;
    return keys;
}

int16_t ReadBE16(const uint8_t* bytes) noexcept {
    const uint16_t value=static_cast<uint16_t>(
        (static_cast<uint16_t>(bytes[0])<<8)|bytes[1]);
    return std::bit_cast<int16_t>(value);
}
} // namespace

bool Initialize(HWND hwnd) noexcept {
    if(!hwnd||!IsWindow(hwnd))return false;
    hulk::eor::ui::PublishPcPromptInput(true);
    RAWINPUTDEVICE device{};
    device.usUsagePage=0x01; // Generic Desktop Controls
    device.usUsage=0x02;     // Mouse
    device.dwFlags=RIDEV_DEVNOTIFY;
    device.hwndTarget=hwnd;
    g_registered=RegisterRawInputDevices(&device,1,sizeof(device))!=FALSE;
    g_focused.store(GetForegroundWindow()==hwnd,std::memory_order_release);
    if(g_focused.load(std::memory_order_acquire) && g_capture_requested) {
        if(!CaptureMouse(hwnd))LOGW("Hulk NativePC input: mouse capture unavailable; keyboard input remains active");
    }
    if(!g_registered) {
        LOGW("Hulk NativePC input: Raw Input registration failed (%lu); keyboard mapping remains active",
             GetLastError());
    } else {
        LOGR("Hulk NativePC input: keyboard mapping and focused Raw Input mouse enabled (F8 releases/captures)");
    }
    return true;
}

bool HandleMessage(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam) noexcept {
    switch(message) {
      case WM_INPUT:
        if(g_registered && g_captured.load(std::memory_order_acquire)) {
            RAWINPUT raw{};
            UINT size=sizeof(raw);
            const UINT copied=GetRawInputData(
                reinterpret_cast<HRAWINPUT>(lparam),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
            if(copied==sizeof(RAWINPUT)&&raw.header.dwType==RIM_TYPEMOUSE &&
               (raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)==0) {
                AddMouseDelta(g_mouse_dx,raw.data.mouse.lLastX);
                AddMouseDelta(g_mouse_dy,raw.data.mouse.lLastY);
            }
        }
        // Let DefWindowProc perform the required WM_INPUT cleanup.
        return false;
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
        if(wparam==VK_F8 && (static_cast<uintptr_t>(lparam)&(uintptr_t{1}<<30))==0) {
            g_capture_requested=!g_capture_requested;
            if(g_capture_requested) {
                if(!CaptureMouse(hwnd))LOGW("Hulk NativePC input: F8 capture request could not be applied");
            } else {
                ReleaseMouse();
            }
            return true;
        }
        break;
      case WM_KEYUP:
      case WM_SYSKEYUP:
        if(wparam==VK_F8)return true;
        break;
      case WM_KILLFOCUS:
        g_focused.store(false,std::memory_order_release);
        ReleaseMouse();
        break;
      case WM_SETFOCUS:
        g_focused.store(true,std::memory_order_release);
        if(g_capture_requested)(void)CaptureMouse(hwnd);
        break;
      case WM_ACTIVATEAPP:
        g_focused.store(wparam!=FALSE,std::memory_order_release);
        if(wparam!=FALSE) {
            if(g_capture_requested)(void)CaptureMouse(hwnd);
        } else {
            ReleaseMouse();
        }
        break;
      case WM_SIZE:
        if(g_captured.load(std::memory_order_acquire)) {
            ReleaseMouse();
            if(g_capture_requested)(void)CaptureMouse(hwnd);
        }
        break;
      default:
        break;
    }
    return false;
}

void Shutdown() noexcept {
    ReleaseMouse();
    hulk::eor::ui::PublishPcPromptInput(false);
    if(g_registered) {
        RAWINPUTDEVICE device{};
        device.usUsagePage=0x01;
        device.usUsage=0x02;
        device.dwFlags=RIDEV_REMOVE;
        device.hwndTarget=nullptr;
        (void)RegisterRawInputDevices(&device,1,sizeof(device));
    }
    g_registered=false;
    g_focused.store(false,std::memory_order_release);
    g_capture_requested=true;
}

void ApplyPad(int port,::input::Pad& pad) noexcept {
    if(port!=::input::KeyboardPort())return;
    const bool focused=g_focused.load(std::memory_order_acquire);
    hulk::input::Frame frame{};
    frame.keys=focused?ReadKeys():0;
    frame.mouse_dx=focused&&g_captured.load(std::memory_order_acquire)
        ?g_mouse_dx.exchange(0,std::memory_order_acq_rel):0;
    frame.mouse_dy=focused&&g_captured.load(std::memory_order_acquire)
        ?g_mouse_dy.exchange(0,std::memory_order_acq_rel):0;
    frame.sensitivity=4.0f; // original host default; expose through PC menu settings later
    frame.move_stick_strength=hulk::input::MovementStrength(4,0.36f);
    frame.mouse_as_right_stick=true; // no USA direct-camera memory layout is certified yet

    uint8_t encoded[16]{};
    hulk::input::ApplyFrame(frame,encoded);
    const bool move_x=(frame.keys&(hulk::input::A|hulk::input::D))!=0;
    const bool move_y=(frame.keys&(hulk::input::W|hulk::input::S))!=0;
    const bool look_x=frame.mouse_dx!=0;
    const bool look_y=frame.mouse_dy!=0;
    pad.buttons=static_cast<uint16_t>(pad.buttons|ReadBE16(encoded+4));
    pad.left_trigger=std::max(pad.left_trigger,encoded[6]);
    pad.right_trigger=std::max(pad.right_trigger,encoded[7]);
    if(move_x)pad.lx=ReadBE16(encoded+8);
    if(move_y)pad.ly=ReadBE16(encoded+10);
    if(look_x)pad.rx=ReadBE16(encoded+12);
    if(look_y)pad.ry=ReadBE16(encoded+14);
    pad.connected=true;
}

} // namespace hulk::xexrecomp::native_input
