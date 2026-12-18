#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "hulk_guest_image_format.h"
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
constexpr DWORD kMaximumEncodedImage = 768u << 20;
constexpr WORD kNeutralLanguage = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
constexpr wchar_t kGuestImageType[] = L"HULK_PC_GUEST_IMAGE";

bool ReadFile(const std::filesystem::path& path, std::vector<uint8_t>& bytes,
              std::string& error) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) {
    error = "guest-image input is not a regular file";
    return false;
  }
  const uintmax_t size = std::filesystem::file_size(path, ec);
  if (ec || !size || size > kMaximumEncodedImage ||
      size > std::numeric_limits<DWORD>::max()) {
    error = "guest-image input has an invalid or excessive size";
    return false;
  }
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    error = "cannot open guest-image input";
    return false;
  }
  bytes.resize(static_cast<size_t>(size));
  input.read(reinterpret_cast<char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  if (!input) {
    error = "cannot read the complete guest-image input";
    return false;
  }
  return true;
}

bool Decode(const std::vector<uint8_t>& bytes, std::string_view expected_sha1,
            std::string& error) {
  xex::Image image;
  return hulk::xexrecomp::DecodeBuiltinGuestImage(
      bytes.data(), bytes.size(), expected_sha1, image, error);
}

bool VerifyEmbeddedResource(const std::filesystem::path& executable,
                            const std::vector<uint8_t>& expected,
                            std::string_view expected_sha1,
                            std::string& error) {
  const HMODULE module = LoadLibraryExW(
      executable.c_str(), nullptr,
      LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!module) {
    error = "cannot reopen the linked executable as a PE resource image (Win32 " +
            std::to_string(GetLastError()) + ")";
    return false;
  }

  bool ok = false;
  const HRSRC resource = FindResourceExW(
      module, kGuestImageType,
      MAKEINTRESOURCEW(hulk::xexrecomp::kBuiltinImageResourceId),
      kNeutralLanguage);
  if (!resource) {
    error = "linked PE has no neutral-language HULK_PC_GUEST_IMAGE/101 resource (Win32 " +
            std::to_string(GetLastError()) + ")";
  } else {
    const DWORD size = SizeofResource(module, resource);
    const HGLOBAL loaded = size ? LoadResource(module, resource) : nullptr;
    const auto* bytes = loaded
        ? static_cast<const uint8_t*>(LockResource(loaded))
        : nullptr;
    if (size != expected.size() || !bytes ||
        std::memcmp(bytes, expected.data(), expected.size()) != 0) {
      error = "linked PE guest-image resource does not byte-match the authenticated build input";
    } else {
      ok = Decode(std::vector<uint8_t>(bytes, bytes + size), expected_sha1, error);
      if (!ok && error.empty()) {
        error = "linked PE guest-image resource failed format validation";
      }
    }
  }
  FreeLibrary(module);
  return ok;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 4) {
    std::wcerr << L"usage: hulk_embed_guest_image <executable> <encoded-image> <expected-sha1>\n";
    return 2;
  }

  std::string expected_sha1;
  for (const wchar_t character : std::wstring_view(argv[3])) {
    if (character > 0x7f) {
      std::cerr << "expected USA SHA-1 must be ASCII\n";
      return 2;
    }
    expected_sha1.push_back(static_cast<char>(character));
  }

  const std::filesystem::path executable(argv[1]);
  const std::filesystem::path image_path(argv[2]);
  std::vector<uint8_t> encoded;
  std::string error;
  if (!ReadFile(image_path, encoded, error)) {
    std::cerr << "guest-image embedding failed: " << error << "\n";
    return 1;
  }
  if (!Decode(encoded, expected_sha1, error)) {
    std::cerr << "refusing to embed an unauthenticated or malformed USA guest image: "
              << error << "\n";
    return 1;
  }

  HANDLE update = BeginUpdateResourceW(executable.c_str(), FALSE);
  if (!update) {
    std::cerr << "BeginUpdateResourceW failed (Win32 " << GetLastError() << ")\n";
    return 1;
  }
  if (!UpdateResourceW(
          update, kGuestImageType,
          MAKEINTRESOURCEW(hulk::xexrecomp::kBuiltinImageResourceId),
          kNeutralLanguage, encoded.data(),
          static_cast<DWORD>(encoded.size()))) {
    const DWORD code = GetLastError();
    EndUpdateResourceW(update, TRUE);
    std::cerr << "UpdateResourceW failed (Win32 " << code << ")\n";
    return 1;
  }
  if (!EndUpdateResourceW(update, FALSE)) {
    std::cerr << "EndUpdateResourceW failed (Win32 " << GetLastError() << ")\n";
    return 1;
  }

  if (!VerifyEmbeddedResource(executable, encoded, expected_sha1, error)) {
    std::cerr << "final PE resource verification failed: " << error << "\n";
    return 1;
  }

  std::cout << "[HULK/XEX-EMBED] authenticated USA guest image embedded and re-read "
            << "from incredible_hulk.exe; " << encoded.size()
            << " bytes, SHA-1 " << expected_sha1 << "\n";
  return 0;
}
