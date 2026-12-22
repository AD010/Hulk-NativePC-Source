#pragma once
#include "eor_fmod_update_clock.h"
#include <filesystem>
#include <optional>
#include <cstdint>

namespace hulk::eor::xdk {
bool StartNativeFmodUpdateService() noexcept;
void ConfigureNativeFmodSource(const std::filesystem::path& root) noexcept;
void StopNativeFmodUpdateService() noexcept;
std::optional<audio::FmodUpdateStamp> CaptureOriginalFmodUpdate(
    uint32_t owner,uint8_t* base) noexcept;
void FinishOriginalFmodUpdate(std::optional<audio::FmodUpdateStamp> stamp,
    uint32_t original_result,uint8_t* base) noexcept;
} // namespace hulk::eor::xdk
