#include "hulk_guest_image_format.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace {
void StoreBe32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
  assert(offset <= bytes.size() && bytes.size() - offset >= 4u);
  bytes[offset + 0] = uint8_t(value >> 24);
  bytes[offset + 1] = uint8_t(value >> 16);
  bytes[offset + 2] = uint8_t(value >> 8);
  bytes[offset + 3] = uint8_t(value);
}

xex::Image Sample() {
  xex::Image image;
  image.header.resize(0x40, 0);
  std::memcpy(image.header.data(), "XEX2", 4);
  image.memory.resize(0x1000, 0);
  image.memory[0] = 'M';
  image.memory[1] = 'Z';
  image.base = 0x82000000u;
  image.entry = image.base + 0x100u;
  image.module_flags = 0x1234u;
  image.image_flags = 0x5678u;
  image.title_id = 0x5841093fu;
  image.stack_size = 0x100000u;
  image.heap_size = 0x200000u;
  image.pdata = image.base + 0x400u;
  image.pdata_size = 16u;
  image.tls = {2u, image.base + 0x500u, 24u, 16u};
  image.sections.push_back({".text", image.base + 0x100u, 0x100u, 0x60000020u});
  image.libraries.push_back({"xbdm", 2u, 0u, 1u, 0u});

  // HULKPC01 v2 retains the original big-endian XEX descriptor word in both
  // the loaded guest image and the serialized import metadata.
  constexpr uint32_t kFunctionSourceWord = 0x01000123u;
  constexpr uint32_t kVariableSourceWord = 0x00000124u;
  StoreBe32(image.memory, 0x200u, kFunctionSourceWord);
  StoreBe32(image.memory, 0x204u, kVariableSourceWord);

  xex::ImportLibrary imports;
  imports.name = "xboxkrnl.exe";
  imports.version = 0x6534u;
  imports.min_version = 0x6534u;
  imports.imports.emplace_back();
  auto& function = imports.imports.back();
  function.record = image.base + 0x200u;
  function.ordinal = 0x123u;
  function.function = true;
  function.source_word = kFunctionSourceWord;
  imports.imports.emplace_back();
  auto& variable = imports.imports.back();
  variable.record = image.base + 0x204u;
  variable.ordinal = 0x124u;
  variable.function = false;
  variable.source_word = kVariableSourceWord;
  image.import_libraries.push_back(imports);
  image.resources.push_back({"$xtimage", 0x400u, 0x40u});
  return image;
}
}

int main() {
  const std::string sha(40, 'a');
  std::string error;
  auto source = Sample();
  std::vector<uint8_t> encoded;
  assert(hulk::xexrecomp::EncodeBuiltinGuestImage(source, sha, encoded, error));

  xex::Image decoded;
  assert(hulk::xexrecomp::DecodeBuiltinGuestImage(
      encoded.data(), encoded.size(), sha, decoded, error));
  assert(decoded.header == source.header && decoded.memory == source.memory);
  assert(decoded.base == source.base && decoded.entry == source.entry &&
         decoded.title_id == source.title_id);
  assert(decoded.tls.raw_data == source.tls.raw_data &&
         decoded.pdata_size == source.pdata_size);
  assert(decoded.sections.size() == 1 && decoded.sections[0].name == ".text");
  assert(decoded.libraries.size() == 1 && decoded.libraries[0].name == "xbdm");
  assert(decoded.import_libraries.size() == 1 &&
         decoded.import_libraries[0].imports.size() == 2);
  assert(decoded.import_libraries[0].imports[0].source_word == 0x01000123u);
  assert(decoded.import_libraries[0].imports[1].source_word == 0x00000124u);
  assert(decoded.resources.size() == 1 && decoded.resources[0].name == "$xtimage");

  // Corrupt the serialized source_word only. The retained XEX basefile bytes
  // remain unchanged, so the production C++ decoder must reject the mismatch.
  auto bad_source_word = encoded;
  const std::vector<uint8_t> first_record = {
      0x00, 0x02, 0x00, 0x82,  // record VA 0x82000200 (little-endian)
      0x23, 0x01,              // ordinal 0x0123
      0x01, 0x00,              // function flag and reserved byte
      0x23, 0x01, 0x00, 0x01   // source_word 0x01000123 (little-endian)
  };
  auto record = std::search(
      bad_source_word.begin(), bad_source_word.end(),
      first_record.begin(), first_record.end());
  assert(record != bad_source_word.end());
  assert(std::search(record + 1, bad_source_word.end(),
                     first_record.begin(), first_record.end()) == bad_source_word.end());
  const auto source_word_offset =
      size_t(std::distance(bad_source_word.begin(), record)) + 8u;
  bad_source_word[source_word_offset] ^= 1u;
  xex::Image rejected;
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(
      bad_source_word.data(), bad_source_word.size(), sha, rejected, error));
  assert(error ==
      "embedded USA import source word disagrees with retained XEX basefile bytes");

  auto truncated = encoded;
  truncated.pop_back();
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(
      truncated.data(), truncated.size(), sha, rejected, error));
  auto wrong_hash = sha;
  wrong_hash[0] = 'b';
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(
      encoded.data(), encoded.size(), wrong_hash, rejected, error));
  auto trailing = encoded;
  trailing.push_back(0);
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(
      trailing.data(), trailing.size(), sha, rejected, error));
  auto bad_version = encoded;
  bad_version[8] = 1;  // v1 is not accepted by the HULKPC01 v2 decoder.
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(
      bad_version.data(), bad_version.size(), sha, rejected, error));

  auto bad_source = Sample();
  bad_source.sections[0].va = 0x81000000u;
  assert(!hulk::xexrecomp::EncodeBuiltinGuestImage(
      bad_source, sha, encoded, error));
  assert(!hulk::xexrecomp::EncodeBuiltinGuestImage(
      source, "not-a-sha1", encoded, error));
  return 0;
}
