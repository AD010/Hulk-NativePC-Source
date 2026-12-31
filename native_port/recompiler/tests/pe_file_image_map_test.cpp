#include "hulk_pe_file_image.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {
void Put16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
    b.at(at) = std::uint8_t(v);
    b.at(at + 1u) = std::uint8_t(v >> 8u);
}
void Put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b.at(at + i) = std::uint8_t(v >> (8u * i));
}
std::vector<std::uint8_t> SyntheticPe() {
    std::vector<std::uint8_t> b(0x900u, 0);
    b[0] = 'M'; b[1] = 'Z'; Put32(b, 0x3c, 0x80);
    b[0x80] = 'P'; b[0x81] = 'E';
    Put16(b, 0x84, 0x1f2); Put16(b, 0x86, 2); Put16(b, 0x94, 0xe0);
    const std::size_t o = 0x98;
    Put16(b, o, 0x10b); Put32(b, o + 56, 0x5000); Put32(b, o + 60, 0x200);
    const std::size_t s = o + 0xe0;
    std::memcpy(b.data() + s, ".text", 5);
    Put32(b, s + 8, 0x300); Put32(b, s + 12, 0x1000);
    Put32(b, s + 16, 0x200); Put32(b, s + 20, 0x200);
    Put32(b, s + 36, 0x60000020);
    std::memcpy(b.data() + s + 40, ".data", 5);
    Put32(b, s + 48, 0x800); Put32(b, s + 52, 0x3000);
    Put32(b, s + 56, 0x100); Put32(b, s + 60, 0x700);
    Put32(b, s + 76, 0xc0000040);
    for (std::size_t i = 0; i < 0x200; ++i) b[0x200 + i] = std::uint8_t(0x31u + i);
    for (std::size_t i = 0; i < 0x100; ++i) b[0x700 + i] = std::uint8_t(0xa5u ^ i);
    return b;
}
void ExpectRejected(std::vector<std::uint8_t> input, std::size_t size) {
    const auto original = input;
    std::string error;
    assert(!hulk::xex_image::MapPeFileImageToLoadedImage(input, size, error));
    assert(!error.empty());
    assert(input == original); // failure is atomic
}

void PutBe16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
    b.at(at) = std::uint8_t(v >> 8u);
    b.at(at + 1u) = std::uint8_t(v);
}
void PutBe32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b.at(at + i) = std::uint8_t(v >> (24u - 8u * i));
}
std::vector<std::uint8_t> SyntheticXexImports() {
    std::vector<std::uint8_t> xex(0x90u, 0);
    std::memcpy(xex.data(), "XEX2", 4);
    PutBe32(xex, 0x14u, 1u);
    PutBe32(xex, 0x18u, 0x000103ffu);
    PutBe32(xex, 0x1cu, 0x40u);
    PutBe32(xex, 0x44u, 8u);       // module-name bytes
    PutBe32(xex, 0x48u, 1u);       // import-library count
    std::memcpy(xex.data() + 0x4cu, "xam.xex", 8u);
    PutBe32(xex, 0x54u, 0x30u);    // 0x28 header + two record VAs
    PutBe16(xex, 0x54u + 0x24u, 0u);
    PutBe16(xex, 0x54u + 0x26u, 2u);
    PutBe32(xex, 0x54u + 0x28u, 0x82001000u);
    PutBe32(xex, 0x54u + 0x2cu, 0x82001004u);
    return xex;
}
void RunImportOverlaySyntheticTest() {
    auto raw = SyntheticPe();
    raw.resize(0x1100u, 0);
    // Retail XEX import words live in file-image slots indexed by VA-ImageBase,
    // not at the PE section's PointerToRawData-derived loaded location.
    raw[0x1000u] = 0x00; raw[0x1001u] = 0x00;
    raw[0x1002u] = 0x00; raw[0x1003u] = 0x42; // data import ordinal 0x42
    raw[0x1004u] = 0x01; raw[0x1005u] = 0x01;
    raw[0x1006u] = 0x00; raw[0x1007u] = 0x43; // function import ordinal 0x43
    const auto file_image = raw;
    std::string error;
    assert(hulk::xex_image::MapPeFileImageToLoadedImage(raw, 0x6000u, error));
    assert(raw[0x1000u] != file_image[0x1000u] ||
           raw[0x1001u] != file_image[0x1001u] ||
           raw[0x1002u] != file_image[0x1002u] ||
           raw[0x1003u] != file_image[0x1003u]);
    const auto xex = SyntheticXexImports();
    assert(hulk::xex_image::RestoreXexImportRecordSlots(
        xex, file_image, raw, 0x82000000u, error));
    assert(error.empty());
    const auto word0 = (std::uint32_t(raw[0x1000u]) << 24u) |
        (std::uint32_t(raw[0x1001u]) << 16u) |
        (std::uint32_t(raw[0x1002u]) << 8u) | raw[0x1003u];
    const auto word1 = (std::uint32_t(raw[0x1004u]) << 24u) |
        (std::uint32_t(raw[0x1005u]) << 16u) |
        (std::uint32_t(raw[0x1006u]) << 8u) | raw[0x1007u];
    assert(word0 == 0x00000042u && word1 == 0x01010043u);

    auto malformed = xex;
    PutBe32(malformed, 0x54u + 0x28u, 0x83000000u);
    const auto before = raw;
    assert(!hulk::xex_image::RestoreXexImportRecordSlots(
        malformed, file_image, raw, 0x82000000u, error));
    assert(raw == before); // import overlay is failure-atomic
}

void RunSyntheticTests() {
    auto file = SyntheticPe();
    std::string error;
    assert(hulk::xex_image::MapPeFileImageToLoadedImage(file, 0x6000, error));
    assert(error.empty() && file.size() == 0x6000);
    // The .text source file offset (0x200) differs from its RVA (0x1000).
    for (std::size_t i = 0; i < 0x200; ++i)
        assert(file[0x1000 + i] == std::uint8_t(0x31u + i));
    // Raw file padding is not copied beyond VirtualSize; the virtual tail is zero.
    assert(file[0x1200] == 0);
    // .data is zero-filled from VirtualSize beyond its 0x100 file-backed bytes.
    for (std::size_t i = 0; i < 0x100; ++i)
        assert(file[0x3000 + i] == std::uint8_t(0xa5u ^ i));
    assert(file[0x3100] == 0 && file[0x37ff] == 0);
    assert(file[0x200] == 0 && file[0x700] == 0); // raw locations are not loaded RVAs

    auto bad = SyntheticPe(); Put32(bad, 0x3c, 0xfffffff0u);
    ExpectRejected(std::move(bad), 0x6000);
    bad = SyntheticPe(); Put32(bad, 0x98 + 56, 0x3000);
    ExpectRejected(std::move(bad), 0x6000);
    bad = SyntheticPe(); Put32(bad, 0x98 + 0xe0 + 20, 0x8f0);
    ExpectRejected(std::move(bad), 0x6000);
    bad = SyntheticPe(); Put32(bad, 0x98 + 0xe0 + 12, 0x3000);
    ExpectRejected(std::move(bad), 0x6000); // virtual overlap
    bad = SyntheticPe(); Put16(bad, 0x98, 0x20b);
    ExpectRejected(std::move(bad), 0x6000);
}
void RunUsaFile(const char* path) {
    std::ifstream input(path, std::ios::binary);
    assert(input && "cannot open USA PE file image");
    std::vector<std::uint8_t> file(std::istreambuf_iterator<char>(input), {});
    assert(file.size() == 21594112u);
    // PE .text: RVA 0x1B2000, raw pointer 0x1A6600, VirtualSize 0xBAF523.
    const std::array<std::uint8_t, 32> raw_text = [&] {
        std::array<std::uint8_t, 32> a{};
        std::copy_n(file.begin() + 0x1a6600, a.size(), a.begin());
        return a;
    }();
    const std::array<std::uint8_t, 32> wrong_text = [&] {
        std::array<std::uint8_t, 32> a{};
        std::copy_n(file.begin() + 0x1b2000, a.size(), a.begin());
        return a;
    }();
    assert(raw_text != wrong_text);
    const std::array<std::uint8_t, 32> raw_xidata = [&] {
        std::array<std::uint8_t, 32> a{};
        std::copy_n(file.begin() + 0x104600, a.size(), a.begin());
        return a;
    }();
    const std::array<std::uint8_t, 32> wrong_xidata = [&] {
        std::array<std::uint8_t, 32> a{};
        std::copy_n(file.begin() + 0x110000, a.size(), a.begin());
        return a;
    }();
    assert(raw_xidata != wrong_xidata);
    std::string error;
    assert(hulk::xex_image::MapPeFileImageToLoadedImage(file, 0x14a0000u, error));
    assert(error.empty() && file.size() == 0x14a0000u);
    assert(std::equal(raw_text.begin(), raw_text.end(), file.begin() + 0x1b2000));
    assert(std::equal(raw_xidata.begin(), raw_xidata.end(), file.begin() + 0x110000));
    std::cout << "USA PE mapped: loaded_size=" << file.size()
              << " text_raw=0x1A6600 text_rva=0x1B2000"
              << " text_prefix=source-backed and distinct from raw-RVA read\n";
}
}
int main(int argc, char** argv) {
    RunSyntheticTests();
    RunImportOverlaySyntheticTest();
    if (argc > 1) RunUsaFile(argv[1]);
    std::cout << "PE file-image mapping tests passed\n";
}
