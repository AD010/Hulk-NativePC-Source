#define _CRT_SECURE_NO_WARNINGS
#include "native_camera_direct.h"
#include "eor_guest_memory_range.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hulk::camera {
namespace {

constexpr float kPi = 3.14159265358979323846f;

// Synthetic layout for unit tests ONLY.
// Not addresses discovered in Hulk's PPC executable.
constexpr Layout kTestLayout{
    0x100, 0x20, 0x24,
    0.002f, -1.4f, 1.4f, false
};

struct Settings {
  Layout layout{};
  bool ready = false;
};

uint32_t ReadBE32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) |
         (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) |
         uint32_t(p[3]);
}

void WriteBE32(uint8_t* p, uint32_t value) {
  p[0] = uint8_t(value >> 24);
  p[1] = uint8_t(value >> 16);
  p[2] = uint8_t(value >> 8);
  p[3] = uint8_t(value);
}

float ReadBEFloat(const uint8_t* p) {
  return std::bit_cast<float>(ReadBE32(p));
}

void WriteBEFloat(uint8_t* p, float value) {
  WriteBE32(p, std::bit_cast<uint32_t>(value));
}

bool InBounds(size_t size, uint64_t address, size_t length) {
  return address <= size && length <= size - address;
}

// Original PPC camera angles and owner slots are distinct aligned 32-bit
// fields. Reject malformed layouts before touching any memory.
bool SeparateCameraFields(uint64_t owner, uint64_t yaw, uint64_t pitch) noexcept {
  if ((owner | yaw | pitch) & 3u) return false;
  return owner != yaw && owner != pitch && yaw != pitch;
}
bool ValidCameraLayout(const Layout& c) noexcept {
  return (c.pointer_slot & 3u) == 0 &&
      (c.yaw_offset & 3u) == 0 && (c.pitch_offset & 3u) == 0 &&
      c.yaw_offset <= 4096u && c.pitch_offset <= 4096u &&
      c.yaw_offset != c.pitch_offset &&
      std::isfinite(c.radians_per_count) &&
      c.radians_per_count > 0.000001f && c.radians_per_count <= 0.05f &&
      std::isfinite(c.pitch_min) && std::isfinite(c.pitch_max) &&
      c.pitch_min >= -kPi && c.pitch_max <= kPi && c.pitch_min < c.pitch_max;
}

std::filesystem::path ProfilePath() {
  if (const char* env = std::getenv("HULK_DIRECT_CAMERA_PROFILE");
      env && *env)
    return env;

#ifdef _WIN32
  wchar_t path[32768]{};
  DWORD length = GetModuleFileNameW(nullptr, path, 32768);
  if (length && length < 32768)
    return std::filesystem::path(path).parent_path() /
           "hulk_direct_camera.ini";
#endif

  return "hulk_direct_camera.ini";
}

void Trim(std::string& s) {
  const auto first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    s.clear();
    return;
  }
  const auto last = s.find_last_not_of(" \t\r\n");
  s = s.substr(first, last - first + 1);
}

bool ParseUint(const std::string& s, uint32_t& value) {
  // Preserve base-0 syntax (decimal, octal and 0x-prefixed hex) without
  // std::stoull's exception path; this host library is also built in the
  // no-exceptions configuration used by generated guest code.
  const char* const begin = s.c_str();
  char* end = nullptr;
  errno = 0;
  const unsigned long long n = std::strtoull(begin, &end, 0);
  if (end == begin || end != begin + s.size() || errno == ERANGE ||
      n > UINT32_MAX) {
    return false;
  }
  value = static_cast<uint32_t>(n);
  return true;
}

bool ParseFloat(const std::string& s, float& value) {
  // std::stof delegates to strtof; mirror its consumed-length and range
  // checks explicitly so malformed profiles fail closed without EH.
  const char* const begin = s.c_str();
  char* end = nullptr;
  errno = 0;
  const float n = std::strtof(begin, &end);
  if (end == begin || end != begin + s.size() || errno == ERANGE ||
      !std::isfinite(n)) {
    return false;
  }
  value = n;
  return true;
}

Settings LoadSettings() {
  Settings result{};
  std::ifstream file(ProfilePath());
  if (!file)
    return result;

  bool havePointer = false;
  bool haveYaw = false;
  bool havePitch = false;
  std::string line;

  while (std::getline(file, line)) {
    const auto comment = line.find_first_of("#;");
    if (comment != std::string::npos)
      line.resize(comment);

    const auto equal = line.find('=');
    if (equal == std::string::npos)
      continue;

    std::string key = line.substr(0, equal);
    std::string value = line.substr(equal + 1);
    Trim(key);
    Trim(value);

    if (value.empty())
      return {};

    auto& c = result.layout;

    if (key == "pointer_slot") {
      if (!ParseUint(value, c.pointer_slot))
        return {};
      havePointer = true;
    } else if (key == "yaw_offset") {
      if (!ParseUint(value, c.yaw_offset))
        return {};
      haveYaw = true;
    } else if (key == "pitch_offset") {
      if (!ParseUint(value, c.pitch_offset))
        return {};
      havePitch = true;
    } else if (key == "radians_per_count") {
      if (!ParseFloat(value, c.radians_per_count))
        return {};
    } else if (key == "pitch_min") {
      if (!ParseFloat(value, c.pitch_min))
        return {};
    } else if (key == "pitch_max") {
      if (!ParseFloat(value, c.pitch_max))
        return {};
    } else if (key == "invert_y") {
      if (value != "0" && value != "1")
        return {};
      c.invert_y = value == "1";
    } else {
      return {};
    }
  }

  const auto& c = result.layout;

  result.ready =
      havePointer && haveYaw && havePitch &&
      c.pointer_slot >= 0x80000000u && ValidCameraLayout(c);

  return result;
}

#ifdef _WIN32

uint8_t* GuestAddress(
    uint8_t* base, uint32_t guest,
    size_t bytes, bool writable) {

  if (!base || !bytes)
    return nullptr;

  // Reuse the same verified address translation as the original Havok
  // bridge. Direct camera scalars cannot straddle the reservation gap.
  const auto range=eor::xdk::memory::PlanGuestMemoryRange(
      reinterpret_cast<uintptr_t>(base),guest,bytes);
  if(!range || range->count!=1u)return nullptr;
  auto* p=reinterpret_cast<uint8_t*>(range->parts[0].address);

  MEMORY_BASIC_INFORMATION info{};
  if (VirtualQuery(p, &info, sizeof(info)) != sizeof(info))
    return nullptr;

  if (info.State != MEM_COMMIT ||
      (info.Protect & PAGE_GUARD))
    return nullptr;

  const DWORD prot = info.Protect & 0xFF;
  const bool readable =
      prot == PAGE_READONLY ||
      prot == PAGE_READWRITE ||
      prot == PAGE_WRITECOPY ||
      prot == PAGE_EXECUTE_READ ||
      prot == PAGE_EXECUTE_READWRITE ||
      prot == PAGE_EXECUTE_WRITECOPY;

  const bool canWrite =
      prot == PAGE_READWRITE ||
      prot == PAGE_WRITECOPY ||
      prot == PAGE_EXECUTE_READWRITE ||
      prot == PAGE_EXECUTE_WRITECOPY;

  if (!readable || (writable && !canWrite))
    return nullptr;

  const uintptr_t start=uintptr_t(info.BaseAddress);
  const uintptr_t address=uintptr_t(p);
  if(address<start || address-start>info.RegionSize ||
     bytes>info.RegionSize-(address-start))
    return nullptr;

  return p;
}

uint8_t* VerifiedOriginalLookFlags(uint8_t* base,bool writable) {
  // The USA VM registers separate pitch/yaw getters which read adjacent
  // option bytes. Check both complete getters before using their data address.
  constexpr uint32_t getters = 0x82338A00;
  constexpr size_t getter_bytes = 52;
  const auto* code = GuestAddress(base, getters, getter_bytes, false);
  if (!code) return {};
  uint64_t fingerprint = 0xcbf29ce484222325ull;
  for (size_t i = 0; i < getter_bytes; ++i)
    fingerprint = (fingerprint ^ code[i]) * 0x100000001b3ull;
  if (fingerprint != 0xce487ca27f9d0efeull) return {};

  auto* flags = GuestAddress(base, 0x82E53B3C, 2, writable);
  if (!flags || flags[0]>1u || flags[1]>1u) return nullptr;
  return flags;
}
#endif

} // namespace

std::optional<OriginalLookInversion> ReadGameLookInversion(uint8_t* base) {
#ifdef _WIN32
  if(const auto* flags=VerifiedOriginalLookFlags(base,false))
    return OriginalLookInversion{flags[1]!=0,flags[0]!=0};
#else
  (void)base;
#endif
  return std::nullopt;
}
bool WriteGameLookInversion(uint8_t* base,OriginalLookInversion expected,
                            OriginalLookInversion desired) {
#ifdef _WIN32
  if(auto* flags=VerifiedOriginalLookFlags(base,true)) {
    if((flags[1]!=0)!=expected.yaw || (flags[0]!=0)!=expected.pitch)
      return false; // original menu changed meanwhile
    if(expected.pitch!=desired.pitch)flags[0]=static_cast<uint8_t>(desired.pitch);
    if(expected.yaw!=desired.yaw)flags[1]=static_cast<uint8_t>(desired.yaw);
    return true;
  }
#else
  (void)base;(void)expected;(void)desired;
#endif
  return false;
}

Angles ApplyDelta(
    Angles angles, int dx, int dy,
    const Layout& c, float sensitivity_scale, float sensitivity_y_scale,
    OriginalLookInversion original) {

  if (!ValidCameraLayout(c) || !std::isfinite(angles.yaw) ||
      !std::isfinite(angles.pitch))
    return angles;

  // HULK/DIRECT-CAMERA-SENSITIVITY: user settings apply to direct yaw/pitch
  // without manufacturing an Xbox right-stick deflection or rescaling time.
  const float scale = std::isfinite(sensitivity_scale)
      ? std::clamp(sensitivity_scale, 0.025f, 5.0f) : 1.0f;
  const float y_scale = std::isfinite(sensitivity_y_scale) &&
      sensitivity_y_scale >= 0.0f
      ? std::clamp(sensitivity_y_scale, 0.025f, 5.0f) : scale;
  const float x =
      float(std::clamp(dx, -12000, 12000)) *
      c.radians_per_count * scale * (original.yaw ? -1.0f : 1.0f);

  const float y =
      float(std::clamp(dy, -12000, 12000)) *
      c.radians_per_count * y_scale *
      (c.invert_y != original.pitch ? -1.0f : 1.0f);

  angles.yaw =
      std::remainder(angles.yaw + x, 2.0f * kPi);

  angles.pitch = std::clamp(
      angles.pitch + y,
      c.pitch_min, c.pitch_max);

  return angles;
}

bool ApplyToGuestSpan(
    uint8_t* memory, size_t size,
    const Layout& c, int dx, int dy,
    float sensitivity_scale, float sensitivity_y_scale) {

  if (!memory || (!dx && !dy) || !ValidCameraLayout(c) ||
      !InBounds(size, c.pointer_slot, 4))
    return false;

  const uint32_t object =
      ReadBE32(memory + c.pointer_slot);

  const uint64_t yawAddress =
      uint64_t(object) + c.yaw_offset;

  const uint64_t pitchAddress =
      uint64_t(object) + c.pitch_offset;

  if (!object || (object & 3u) ||
      !SeparateCameraFields(c.pointer_slot,yawAddress,pitchAddress) ||
      !InBounds(size, yawAddress, 4) ||
      !InBounds(size, pitchAddress, 4))
    return false;

  uint8_t* yaw = memory + yawAddress;
  uint8_t* pitch = memory + pitchAddress;

  const Angles previous{
      ReadBEFloat(yaw), ReadBEFloat(pitch)
  };

  if (!std::isfinite(previous.yaw) ||
      !std::isfinite(previous.pitch) ||
      previous.pitch < -4.0f ||
      previous.pitch > 4.0f)
    return false;

  const Angles next = ApplyDelta(previous, dx, dy, c,
                                 sensitivity_scale, sensitivity_y_scale);
  WriteBEFloat(yaw, next.yaw);
  WriteBEFloat(pitch, next.pitch);
  return true;
}

bool ApplyToGameMemory(
    uint8_t* base, int dx, int dy,
    float sensitivity_scale, float sensitivity_y_scale) {

  static const Settings settings = LoadSettings();

  if (!settings.ready || !base || (!dx && !dy))
    return false;

#ifdef _WIN32
  const auto& c = settings.layout;

  uint8_t* slot =
      GuestAddress(base, c.pointer_slot, 4, false);

  if (!slot)
    return false;

  const uint32_t object = ReadBE32(slot);
  if (!object || (object & 3u))
    return false;

  const uint64_t yawAddress =
      uint64_t(object) + c.yaw_offset;

  const uint64_t pitchAddress =
      uint64_t(object) + c.pitch_offset;

  if (yawAddress > UINT32_MAX ||
      pitchAddress > UINT32_MAX ||
      !SeparateCameraFields(c.pointer_slot,yawAddress,pitchAddress))
    return false;

  uint8_t* yaw = GuestAddress(
      base, uint32_t(yawAddress), 4, true);

  uint8_t* pitch = GuestAddress(
      base, uint32_t(pitchAddress), 4, true);

  if (!yaw || !pitch)
    return false;

  const Angles previous{
      ReadBEFloat(yaw), ReadBEFloat(pitch)
  };

  if (!std::isfinite(previous.yaw) ||
      !std::isfinite(previous.pitch) ||
      previous.pitch < -4.0f ||
      previous.pitch > 4.0f)
    return false;

  const Angles next = ApplyDelta(previous, dx, dy, c,
                                 sensitivity_scale, sensitivity_y_scale,
                                 ReadGameLookInversion(base).value_or(OriginalLookInversion{}));
  // Checkpoint reloads can replace the camera while input is being resolved.
  // Re-read its owner and both writable mappings immediately before commit.
  // This is a best-effort guard, not a substitute for an authenticated
  // original destruction hook or game-thread lifetime synchronization.
  slot=GuestAddress(base,c.pointer_slot,4,false);
  if(!slot || ReadBE32(slot)!=object ||
     GuestAddress(base,uint32_t(yawAddress),4,true)!=yaw ||
     GuestAddress(base,uint32_t(pitchAddress),4,true)!=pitch ||
     ReadBEFloat(yaw)!=previous.yaw || ReadBEFloat(pitch)!=previous.pitch)
    return false;
  WriteBEFloat(yaw, next.yaw);
  WriteBEFloat(pitch, next.pitch);
  return true;
#else
  (void)sensitivity_scale;
  (void)sensitivity_y_scale;
  return false;
#endif
}

} // namespace hulk::camera
