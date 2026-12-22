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
#include "native_pc_bindings.h"
#include "eor_native_ui_prompts.h"
#include <rex/cvar.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <limits>


 // Direct NativePC has a separate GameInfo::pad callback from the legacy
 // launcher bridge. Register its settings here so the same TOML keys have
 // typed defaults before LoadNativePcSettings applies persisted values.
REXCVAR_DEFINE_DOUBLE(hulk_mouse_sensitivity, 4.0, "Hulk/PC Controls",
                      "Mouse look sensitivity").range(0.1, 20.0);
REXCVAR_DEFINE_DOUBLE(hulk_mouse_horizontal_multiplier, 1.0, "Hulk/PC Controls",
                      "Horizontal mouse sensitivity multiplier").range(0.25, 4.0);
REXCVAR_DEFINE_DOUBLE(hulk_mouse_vertical_multiplier, 1.0, "Hulk/PC Controls",
                      "Vertical mouse sensitivity multiplier").range(0.25, 4.0);
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_x, false, "Hulk/PC Controls", "Invert horizontal mouse look");
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_y, false, "Hulk/PC Controls", "Invert vertical mouse look");
REXCVAR_DEFINE_STRING(hulk_bind_forward, "W", "Hulk/PC Controls/Keys", "Move forward");
REXCVAR_DEFINE_STRING(hulk_bind_backward, "S", "Hulk/PC Controls/Keys", "Move backward");
REXCVAR_DEFINE_STRING(hulk_bind_left, "A", "Hulk/PC Controls/Keys", "Move left");
REXCVAR_DEFINE_STRING(hulk_bind_right, "D", "Hulk/PC Controls/Keys", "Move right");
REXCVAR_DEFINE_STRING(hulk_bind_menu_up, "Up", "Hulk/PC Controls/Keys", "Menu up");
REXCVAR_DEFINE_STRING(hulk_bind_menu_down, "Down", "Hulk/PC Controls/Keys", "Menu down");
REXCVAR_DEFINE_STRING(hulk_bind_menu_left, "Left", "Hulk/PC Controls/Keys", "Menu left");
REXCVAR_DEFINE_STRING(hulk_bind_menu_right, "Right", "Hulk/PC Controls/Keys", "Menu right");
REXCVAR_DEFINE_STRING(hulk_bind_confirm, "Space", "Hulk/PC Controls/Keys", "Confirm");
REXCVAR_DEFINE_STRING(hulk_bind_back, "F", "Hulk/PC Controls/Keys", "Back");
REXCVAR_DEFINE_STRING(hulk_bind_primary, "MouseLeft", "Hulk/PC Controls/Keys", "Primary attack");
REXCVAR_DEFINE_STRING(hulk_bind_secondary, "MouseRight", "Hulk/PC Controls/Keys", "Secondary attack");
REXCVAR_DEFINE_STRING(hulk_bind_alt_back, "E", "Hulk/PC Controls/Keys", "Alternate back");
REXCVAR_DEFINE_STRING(hulk_bind_lb, "Q", "Hulk/PC Controls/Keys", "Left ability");
REXCVAR_DEFINE_STRING(hulk_bind_rb, "R", "Hulk/PC Controls/Keys", "Right ability");
REXCVAR_DEFINE_STRING(hulk_bind_lt, "Shift", "Hulk/PC Controls/Keys", "Left trigger");
REXCVAR_DEFINE_STRING(hulk_bind_rt, "Ctrl", "Hulk/PC Controls/Keys", "Right trigger");
REXCVAR_DEFINE_STRING(hulk_bind_start, "Enter", "Hulk/PC Controls/Keys", "Pause");
REXCVAR_DEFINE_STRING(hulk_bind_select, "Tab", "Hulk/PC Controls/Keys", "Select / Back");
REXCVAR_DEFINE_STRING(hulk_bind_rstick_click, "MouseMiddle", "Hulk/PC Controls/Keys", "Right stick click");
REXCVAR_DEFINE_STRING(hulk_bind_walk, "C", "Hulk/PC Controls/Keys", "Hold to walk");
REXCVAR_DEFINE_INT32(hulk_move_speed_level, 4, "Hulk/PC Controls/Movement",
                     "Keyboard movement speed level").range(0, 4);
REXCVAR_DEFINE_DOUBLE(hulk_walk_min_strength, 0.36, "Hulk/PC Controls/Movement",
                      "Analog stick strength at walking level").range(0.26, 0.95);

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

int VirtualKeyFor(std::string_view token) noexcept {
    if(token.size()==1u) {
        char key=token.front();
        if(key>='a'&&key<='z')key=static_cast<char>(key-'a'+'A');
        if((key>='A'&&key<='Z')||(key>='0'&&key<='9'))return static_cast<unsigned char>(key);
        return 0;
    }
    if(hulk::options::KeyNameEquals(token,"Space"))return VK_SPACE;
    if(hulk::options::KeyNameEquals(token,"Enter"))return VK_RETURN;
    if(hulk::options::KeyNameEquals(token,"Tab"))return VK_TAB;
    if(hulk::options::KeyNameEquals(token,"Shift"))return VK_SHIFT;
    if(hulk::options::KeyNameEquals(token,"Ctrl"))return VK_CONTROL;
    if(hulk::options::KeyNameEquals(token,"Alt"))return VK_MENU;
    if(hulk::options::IsEscapeKey(token))return VK_ESCAPE;
    if(hulk::options::KeyNameEquals(token,"Up"))return VK_UP;
    if(hulk::options::KeyNameEquals(token,"Down"))return VK_DOWN;
    if(hulk::options::KeyNameEquals(token,"Left"))return VK_LEFT;
    if(hulk::options::KeyNameEquals(token,"Right"))return VK_RIGHT;
    if(hulk::options::KeyNameEquals(token,"MouseLeft"))return VK_LBUTTON;
    if(hulk::options::KeyNameEquals(token,"MouseRight"))return VK_RBUTTON;
    if(hulk::options::KeyNameEquals(token,"MouseMiddle"))return VK_MBUTTON;
    return 0;
}
bool BindingDown(std::string_view binding) {
    return hulk::options::AnyBindingKey(binding,[](std::string_view token) noexcept {
        const int key=VirtualKeyFor(token);
        return key!=0&&(GetAsyncKeyState(key)&0x8000)!=0;
    });
}
uint32_t ReadKeys() noexcept {
    try {
        uint32_t keys=0;
        if(BindingDown(REXCVAR_GET(hulk_bind_forward)))keys|=hulk::input::W;
        if(BindingDown(REXCVAR_GET(hulk_bind_left)))keys|=hulk::input::A;
        if(BindingDown(REXCVAR_GET(hulk_bind_backward)))keys|=hulk::input::S;
        if(BindingDown(REXCVAR_GET(hulk_bind_right)))keys|=hulk::input::D;
        if(BindingDown(REXCVAR_GET(hulk_bind_menu_up)))keys|=hulk::input::Up;
        if(BindingDown(REXCVAR_GET(hulk_bind_menu_down)))keys|=hulk::input::Down;
        if(BindingDown(REXCVAR_GET(hulk_bind_menu_left)))keys|=hulk::input::Left;
        if(BindingDown(REXCVAR_GET(hulk_bind_menu_right)))keys|=hulk::input::Right;
        if(BindingDown(REXCVAR_GET(hulk_bind_confirm)))keys|=hulk::input::Space;
        if(BindingDown(REXCVAR_GET(hulk_bind_back)))keys|=hulk::input::F;
        if(BindingDown(REXCVAR_GET(hulk_bind_alt_back)))keys|=hulk::input::E;
        if(BindingDown(REXCVAR_GET(hulk_bind_lb)))keys|=hulk::input::Q;
        if(BindingDown(REXCVAR_GET(hulk_bind_rb)))keys|=hulk::input::R;
        if(BindingDown(REXCVAR_GET(hulk_bind_lt)))keys|=hulk::input::Shift;
        if(BindingDown(REXCVAR_GET(hulk_bind_rt)))keys|=hulk::input::Ctrl;
        if(BindingDown(REXCVAR_GET(hulk_bind_start)))keys|=hulk::input::Enter;
        if(BindingDown(REXCVAR_GET(hulk_bind_select)))keys|=hulk::input::Tab;
        if(BindingDown(REXCVAR_GET(hulk_bind_primary)))keys|=hulk::input::MouseLeft;
        if(BindingDown(REXCVAR_GET(hulk_bind_secondary)))keys|=hulk::input::MouseRight;
        if(BindingDown(REXCVAR_GET(hulk_bind_rstick_click)))keys|=hulk::input::MouseMiddle;
        return keys;
    } catch(...) {
        // A transient allocation failure while copying a binding must not
        // unwind through the XEXRecomp pad callback.
        return 0;
    }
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
    try {
        hulk::input::ConfigureMouse(frame,
            REXCVAR_GET(hulk_mouse_sensitivity),
            REXCVAR_GET(hulk_mouse_horizontal_multiplier),
            REXCVAR_GET(hulk_mouse_vertical_multiplier),
            REXCVAR_GET(hulk_mouse_invert_x),
            REXCVAR_GET(hulk_mouse_invert_y));
        const int speed=std::clamp(REXCVAR_GET(hulk_move_speed_level),0,4);
        const float walk_min=static_cast<float>(REXCVAR_GET(hulk_walk_min_strength));
        const bool walking=BindingDown(REXCVAR_GET(hulk_bind_walk));
        frame.move_stick_strength=hulk::input::MovementStrength(
            walking?0:speed,walk_min);
    } catch(...) {
        // Native host input is a no-throw callback. If a settings read fails,
        // preserve the raw input and use deterministic defaults for this poll.
        hulk::input::ConfigureMouse(frame,4.0,1.0,1.0,false,false);
        frame.move_stick_strength=hulk::input::MovementStrength(4,0.36f);
    }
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
