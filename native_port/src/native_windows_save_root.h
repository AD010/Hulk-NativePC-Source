#pragma once
// Hulk save package root for Windows. The guest payload stays in its
// original byte format until a verified PC serializer exists.
// Keep the original 2008 PC HULK.sav strictly outside this namespace.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <system_error>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#ifdef _MSC_VER
// SHGetKnownFolderPath -> Shell32, CoTaskMemFree -> Ole32,
// FOLDERID_Documents is an external GUID provided by Uuid.
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Uuid.lib")
#endif
#endif

namespace hulk::native_save {
inline constexpr uint32_t kHulkTitle = 0x534507F1u;
inline constexpr uint32_t kSavedGame = 0x00000001u;

// Windows names are case-insensitive even when tests run on a POSIX host.
// Apply only to the selected native namespace, never to legacy packages.
inline bool IsMetadataDirectory(const std::filesystem::path& leaf, bool native_root) {
  if (!native_root) return false;
  auto name = leaf.wstring();
  if (name.size() != 7) return false;
  for (auto& c : name) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
  return name == L"headers";
}

inline std::filesystem::path RootUnderDocuments(
    const std::filesystem::path& documents, uint32_t title, uint32_t type) {
  if (documents.empty() || title != kHulkTitle || type != kSavedGame)
    return {};
  // Never collide with retail HULK.sav, or mix Xbox user IDs into paths.
  return documents / "SEGA" / "The Incredible Hulk" / "NativePC" /
         "SavedGames";
}

// Direct XEXRecomp NativePC stores its slot beside the official Windows PC
// saves. The separate ReXGlue compatibility route retains the legacy root.
inline std::filesystem::path FlatRootUnderDocuments(
    const std::filesystem::path& documents, uint32_t title, uint32_t type) {
  if (documents.empty() || title != kHulkTitle || type != kSavedGame)
    return {};
  return documents / "SEGA" / "The Incredible Hulk";
}

// Capacity is read from the actual chosen Documents volume, including
// redirected folders. The ABI uses uint64_t, never a synthetic HDD size.
// No fallback to a different disk if that volume becomes unavailable.
struct NativeSaveVolume {
  uint64_t capacity=0, available=0;
};
inline std::optional<NativeSaveVolume> QuerySaveVolume(
    const std::filesystem::path& root) noexcept {
  try {
    namespace fs=std::filesystem;
    if(root.empty() || !root.is_absolute())return {};
    // Save-root selection is performed at startup, but the directory itself
    // is created only when the game actually opens a save for writing. Query
    // capacity from the nearest existing directory on the same Documents
    // volume; never manufacture NativePC/SavedGames just to report free space.
    fs::path volume_root=root;
    for(;;) {
      std::error_code ec;
      const auto status=fs::status(volume_root,ec);
      if(!ec && fs::exists(status)) {
        if(!fs::is_directory(status))return {};
        break;
      }
      if(ec && ec!=std::errc::no_such_file_or_directory)return {};
      const auto parent=volume_root.parent_path();
      if(parent.empty() || parent==volume_root)return {};
      volume_root=parent;
    }
    std::error_code ec;
    const auto space=fs::space(volume_root,ec);
    if(ec || space.capacity==std::uintmax_t(-1) || space.available==std::uintmax_t(-1) ||
       space.available>space.capacity)return {};
    return NativeSaveVolume{static_cast<uint64_t>(space.capacity),
                            static_cast<uint64_t>(space.available)};
  } catch(...) {return {};}
}

// One storage owner per game session. The runtime prepares this on its
// startup thread before any game worker can access saves. Once selected,
// neither a live cvar edit nor a temporary Documents redirect can switch
// the game's active namespace mid-save.
class SessionSaveRoot {
 public:
  bool Configure(bool enabled,std::filesystem::path root) {
    if(configured_)return enabled==enabled_;
    if(enabled && (root.empty() || !root.is_absolute()))return false;
    root_=enabled?std::move(root):std::filesystem::path{};
    enabled_=enabled;
    configured_=true;
    return true;
  }
  bool Configured() const noexcept {return configured_;}
  bool Enabled() const noexcept {return configured_ && enabled_;}
  std::filesystem::path Resolve(uint32_t title,uint32_t type) const {
    if(!Enabled() || title!=kHulkTitle || type!=kSavedGame)return {};
    return root_;
  }
 private:
  std::filesystem::path root_;
  bool configured_=false,enabled_=false;
};
inline SessionSaveRoot& ActiveSessionSaveRoot() {
  static SessionSaveRoot root;
  return root;
}
inline SessionSaveRoot& ActiveFlatSessionSaveRoot() {
  static SessionSaveRoot root;
  return root;
}
inline bool PrepareWindowsRoot(bool enabled) noexcept {
  try {
    auto& session=ActiveSessionSaveRoot();
    if(session.Configured())return session.Enabled()==enabled;
    if(!enabled)return session.Configure(false,{});
#ifdef _WIN32
    PWSTR documents=nullptr;
    const HRESULT hr=SHGetKnownFolderPath(
        FOLDERID_Documents,KF_FLAG_DONT_VERIFY,nullptr,&documents);
    struct FreeDocuments {PWSTR ptr;~FreeDocuments(){if(ptr)CoTaskMemFree(ptr);}} free{documents};
    if(FAILED(hr) || !documents)return false;
    auto root=RootUnderDocuments(std::filesystem::path(documents),kHulkTitle,kSavedGame);
    if(root.empty() || !root.is_absolute())return false;
    // Do not create the save tree at launch. QuerySaveVolume validates
    // that the Documents volume is reachable; the first real save operation
    // creates the title-specific directories through its staging transaction.
    if(!QuerySaveVolume(root))return false;
    return session.Configure(true,std::move(root));
#else
    return false;
#endif
  } catch (...) {return false;}
}
inline bool PrepareFlatWindowsRoot(bool enabled) noexcept {
  try {
    auto& session=ActiveFlatSessionSaveRoot();
    if(session.Configured())return session.Enabled()==enabled;
    if(!enabled)return session.Configure(false,{});
#ifdef _WIN32
    PWSTR documents=nullptr;
    const HRESULT hr=SHGetKnownFolderPath(
        FOLDERID_Documents,KF_FLAG_DONT_VERIFY,nullptr,&documents);
    struct FreeDocuments {PWSTR ptr;~FreeDocuments(){if(ptr)CoTaskMemFree(ptr);}} free{documents};
    if(FAILED(hr) || !documents)return false;
    auto root=FlatRootUnderDocuments(std::filesystem::path(documents),kHulkTitle,kSavedGame);
    if(root.empty() || !root.is_absolute() || !QuerySaveVolume(root))return false;
    return session.Configure(true,std::move(root));
#else
    return false;
#endif
  } catch(...) {return false;}
}

inline std::filesystem::path FlatWindowsRoot(uint32_t title,uint32_t type) {
  return ActiveFlatSessionSaveRoot().Resolve(title,type);
}

inline std::filesystem::path WindowsRoot(uint32_t title,uint32_t type,bool enabled) {
  // The third argument is retained for existing source-pinned SDK callsites.
  // The startup selection is authoritative for ALL package/header accesses.
  (void)enabled;
  return ActiveSessionSaveRoot().Resolve(title,type);
}
}  // namespace hulk::native_save
