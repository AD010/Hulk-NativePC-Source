#pragma once
#include "eor_fmod_update_clock.h"
#include <filesystem>
#include <optional>
#include <rex/ppc/context.h>

namespace hulk::eor::xdk {
bool StartNativeFmodUpdateService() noexcept;
void ConfigureNativeFmodSource(const std::filesystem::path& root) noexcept;
void StopNativeFmodUpdateService() noexcept;
std::optional<audio::FmodUpdateStamp> CaptureOriginalFmodUpdate(
    const PPCContext& ctx,uint8_t* base) noexcept;
void FinishOriginalFmodUpdate(std::optional<audio::FmodUpdateStamp> stamp,
    const PPCContext& ctx,uint8_t* base) noexcept;
} // namespace hulk::eor::xdk
