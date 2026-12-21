#include "../native_port/src/eor_native_raster.h"
#include <cassert>
#include <cmath>
#include <limits>

using namespace hulk::eor::native;

int main() {
  const Size source{16, 12};
  const Rect destination{7, 11, 32, 24};
  RasterWindow window{0, 0, 16, 12, 0, 1, false, {}};
  auto mapped = MapRasterWindow(window, source, destination);
  assert(mapped && mapped->x == 7 && mapped->y == 11);
  assert(mapped->width == 32 && mapped->height == 24);
  assert(mapped->scissor.left == 7 && mapped->scissor.top == 11);
  assert(mapped->scissor.width == 32 && mapped->scissor.height == 24);
  assert(CoversFullRaster(window, source));
  assert(FitsHostViewportLimits(*mapped, {32, 24, -16, 64}));
  assert(!FitsHostViewportLimits(*mapped, {31, 24, -16, 64}));
  assert(!FitsHostViewportLimits(*mapped, {32, 24, -16, 34}));

  window.scissor_enabled = true;
  window.scissor = {-2, -3, 18, 14};
  assert(CoversFullRaster(window, source));
  window.scissor = {2, 3, 9, 8};
  assert(!CoversFullRaster(window, source));
  mapped = MapRasterWindow(window, source, destination);
  assert(mapped && mapped->scissor.left == 11 && mapped->scissor.top == 17);
  assert(mapped->scissor.width == 14 && mapped->scissor.height == 10);

  // Compare half-open coverage with exact integer pixel-center arithmetic.
  // Quarter-pixel source edges include negative and off-target viewports.
  for (int x = -12; x <= 72; ++x) for (int w = 0; w <= 76; w += 4) {
    for (bool clip : {false, true}) {
      RasterWindow v{float(x)/4, 0, float(w)/4, 12, 0, 1, clip, {2, 1, 13, 11}};
      const auto result = MapRasterWindow(v, source, destination);
      assert(result);
      for (int pixel = 0; pixel < 32; ++pixel) {
        const int center = 2 * (2 * pixel + 1) * int(source.width);
        bool expected = center >= x * 32 && center < (x + w) * 32;
        if (clip) expected = expected && center >= 2 * 4 * 32 && center < 13 * 4 * 32;
        const int host_pixel = pixel + int(destination.left);
        const bool actual = host_pixel >= int(result->scissor.left) &&
            host_pixel < int(result->scissor.left + result->scissor.width);
        assert(actual == expected);
      }
    }
  }
  window = {40, 0, 8, 12, 0, 1, false, {}};
  mapped = MapRasterWindow(window, source, destination);
  assert(mapped && mapped->x == 87 && mapped->scissor.width == 0);
  window = {2, 3, 0, 4, 0, 1, false, {}};
  mapped = MapRasterWindow(window, source, destination);
  assert(mapped && mapped->width == 32 && mapped->scissor.width == 0);
  assert(!MapRasterWindow(window, {0, 12}, destination));
  assert(!MapRasterWindow(window, source, {16383, 0, 2, 1}));
  window.x = std::numeric_limits<float>::quiet_NaN();
  assert(!MapRasterWindow(window, source, destination));
  window = {0, 0, 1, 1, -0.1f, 1, false, {}};
  assert(!MapRasterWindow(window, source, destination));
}
