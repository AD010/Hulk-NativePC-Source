#include "eor_fsb3_xma.h"

namespace hulk::eor::audio {
// Native PC packages must supply decoded PCM. Never instantiate or attempt
// to decode an Xbox XMA stream in the default Windows host runtime.
std::optional<std::vector<int16_t>> DecodeOriginalFsb3Xma(
    const Fsb3Sample&) noexcept {
  return std::nullopt;
}
} // namespace hulk::eor::audio
