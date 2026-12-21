#pragma once
#include <cstdint>

namespace hulk::eor::native {
struct Size { uint32_t width = 0, height = 0; };
struct Rect { uint32_t left = 0, top = 0, width = 0, height = 0; };
} // namespace hulk::eor::native
