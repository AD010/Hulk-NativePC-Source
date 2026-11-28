#pragma once
// Host-only recovery for the Windows Documents native slot. No XAM,
// guest mount, profile, SDK header, or live PPC state is required.
#include "native_pc_progress_store.h"
#include "native_save_metadata.h"

namespace hulk::save::format {
inline NativeRestoreResult RecoverNativeXboxSlot(const std::filesystem::path& root) noexcept {
  try {
    namespace fs=std::filesystem;
    if(root.empty())return NativeRestoreResult::IoFailure;
    const auto headers=root/"Headers",slot=root/"HULK.SAV";
    std::error_code ec;
    if(!fs::is_directory(fs::symlink_status(headers,ec))||ec)
      return NativeRestoreResult::IoFailure;
    const auto slot_status=fs::symlink_status(slot,ec);
    if((ec&&ec!=std::errc::no_such_file_or_directory) ||
       (fs::exists(slot_status)&&!fs::is_directory(slot_status)))
      return NativeRestoreResult::IoFailure;
    ec.clear();
    const auto header=headers/"HULK.SAV.header";
    if(!fs::is_regular_file(fs::symlink_status(header,ec))||ec)
      return NativeRestoreResult::IoFailure;
    const auto size=fs::file_size(header,ec);
    if(ec)return NativeRestoreResult::IoFailure;
    if(size<14u||size>hulk::save::kNativeMetadataMaximum)
      return NativeRestoreResult::Unsupported;
    std::ifstream in(header,std::ios::binary);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())) ||
       in.peek()!=std::char_traits<char>::eof()||in.bad())
      return NativeRestoreResult::IoFailure;
    if(!hulk::save::DecodeNativeMetadata(bytes.data(),bytes.size()))
      return NativeRestoreResult::Unsupported;
    in.close();
    return RestoreMissingOriginalProgress(headers/"HULK.SAV.hpr",slot/"HULK.SAV",
                                          Kind::XboxBigEndian);
  } catch(...) {return NativeRestoreResult::IoFailure;}
}
} // namespace hulk::save::format
