#pragma once
#include "xex/xex.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace hulk::xexrecomp {
inline constexpr uint32_t kBuiltinImageResourceId=101u;
bool EncodeBuiltinGuestImage(const xex::Image&,std::string_view,std::vector<uint8_t>&,std::string&) noexcept;
bool DecodeBuiltinGuestImage(const uint8_t*,size_t,std::string_view,xex::Image&,std::string&) noexcept;
}
