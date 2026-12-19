#include "../native_port/src/eor_fsb3_xma.h"
#include <cassert>

int main() {
  const hulk::eor::audio::Fsb3Sample console_sample{};
  assert(!hulk::eor::audio::DecodeOriginalFsb3Xma(console_sample));
}
