#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "core/input.h"

namespace hulk::xexrecomp::native_input {

// Register the focused game's raw mouse. Keyboard state is sampled by the
// existing GameInfo::pad callback, preserving the upstream guest XInput ABI.
// F8 releases/re-captures the mouse; focus loss always releases it.
bool Initialize(HWND hwnd) noexcept;
bool HandleMessage(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam) noexcept;
void Shutdown() noexcept;
void ApplyPad(int port,::input::Pad& pad) noexcept;

} // namespace hulk::xexrecomp::native_input
