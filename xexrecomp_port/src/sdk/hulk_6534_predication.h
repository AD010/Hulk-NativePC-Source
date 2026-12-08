#pragma once
#include <cstdint>

namespace hulk::xex6534 {
// USA XDK 6534, 8288A79C..8288A8C0. Replace only the CPU shadow
// transaction; the native renderer owns the actual tile selection.
// All offsets are relative to the live D3D device. No ring packet is emitted.
template<class Read8, class Read32, class Write8, class Write32>
void SetPredication(uint32_t dev, uint32_t select, Read8 r8, Read32 r32,
                    Write8 w8, Write32 w32) {
    uint8_t flags;
    if (!select) {
        flags = r8(dev + 0x2ABC);
        w32(dev + 0x31AC, 0);
        bool enabled = false;
        if (!(flags & 0x0C) && !r8(dev + 0x2F9B)) {
            if (flags & 0x10) {
                enabled = true;
            } else if (flags & 0x20) {
                enabled = true;
                for (unsigned i = 0; i < 5; ++i) {
                    const uint32_t current = r32(dev + 0x3098 + 4 * i);
                    const uint32_t saved = r32(dev + 0x31B8 + 4 * i);
                    if (current && current != saved) {
                        enabled = false;
                        break;
                    }
                }
            }
        }
        flags = uint8_t((flags & 0xFEu) | unsigned(enabled));
        w32(dev + 0x31A4, UINT32_MAX);
    } else {
        flags = uint8_t(r8(dev + 0x2ABC) & 0xFEu);
        w32(dev + 0x31A4, select);
        w32(dev + 0x31AC, 1);
    }
    w8(dev + 0x2ABC, flags);
    w32(dev + 0x31A8, 0);
    w32(dev + 0x2AB4, select);
    w32(dev + 0x2AB8, 0);
}
} // namespace hulk::xex6534
