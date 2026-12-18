// Native installation-data discovery. No launch scripts and no extra user files.
#include "assets_locator.h"
#include "eor_archive.h"
#include "eor_original_archive_layout.h"
#include "native_game_data_root_store.h"
#include "native_flat_asset_path.h"

#include <array>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <stdexcept>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <bcrypt.h>
#endif

namespace hulk::assets {
namespace {
std::string Utf8Generic(const std::filesystem::path& path) {
  const auto u8=path.generic_u8string();
  return std::string(reinterpret_cast<const char*>(u8.data()),u8.size());
}
std::filesystem::path ExecutableFolder() {
#ifdef _WIN32
  std::array<wchar_t,32768> path{};
  const auto count=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
  if(!count || count>=path.size())return {};
  return std::filesystem::path(std::wstring(path.data(),count)).parent_path();
#elif defined(__linux__)
  std::error_code ec;
  const auto executable=std::filesystem::read_symlink("/proc/self/exe",ec);
  return ec?std::filesystem::path{}:executable.parent_path();
#else
  return {};
#endif
}

constexpr auto kPinnedUsaIndexSha256 = hulk::eor::kUsaGlobalIndexSha256;
std::array<std::filesystem::path, 5> UsaIndexCandidates(const std::filesystem::path& root) {
  return {root / "Data" / "INDEX.IND", root / "Assets" / "INDEX.IND",
          root / "DATA" / "XENON" / "INDEX.IND",
          root / "DATA" / "XENON" / "USENGLISH" / "INDEX.IND",
          root / "DATA" / "XENON" / "UKENGLISH" / "INDEX.IND"};
}

#if defined(_WIN32)
// Never select PAL game data for this SHA-pinned USA recomp.
bool MatchesSha256(const std::filesystem::path& file, std::string_view expected) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream) return false;
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
          &algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) return false;
  bool good = false;
  do {
    if (!BCRYPT_SUCCESS(BCryptCreateHash(
            algorithm, &hash, nullptr, 0, nullptr, 0, 0))) break;
    std::array<unsigned char, 65536> bytes{};
    bool hash_error = false;
    while (stream) {
      stream.read(reinterpret_cast<char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
      const auto n = stream.gcount();
      if (n && !BCRYPT_SUCCESS(BCryptHashData(
                   hash, bytes.data(), static_cast<ULONG>(n), 0))) {
        hash_error = true;
        break;
      }
    }
    if (hash_error || stream.bad()) break;
    std::array<unsigned char, 32> digest{};
    if (!BCRYPT_SUCCESS(BCryptFinishHash(
            hash, digest.data(), static_cast<ULONG>(digest.size()), 0))) break;
    constexpr char hex[] = "0123456789abcdef";
    std::string actual;
    actual.reserve(64);
    for (const auto byte : digest) {
      actual.push_back(hex[byte >> 4]);
      actual.push_back(hex[byte & 15]);
    }
    good = actual == expected;
  } while (false);
  if (hash) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return good;
}
// The USA global INDEX.IND is the runtime data-root identity. The XEX is
// needed only by the build-time PPC code generator and is never a runtime marker.
void AuditUsIndex(const std::filesystem::path& root,const AssetDiscoveryServices& services) {
  constexpr auto known_us = kPinnedUsaIndexSha256;
  constexpr std::string_view prior =
      "46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820";
  // Derive this internal compatibility route from authenticated content
  // every launch, never trust a stale or manually set configuration flag.
  const auto flat=hulk::eor::source::VerifiedFlatDataDirectory(root,
      [&](const auto& index){return MatchesSha256(index,known_us);});
  const auto layout=flat.empty()?std::string{}:Utf8Generic(flat.filename());
  if(!services.set_option("hulk_verified_flat_asset_directory",layout))
    services.report(true,"[HULK/ASSETS] Native flat data routing unavailable");
  else if(!layout.empty())
    services.report(false,"[HULK/ASSETS] Verified PC-style resource directory: "+layout);
  for(const auto* name:{"SEGA.USM","EOR.USM","MARVEL.USM","CRI.USM"}) {
    const auto path=root/"DATA"/"XENON"/"MOVIES"/name;
    const auto request=std::string("DATA/XENON/MOVIES/")+name;
    if(IsOriginalCriMovie(path))continue;
    if(FindOriginalIntroMovieAlias(root,request))
      services.report(false,std::string("[HULK/ASSETS] original intro movie alternate layout: ")+name);
    else
      services.report(true,std::string("[HULK/ASSETS] original intro movie unavailable or ambiguous: ")+name);
  }
  for (const auto& file : UsaIndexCandidates(root)) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) continue;
    if (MatchesSha256(file, known_us)) {
      services.report(false,"[HULK/US] User USA INDEX.IND verified: "+Utf8Generic(file));
    } else if (MatchesSha256(file, prior)) {
      services.report(true,"[HULK/US] Older Xbox INDEX.IND detected, 4250 data "
                  "differences versus user's USA index: "+Utf8Generic(file));
    } else {
      services.report(false,"[HULK/US] Additional regional INDEX.IND: "+Utf8Generic(file));
    }
  }
}
#endif

bool ContainsUsaIndex(const std::filesystem::path& folder) {
  if (folder.empty()) return false;
  for (const auto& index : UsaIndexCandidates(folder)) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(index, ec) || ec) continue;
#if defined(_WIN32)
    if (MatchesSha256(index, kPinnedUsaIndexSha256)) return true;
#else
    return true; // non-Windows development builds lack the BCrypt verifier
#endif
  }
  return false;
}

std::filesystem::path ToFolder(std::filesystem::path path) {
#if defined(_WIN32)
  const bool is_index = _wcsicmp(path.filename().c_str(), L"INDEX.IND") == 0;
#else
  const bool is_index = path.filename() == "INDEX.IND" || path.filename() == "index.ind";
#endif
  if (is_index) {
    auto root = path.parent_path();
    for (int depth = 0; depth < 5 && !root.empty(); ++depth) {
      if (ContainsUsaIndex(root)) return root;
      const auto parent = root.parent_path();
      if (parent == root) break;
      root = parent;
    }
  }
  return path;
}

// TOML basic string with forward slashes instead of Windows '\\' escapes.
#if defined(_WIN32)
std::optional<std::filesystem::path> SelectUsaIndex(
    const std::function<bool(const std::filesystem::path&)>& validate_data_root) {
  std::array<wchar_t, 32768> result{};
  OPENFILENAMEW request{};
  request.lStructSize = sizeof(request);
  request.lpstrFilter =
      L"USA INDEX.IND\0INDEX.IND\0All files\0*.*\0\0";
  request.lpstrFile = result.data();
  request.nMaxFile = static_cast<DWORD>(result.size());
  request.lpstrTitle = L"Select the original USA INDEX.IND";
  request.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                  OFN_NOCHANGEDIR | OFN_EXPLORER;
  if (!GetOpenFileNameW(&request)) {
    const auto code = CommDlgExtendedError();
    if (code != 0) {
      MessageBoxW(nullptr, L"Could not open the Windows file picker.",
                  L"Hulk NativePC", MB_OK | MB_ICONERROR);
    }
    return std::nullopt;
  }
  const std::filesystem::path selected(result.data());
  const auto folder = ToFolder(selected);
  if (_wcsicmp(selected.filename().c_str(), L"INDEX.IND") != 0 ||
      !ContainsUsaIndex(folder)) {
    MessageBoxW(nullptr,
                L"Select the pinned USA INDEX.IND from The Incredible Hulk data folder.",
                L"Hulk NativePC", MB_OK | MB_ICONWARNING);
    return std::nullopt;
  }
  if (validate_data_root) {
    bool accepted=false;
    try {accepted=validate_data_root(folder);} catch(...) {accepted=false;}
    if(!accepted) {
      MessageBoxW(nullptr,
          L"The USA INDEX.IND is valid, but this folder does not contain the required original game resources. Keep MODELS.ARC and TEXTURES.ARC with the USA data and select its INDEX.IND.",
          L"Hulk NativePC — Incomplete Game Data", MB_OK | MB_ICONWARNING);
      return std::nullopt;
    }
  }
  return folder;
}
#endif
}  // namespace

bool IsPinnedUsaIndex(const std::filesystem::path& original_index) noexcept {
#ifdef _WIN32
  try {
    if (original_index.empty()) return false;
    return MatchesSha256(original_index, kPinnedUsaIndexSha256);
  } catch (...) {
    return false;
  }
#else
  (void)original_index;
  return false; // no trusted sha256 provider on this platform
#endif
}

std::optional<std::filesystem::path> LocateOrSelectGameData(
    const std::filesystem::path& configured,
    const std::filesystem::path& preferred,
    const std::filesystem::path& config_toml,
    const AssetDiscoveryServices& services) {
  if(!services.set_option || !services.report)return std::nullopt;
  const auto acceptable=[&](const std::filesystem::path& folder) {
    if(!ContainsUsaIndex(folder))return false;
    if(!services.validate_data_root)return true;
    try {return services.validate_data_root(folder);}
    catch(...) {return false;}
  };
  // Honor the already loaded user configuration before portable discovery.
  // A valid global USA index is not enough for callers that also need the
  // original graphics archives: keep searching rather than accepting an
  // incomplete folder and failing later during Vulkan startup.
  if (!configured.empty()) {
    const auto candidate = ToFolder(configured);
    if (acceptable(candidate)) {
#if defined(_WIN32)
      AuditUsIndex(candidate,services);
#endif
      return candidate;
    }
    services.report(true,"[HULK/US] Configured USA data root is invalid or lacks required original resources: "+
                    Utf8Generic(candidate));
  }
  const auto preferred_dir = ToFolder(preferred);
  if (acceptable(preferred_dir)) {
#if defined(_WIN32)
    AuditUsIndex(preferred_dir,services);
#endif
    return preferred_dir;
  }

  const auto exe=ExecutableFolder();
  const std::array<std::filesystem::path, 4> candidates = {
      exe / "game", exe, exe.parent_path() / "game", exe.parent_path()};
  if(!exe.empty())for (const auto& candidate : candidates) {
    if (acceptable(candidate)) {
#if defined(_WIN32)
      AuditUsIndex(candidate,services);
#endif
      return candidate;
    }
  }

#if defined(_WIN32)
  const auto selected = SelectUsaIndex(services.validate_data_root);
  if (!selected) return std::nullopt;
  const auto folder = std::filesystem::absolute(*selected);
  AuditUsIndex(folder,services);

  // Save into the existing and ONLY TOML, never a sidecar or new script.
  // Sync the live cvar too, so ReXGlue's F4 "Save" doesn't lose the path.
  (void)services.set_option("game_data_root",Utf8Generic(folder));
  if (!config::SaveGameDataRoot(config_toml, folder)) {
    services.report(true,"[HULK/ASSETS] Could not save directory to "+Utf8Generic(config_toml));
    MessageBoxW(nullptr,
        L"The game will launch, but Windows could not save the asset path."
        L" Please check write permissions for incredible_hulk.toml.",
        L"Hulk NativePC", MB_OK | MB_ICONWARNING);
  } else {
    services.report(false,"[HULK/ASSETS] Saved game data root in incredible_hulk.toml");
  }
  return folder;
#else
  (void)config_toml;
  return std::nullopt;
#endif
}
}  // namespace hulk::assets
