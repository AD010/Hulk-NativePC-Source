#pragma once
#include "eor_fsb3_bank.h"
#include <cstdint>
#include <optional>
#include <vector>
namespace hulk::eor::audio {
// Decode an authenticated original FSB3 XMA sample to interleaved PCM16.
// The decoder uses the pinned LGPL FFmpeg runtime and fails closed when
// that runtime is unavailable in this build.
std::optional<std::vector<int16_t>> DecodeOriginalFsb3Xma(
    const Fsb3Sample& sample) noexcept;
} // namespace hulk::eor::audio
