// Native installation-data discovery. No launch scripts and no extra user files.
#include "assets_locator.h"
#include "eor_archive.h"
#include "eor_original_archive_layout.h"
#include "native_game_data_root_store.h"
#include "native_flat_asset_path.h"
#include "native_game_data_root_layout.h"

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
auto UsaIndexCandidates(const std::filesystem::path& root) {
  return hulk::assets::layout::UsaIndexCandidates(root);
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

bool VerifyPinnedUsaIndex(const std::filesystem::path& index) {
#if defined(_WIN32)
  return MatchesSha256(index, kPinnedUsaIndexSha256);
#else
  (void)index;
  return true; // non-Windows development builds lack the BCrypt verifier
#endif
}
bool ContainsUsaIndex(const std::filesystem::path& folder) {
  return hulk::assets::layout::ContainsPinnedUsaIndex(folder,VerifyPinnedUsaIndex);
}

std::filesystem::path ToFolder(std::filesystem::path path) {
  return hulk::assets::layout::NormalizeGameRoot(
      std::move(path),VerifyPinnedUsaIndex);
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

std::optional<std::filesystem::path> PublishGameDataRoot(
    const std::filesystem::path& selected,
    const std::filesystem::path& config_toml,
    const AssetDiscoveryServices& services) {
  std::error_code ec;
  auto absolute=std::filesystem::absolute(selected,ec);
  if(ec || absolute.empty()) {
    services.report(true,"[HULK/ASSETS] Could not resolve discovered USA root to an absolute path");
    return std::nullopt;
  }
  absolute=absolute.lexically_normal();
  if(!services.set_option("game_data_root",Utf8Generic(absolute))) {
    services.report(true,"[HULK/ASSETS] Could not publish the resolved USA root to the live game_data_root setting");
    return std::nullopt;
  }
  if(!config_toml.empty() && !config::SaveGameDataRoot(config_toml,absolute)) {
    services.report(true,"[HULK/ASSETS] Could not persist the resolved USA root in incredible_hulk.toml; this session retains the live path");
  } else if(!config_toml.empty()) {
    services.report(false,"[HULK/ASSETS] Resolved USA data root saved in incredible_hulk.toml");
  }
  return absolute;
}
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
  const auto finish=[&](const std::filesystem::path& candidate,
                        bool require_publish)->std::optional<std::filesystem::path> {
    auto published=PublishGameDataRoot(candidate,config_toml,services);
    if(!published && require_publish)return std::nullopt;
    const auto result=published?*published:candidate;
#if defined(_WIN32)
    AuditUsIndex(result,services);
#endif
    return result;
  };

  // Honor the already loaded user configuration before portable discovery.
  // Normalize old direct-Data/INDEX paths and persist the canonical game root.
  if(!configured.empty()) {
    const auto candidate=ToFolder(configured);
    if(acceptable(candidate)) {
      auto result=finish(candidate,false);
      if(result)return result;
    } else {
      services.report(true,"[HULK/US] Configured USA data root is invalid or lacks required original resources: "+
                      Utf8Generic(candidate));
    }
  }

  if(!preferred.empty()) {
    const auto candidate=ToFolder(preferred);
    if(acceptable(candidate)) {
      if(auto result=finish(candidate,true))return result;
      services.report(true,"[HULK/ASSETS] Preferred USA root was valid but could not be shared with the guest and Vulkan host");
    }
  }

  const auto exe=ExecutableFolder();
  std::error_code cwd_error;
  const auto cwd=std::filesystem::current_path(cwd_error);
  const auto candidates=hulk::assets::layout::GameRootCandidates(
      exe,cwd_error?std::filesystem::path{}:cwd);
  for(const auto& raw:candidates) {
    if(raw.empty())continue;
    const auto candidate=ToFolder(raw);
    if(!acceptable(candidate))continue;
    if(auto result=finish(candidate,true))return result;
    services.report(true,"[HULK/ASSETS] Discovered USA root could not be shared with the guest and Vulkan host: "+
                    Utf8Generic(candidate));
  }

#if defined(_WIN32)
  const auto selected=SelectUsaIndex(services.validate_data_root);
  if(!selected)return std::nullopt;
  const auto folder=ToFolder(*selected);
  if(!acceptable(folder))return std::nullopt;
  return finish(folder,true);
#else
  (void)config_toml;
  return std::nullopt;
#endif
}
}  // namespace hulk::assets
