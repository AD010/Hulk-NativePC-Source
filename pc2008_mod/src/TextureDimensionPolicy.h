#pragma once
#include <cstdint>
namespace hulkpc::texturecache {
// Apply limits only to replacement textures; never change the original request.
constexpr bool FitsTextureDimensions(uint32_t width,uint32_t height,
    uint32_t deviceWidth,uint32_t deviceHeight,uint32_t userLimit) noexcept {
  return width && height && deviceWidth && deviceHeight &&
      width<=deviceWidth && height<=deviceHeight &&
      (!userLimit || (width<=userLimit && height<=userLimit));
}
}
