#include "native_input_map.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace hulk::input {
namespace {
void StoreBE16(uint8_t* data, uint32_t off, uint16_t v) {
  data[off] = static_cast<uint8_t>(v >> 8);
  data[off + 1] = static_cast<uint8_t>(v);
}
int16_t Axis(int direction, float strength) {
  if (!direction) return 0;
  const float safe = std::isfinite(strength) ? std::clamp(strength, 0.0f, 1.0f) : 0.0f;
  const int magnitude = std::clamp(static_cast<int>(std::lround(safe * 32767.0f)), 0, 32767);
  return static_cast<int16_t>(direction < 0 ? -magnitude : magnitude);
}
float MouseSensitivity(float axis, float legacy) {
  // The host multiplies the base [0.1,20] by an independent [0.25,4]
  // setting for each axis. Preserve that effective range instead of
  // clipping away the multiplier at the old unified sensitivity limits.
  if (std::isfinite(axis) && axis > 0.0f)
    return std::clamp(axis, 0.025f, 80.0f);
  return std::isfinite(legacy) ? std::clamp(legacy, 0.1f, 20.0f) : 4.0f;
}
int16_t MouseAxis(int64_t delta, float sens) {
  // Raw Input counts converted to Xbox analog deflection. Not yet a direct camera hook.
  // The Xbox 360 right stick has a large deadzone (typically about 8689).
  // Previously one mouse count at sensitivity 4 produced just 320: the
  // camera would never move unless the pointer jumped tens of counts at once.
  if (!delta) return 0;
  const double magnitude = 9600.0 +
      std::abs(static_cast<double>(delta)) * sens * 150.0;
  const double signed_value = std::copysign(std::min(magnitude, 32767.0),
                                           static_cast<double>(delta));
  return static_cast<int16_t>(signed_value);
}
}
float MovementStrength(int level, float min_strength) {
  // The exact walk/jog/run thresholds belong to the Hulk executable.
  // Never force an unverified guest animation state: vary the real analog stick.
  if (!std::isfinite(min_strength)) min_strength = 0.36f;
  min_strength = std::clamp(min_strength, 0.26f, 0.95f);
  const float t = static_cast<float>(std::clamp(level, 0, 4)) / 4.0f;
  return min_strength + (1.0f - min_strength) * t;
}
void ConfigureMouse(Frame& frame, double sensitivity, double horizontal_multiplier,
                    double vertical_multiplier, bool invert_horizontal,
                    bool invert_vertical) noexcept {
  const auto bounded = [](double value, double minimum, double maximum,
                          double fallback) noexcept {
    if (!std::isfinite(value)) value = fallback;
    return static_cast<float>(std::clamp(value, minimum, maximum));
  };
  frame.sensitivity = bounded(sensitivity, 0.1, 20.0, 4.0);
  const float horizontal = bounded(horizontal_multiplier, 0.25, 4.0, 1.0);
  const float vertical = bounded(vertical_multiplier, 0.25, 4.0, 1.0);
  frame.sensitivity_x = frame.sensitivity * horizontal;
  frame.sensitivity_y = frame.sensitivity * vertical;
  const auto negate_saturated = [](int32_t value) noexcept {
    const int64_t negated = -static_cast<int64_t>(value);
    return static_cast<int32_t>(std::clamp<int64_t>(
        negated, std::numeric_limits<int32_t>::min(),
        std::numeric_limits<int32_t>::max()));
  };
  if (invert_horizontal) frame.mouse_dx = negate_saturated(frame.mouse_dx);
  if (invert_vertical) frame.mouse_dy = negate_saturated(frame.mouse_dy);
}
NativeActionState ResolveNativeActions(const Frame& f) noexcept {
  const auto pressed=[&](uint32_t bit){return (f.keys&bit)!=0;};
  NativeActionState out{};
  out.actions=f.keys;
  out.move_x=Axis((pressed(D)?1:0)-(pressed(A)?1:0),f.move_stick_strength);
  out.move_y=Axis((pressed(W)?1:0)-(pressed(S)?1:0),f.move_stick_strength);
  out.look_dx=f.mouse_dx;
  out.look_dy=f.mouse_dy;
  out.look_sensitivity_x=MouseSensitivity(f.sensitivity_x,f.sensitivity);
  out.look_sensitivity_y=MouseSensitivity(f.sensitivity_y,f.sensitivity);
  out.legacy_look=f.mouse_as_right_stick;
  return out;
}
void EncodeLegacyXboxState(const NativeActionState& f,uint8_t state[16]) noexcept {
  std::memset(state + 4, 0, 12);
  const auto pressed = [&](uint32_t bit){ return (f.actions & bit) != 0; };
  uint16_t buttons = 0;
  // D-pad arrows: suitable for navigating game menus as well as movement with WASD.
  if (pressed(Up)) buttons |= 0x0001;
  if (pressed(Down)) buttons |= 0x0002;
  if (pressed(Left)) buttons |= 0x0004;
  if (pressed(Right)) buttons |= 0x0008;
  if (pressed(Enter)) buttons |= 0x0010; // Start
  if (pressed(Tab)) buttons |= 0x0020;   // Back
  if (pressed(MouseMiddle)) buttons |= 0x0080; // Right stick click
  if (pressed(Q)) buttons |= 0x0100; // LB
  if (pressed(R)) buttons |= 0x0200; // RB
  if (pressed(Space)) buttons |= 0x1000; // A / confirm
  if (pressed(E) || pressed(F)) buttons |= 0x2000; // B / alternate and configured back
  if (pressed(MouseLeft)) buttons |= 0x4000; // X / primary
  if (pressed(MouseRight)) buttons |= 0x8000; // Y / secondary
  StoreBE16(state, 4, buttons);
  state[6] = pressed(Shift) ? 255 : 0;
  state[7] = pressed(Ctrl) ? 255 : 0;
  StoreBE16(state, 8, static_cast<uint16_t>(f.move_x));
  StoreBE16(state, 10, static_cast<uint16_t>(f.move_y));
  const auto rx = f.legacy_look ? MouseAxis(f.look_dx, f.look_sensitivity_x) : int16_t(0);
  const auto ry = f.legacy_look ? MouseAxis(-static_cast<int64_t>(f.look_dy), f.look_sensitivity_y) : int16_t(0);
  StoreBE16(state, 12, static_cast<uint16_t>(rx));
  StoreBE16(state, 14, static_cast<uint16_t>(ry));
}
void ApplyFrame(const Frame& f,uint8_t state[16]) {
  EncodeLegacyXboxState(ResolveNativeActions(f),state);
}
}
