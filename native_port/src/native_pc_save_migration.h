#pragma once
// One-time, copy-only migration from the exact legacy loose save namespace.
// Never read a retail PC save as a recomp slot, choose a profile by timestamp,
// delete a legacy file, replace an existing destination or resurrect a deleted slot.
#include "native_save_metadata.h"
#include "native_save_commit.h"
#include <array>
#include <fstream>
#include <filesystem>
#include <vector>
#include <stdexcept>
#include <utility>
#include <string_view>

namespace hulk::save {
enum class MigrationResult { AlreadyInitialized, NewGame, Copied, Conflict, IoFailure };
namespace migration_detail {
namespace fs=std::filesystem;
inline bool Exists(const fs::path& path) {
  std::error_code ec;
  const auto status=fs::symlink_status(path,ec);
  if(ec && ec!=std::errc::no_such_file_or_directory)
    throw fs::filesystem_error("Cannot inspect save",path,ec);
  return fs::exists(status);
}
inline bool ProfileName(const fs::path& leaf) {
  const auto name=leaf.wstring();
  if(name.size()!=16)return false;
  for(auto c:name)
    if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F')))return false;
  return true;
}
inline std::vector<uint8_t> Read(const fs::path& path,size_t maximum) {
  if(!fs::is_regular_file(fs::symlink_status(path)))throw std::runtime_error("Not a loose save file");
  const auto size=fs::file_size(path);
  if(!size || size>maximum)throw std::runtime_error("Save file size invalid");
  std::ifstream f(path,std::ios::binary);
  std::vector<uint8_t> out(static_cast<size_t>(size));
  if(!f.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(out.size())) ||
     f.peek()!=std::char_traits<char>::eof() || f.bad())
    throw std::runtime_error("Incomplete save read");
  return out;
}
}
inline MigrationResult MigrateLegacyProgressOnce(const std::filesystem::path& root,
    const std::array<std::filesystem::path,2>& legacy_roots) noexcept {
  using namespace migration_detail;
  try {
    if(root.empty() || !root.is_absolute())return MigrationResult::IoFailure;
    fs::create_directories(root);
    if(!fs::is_directory(fs::symlink_status(root)))return MigrationResult::IoFailure;
    const auto marker=root/"migration-v1.done";
    const auto slot=root/"HULK.SAV";
    const auto target=slot/"HULK.SAV";
    const auto header=root/"Headers"/"HULK.SAV.header";
    constexpr std::string_view done="HULK-MIGRATION-1";
    if(Exists(marker)) {
      const auto bytes=Read(marker,done.size());
      return std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size())==done?
          MigrationResult::AlreadyInitialized:MigrationResult::IoFailure;
    }
    const auto mark=[&](){return CommitMetadata(marker,done.data(),done.size(),false);};
    // An existing COMPLETE native slot always wins. An incomplete copy
    // must not mark migration done or turn a failed write into a new game.
    if(Exists(slot) || Exists(header)) {
      if(!fs::is_directory(fs::symlink_status(slot)) || !Exists(target))
        return MigrationResult::IoFailure;
      const auto bytes=Read(target,kLegacyProgressMaximum);
      if(!ValidOriginalUsaProgress(bytes.data(),bytes.size()))return MigrationResult::IoFailure;
      // An absent header is an intentional directory-only fallback. An
      // existing invalid header is not: the game enumerator rejects it.
      // Do not permanently mark this slot migrated until it is readable.
      if(Exists(header)) {
        if(!fs::is_directory(fs::symlink_status(header.parent_path())))
          return MigrationResult::IoFailure;
        const auto metadata=Read(header,kLegacyMetadataSize);
        if(!DecodeCompatibleSaveMetadata(metadata.data(),metadata.size()))
          return MigrationResult::IoFailure;
      }
      return mark()?MigrationResult::AlreadyInitialized:MigrationResult::IoFailure;
    }
    std::vector<uint8_t> selected;
    for(const auto& base:legacy_roots) {
      if(base.empty() || !Exists(base))continue;
      if(!fs::is_directory(fs::symlink_status(base)))return MigrationResult::IoFailure;
      for(const auto& profile:fs::directory_iterator(base)) {
        if(!ProfileName(profile.path().filename()) ||
           !fs::is_directory(profile.symlink_status()))continue;
        const auto title=profile.path()/"534507F1";
        const auto type=title/"00000001";
        const auto legacy_slot=type/"HULK.SAV";
        const auto legacy_header=title/"Headers"/"00000001"/"HULK.SAV.header";
        // A header with no corresponding loose payload is NOT an empty
        // profile. Do not write the irreversible NewGame marker and hide
        // an incomplete/temporarily unavailable save from later migration.
        if(!Exists(legacy_slot)) {
          if(Exists(legacy_header))return MigrationResult::IoFailure;
          continue;
        }
        if(!fs::is_directory(fs::symlink_status(title)) ||
           !fs::is_directory(fs::symlink_status(type)) ||
           !fs::is_directory(fs::symlink_status(legacy_slot)))return MigrationResult::IoFailure;
        auto bytes=Read(legacy_slot/"HULK.SAV",kLegacyProgressMaximum);
        if(!ValidOriginalUsaProgress(bytes.data(),bytes.size()))return MigrationResult::IoFailure;
        if(!selected.empty() && selected!=bytes)return MigrationResult::Conflict;
        selected=std::move(bytes);
      }
    }
    if(selected.empty())return mark()?MigrationResult::NewGame:MigrationResult::IoFailure;
    // The established directory-only fallback exposes HULK.SAV without a
    // fabricated legacy header. The next real game save writes native metadata.
    // The first publication cannot replace a concurrently created save.
    if(!CommitMetadata(target,selected.data(),selected.size(),false))
      return MigrationResult::IoFailure;
    return mark()?MigrationResult::Copied:MigrationResult::IoFailure;
  } catch (...) {return MigrationResult::IoFailure;}
}
}
