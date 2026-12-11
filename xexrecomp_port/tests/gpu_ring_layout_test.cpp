#include "hulk_6534_gpu_ring_layout.h"
#include <cstddef>
#include <cstdint>
#include <type_traits>
using hulk::xex6534::DeviceCommandRingView;
static_assert(std::is_standard_layout_v<DeviceCommandRingView>);
static_assert(sizeof(std::uint32_t) == 4);
static_assert(offsetof(DeviceCommandRingView, write) == 0x30);
static_assert(offsetof(DeviceCommandRingView, segment_end) == 0x34);
static_assert(offsetof(DeviceCommandRingView, limit) == 0x38);
static_assert(offsetof(DeviceCommandRingView, backing_base) == 0x3A38);
static_assert(offsetof(DeviceCommandRingView, segment_size) == 0x3A40);
static_assert(offsetof(DeviceCommandRingView, segment_start) == 0x3A50);
static_assert(offsetof(DeviceCommandRingView, segment_cursor) == 0x3A54);
static_assert(offsetof(DeviceCommandRingView, segment_cursor_limit) == 0x3A58);
static_assert(sizeof(DeviceCommandRingView) == 0x3A5C);
int main() { return 0; }
