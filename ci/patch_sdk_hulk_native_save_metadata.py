#!/usr/bin/env python3
"""Install native metadata for the known Hulk save slot, after root/name patches."""
from pathlib import Path
import sys
import re
SOURCE='src/system/xam/content_manager.cpp'
INCLUDE='#include <rex/system/xam/hulk_native_save_metadata.h>\n#include <rex/system/xam/native_pc_progress_store.h>\n'
WRITE='  auto parent_path = header_path.parent_path();'
WRITE_NEW='''  // HULK/NATIVE-METADATA-WRITE: no persistent XUID or device identifier.
  if (hulk::save::IsHulkSaveSlot(data.file_name()) &&
      !hulk::native_save::WindowsRoot(data.title_id, uint32_t(data.content_type.get()),
                                     REXCVAR_GET(hulk_native_pc_saves)).empty()) {
    if (license_mask != 0) return X_ERROR_ACCESS_DENIED;
    const auto native = hulk::save::EncodeNativeMetadata(data.display_name());
    return native && hulk::save::CommitMetadata(header_path, native->data(), native->size())
        ? X_ERROR_SUCCESS : X_ERROR_ACCESS_DENIED;
  }
''' + WRITE
READ='  if (file_size < header_size) {'
READ_NEW='''  // HULK/NATIVE-METADATA-READ: project native metadata into the legacy ABI
  // in memory only. Existing 328-byte imported headers remain readable.
  const bool native_slot = hulk::save::IsHulkSaveSlot(file_name) &&
      !hulk::native_save::WindowsRoot(
          title_id == kCurrentlyRunningTitleId ? kernel_state_->title_id() : title_id,
          uint32_t(content_type), REXCVAR_GET(hulk_native_pc_saves)).empty();
  if (native_slot) {
    // Read the known slot through a single bounded stream. Never return
    // persisted XUID/device/title values from a legacy header.
    static_assert(header_size == hulk::save::kLegacyMetadataSize, "Unexpected Hulk legacy header layout");
    std::array<uint8_t,header_size> bytes{};
    if (file_size > bytes.size() || file_size < 14) {
      fclose(file);
      return X_ERROR_FILE_NOT_FOUND;
    }
    const auto n = static_cast<size_t>(file_size);
    const bool read_ok = fread(bytes.data(), 1, n, file) == n;
    const bool exact = fgetc(file) == EOF && !ferror(file);
    const bool closed = fclose(file) == 0;
    if (!read_ok || !exact || !closed) return X_ERROR_FILE_NOT_FOUND;
    const auto name = hulk::save::DecodeCompatibleSaveMetadata(bytes.data(), n);
    if (!name) return X_ERROR_FILE_NOT_FOUND;
    data = XCONTENT_AGGREGATE_DATA{};
    data.device_id = static_cast<uint32_t>(DummyDeviceId::HDD);
    data.content_type = content_type;
    data.title_id = title_id == kCurrentlyRunningTitleId ? kernel_state_->title_id() : title_id;
    data.xuid = xuid;
    data.set_file_name(file_name);
    data.set_display_name(*name);
    return X_ERROR_SUCCESS;
  }
''' + READ
LIST='''      result.emplace_back(std::move(content_data));
    } else {
      content_data.device_id = device_id;'''
LIST_NEW='''      // HULK/NATIVE-METADATA-LIST: use the current caller's device selection.
      if (hulk_native_root && hulk::save::IsHulkSaveSlot(rex::path_to_utf8(file_info.name)))
        content_data.device_id = device_id;
      result.emplace_back(std::move(content_data));
    } else {
      if (hulk_native_root && hulk::save::IsHulkSaveSlot(rex::path_to_utf8(file_info.name))) {
        // Do not invent a save entry for corrupt metadata. A missing header
        // is still supported by the old directory-only fallback.
        std::error_code header_error;
        const auto header = ResolvePackageHeaderPath(rex::path_to_utf8(file_info.name),
                                                     xuid, title_id, content_type);
        if (std::filesystem::exists(header, header_error) || header_error) continue;
      }
      content_data.device_id = device_id;'''
PAIRS=((WRITE,WRITE_NEW),(READ,READ_NEW),(LIST,LIST_NEW))

def patch_cpp(source):
    if 'HULK/NATIVE-PC-SAVE-ROOT' not in source or 'HULK/SAVE-COMMIT' not in source:
        raise ValueError('Native root and transaction patches must be installed first')
    if INCLUDE in source and all(new in source for _,new in PAIRS):return source,False
    if INCLUDE in source or 'HULK/NATIVE-METADATA-' in source:raise ValueError('Partial native metadata patch')
    for old,new in PAIRS:
        if source.count(old)!=1:raise ValueError('Native metadata anchor drift: '+old[:80])
        source=source.replace(old,new,1)
    return INCLUDE+source,True

XAM_SOURCE='src/kernel/xam/xam_content.cpp'
XAM_INCLUDE="#include <rex/cvar.h>\n"
XAM_INCLUDE_NEW="#include <rex/cvar.h>\n#include <rex/system/xam/hulk_native_save_root.h>\n#include <rex/system/xam/hulk_native_save_metadata.h>\n"
XAM_ENUM="    // Also enumerate common content (xuid=0)\n    if (xuid != 0) {"
XAM_ENUM_NEW="    // HULK/NATIVE-SAVE-ENUM: the native Documents root is shared\n    // across the compatibility XUID arguments. Enumerate it just once;\n    // common DLC and other titles retain their existing behavior.\n    const bool hulk_single_root = !hulk::native_save::WindowsRoot(\n        REX_KERNEL_STATE()->title_id(), uint32_t(content_type),\n        rex::cvar::Query<bool>(\"hulk_native_pc_saves\")).empty();\n    if (xuid != 0 && !hulk_single_root) {"

XAM_CREATE="      if (result == X_ERROR_SUCCESS) {\n        content_manager->WriteContentHeaderFile(xuid, content_data);\n      }"
XAM_CREATE_NEW="      if (result == X_ERROR_SUCCESS) {\n        const auto header_result = content_manager->WriteContentHeaderFile(xuid, content_data);\n        // HULK/NATIVE-SAVE-CREATE-RESULT: a Windows save cannot be\n        // reported as created if metadata persistence failed. Unmount\n        // without deleting staged files or the previous recovery copies.\n        const uint32_t title = content_data.title_id == kCurrentlyRunningTitleId\n            ? REX_KERNEL_STATE()->title_id() : uint32_t(content_data.title_id);\n        if (header_result != X_ERROR_SUCCESS &&\n            hulk::save::IsHulkSaveSlot(content_data.file_name()) &&\n            !hulk::native_save::WindowsRoot(title, uint32_t(content_data.content_type.get()),\n                rex::cvar::Query<bool>(\"hulk_native_pc_saves\")).empty()) {\n          content_manager->CloseContent(root_name);\n          result = header_result;\n          disposition = kDispositionState::Unknown;\n        }\n      }"

def patch_xam(source):
    if all(part in source for part in (XAM_INCLUDE_NEW,XAM_ENUM_NEW,XAM_CREATE_NEW)):
        return source,False
    if XAM_INCLUDE_NEW in source or 'HULK/NATIVE-SAVE-ENUM' in source or 'HULK/NATIVE-SAVE-CREATE-RESULT' in source:
        raise ValueError('Partial native save enumeration patch')
    for old,new in ((XAM_INCLUDE,XAM_INCLUDE_NEW),(XAM_ENUM,XAM_ENUM_NEW),(XAM_CREATE,XAM_CREATE_NEW)):
        if source.count(old)!=1:raise ValueError('Native save enumeration anchor drift')
        source=source.replace(old,new,1)
    return source,True

BACKUP_ANCHOR="static const char* kThumbnailFileName = \"__thumbnail.png\";"
BACKUP_HELPER="// HULK/NATIVE-SAVE-BACKUP: preserve the previous complete host file before\n// a destructive XContent disposition. This is a recovery copy, not a\n// conversion or an atomic replacement of the guest's live payload.\nstatic bool HulkBackupSaveFile(const std::filesystem::path& from,\n                               const std::filesystem::path& to,\n                               uintmax_t maximum, bool progress = false) {\n  namespace fs = std::filesystem;\n  try {\n    std::error_code ec;\n    const auto status = fs::symlink_status(from, ec);\n    if (ec && ec != std::errc::no_such_file_or_directory) return false;\n    if (!fs::exists(status)) return true;\n    if (!fs::is_regular_file(status)) return false;\n    const auto size = fs::file_size(from, ec);\n    if (ec || size > maximum) return false;\n    // Empty files carry no recoverable progress.\n    if (!size) return true;\n    std::ifstream in(from, std::ios::binary);\n    if (!in) return false;\n    std::vector<uint8_t> bytes(static_cast<size_t>(size));\n    if (!in.read(reinterpret_cast<char*>(bytes.data()),\n                 static_cast<std::streamsize>(bytes.size()))) return false;\n    if (in.peek() != std::char_traits<char>::eof() || in.bad()) return false;\n    if (progress && !hulk::save::ValidLegacyProgress(bytes.data(), bytes.size())) return false;\n    return hulk::save::CommitMetadata(to, bytes.data(), bytes.size());\n  } catch (...) {\n    return false;\n  }\n}\n\n"
DELETE_ANCHOR="  auto dir_removed = std::filesystem::remove_all(package_path, ec);"
DELETE_GUARD="  // HULK/NATIVE-SAVE-PRESERVE: CREATE_ALWAYS and TRUNCATE_EXISTING\n  // call DeleteContent before the guest writes replacement progress.\n  // Save a durable copy outside the package tree before either delete.\n  if (hulk::save::IsHulkSaveSlot(data.file_name()) &&\n      !hulk::native_save::WindowsRoot(\n          data.title_id == kCurrentlyRunningTitleId ? kernel_state_->title_id() : uint32_t(data.title_id),\n          uint32_t(data.content_type.get()), REXCVAR_GET(hulk_native_pc_saves)).empty()) {\n    const auto backup_header = ResolvePackageHeaderPath(\n        data.file_name(), xuid, data.title_id, data.content_type);\n    auto payload_backup = backup_header;\n    payload_backup += \".payload-backup\";\n    auto metadata_backup = backup_header;\n    metadata_backup += \".metadata-backup\";\n    if (!HulkBackupSaveFile(package_path / \"HULK.SAV\", payload_backup, hulk::save::kLegacyProgressMaximum, true) ||\n        !HulkBackupSaveFile(backup_header, metadata_backup, 332u))\n      return X_ERROR_ACCESS_DENIED;\n  }\n"

def patch_backup(source):
    if BACKUP_HELPER in source and source.count(DELETE_GUARD+DELETE_ANCHOR)==2:
        return source,False
    if 'HULK/NATIVE-SAVE-BACKUP' in source or 'HULK/NATIVE-SAVE-PRESERVE' in source:
        raise ValueError('Partial native save backup patch')
    if source.count(BACKUP_ANCHOR)!=1 or source.count(DELETE_ANCHOR)!=2:
        raise ValueError('Native save destructive disposition anchor drift')
    return source.replace(BACKUP_ANCHOR,BACKUP_HELPER+BACKUP_ANCHOR,1).replace(
        DELETE_ANCHOR,DELETE_GUARD+DELETE_ANCHOR),True

FLUSH_HEADER='include/rex/system/xam/content_manager.h'
FLUSH_XAM="u32 XamContentFlush_entry(mapped_string root_name, mapped_void overlapped_ptr) {\n  X_RESULT result = X_ERROR_SUCCESS;"
FLUSH_XAM_NEW="u32 XamContentFlush_entry(mapped_string root_name, mapped_void overlapped_ptr) {\n  X_RESULT result = REX_KERNEL_STATE()->content_manager()->FlushNativeHulkContent(root_name.value());"
FLUSH_CPP="X_RESULT ContentManager::CloseContent(const std::string_view root_name) {\n  ContentPackage* package = nullptr;"
FLUSH_CPP_NEW="// Host flush is shared by explicit flush and close after handle release.\nstatic X_RESULT HulkFlushHostProgress(const std::filesystem::path& package,\n                                     const std::filesystem::path& root, bool allow_empty_close = false) {\n  try {\n    const auto payload = package / \"HULK.SAV\";\n    using Result = hulk::save::format::NativeUsaFlushResult;\n    const auto verified = hulk::save::format::FlushOriginalUsaProgress(payload);\n    // Closing an empty mount is allowed (e.g. abandoned creation).\n    // Explicit flush never claims missing progress is durable.\n    if (verified == Result::Missing)\n      return allow_empty_close ? X_ERROR_SUCCESS : X_ERROR_FILE_NOT_FOUND;\n    if (verified != Result::Durable) {\n      REXLOG_WARN(\"[HULK/SAVE] Native USA progress flush failed; result={}\", static_cast<unsigned>(verified));\n      return X_ERROR_ACCESS_DENIED;\n    }\n    // Keep the primary compatibility file intact until the game serializer\n    // can consume the native format directly. Persist the indexed host copy\n    // outside the slot tree; unknown save schemas retain normal gameplay.\n    const auto mirror = hulk::save::format::MirrorOriginalProgress(\n        payload, root / \"Headers\" / \"HULK.SAV.hpr\",\n        hulk::save::format::Kind::XboxBigEndian);\n    if (mirror == hulk::save::format::NativeMirrorResult::IoFailure)\n      REXLOG_WARN(\"[HULK/SAVE] Native progress mirror unavailable; original save flushed\");\n    return X_ERROR_SUCCESS;\n  } catch (...) {\n    return X_ERROR_ACCESS_DENIED;\n  }\n}\n\n// HULK/NATIVE-SAVE-FLUSH: the existing compatibility content API can\n// now flush the actual Windows file rather than report unconditional\n// success. Preserve the historical no-op for non-native content.\nX_RESULT ContentManager::FlushNativeHulkContent(const std::string_view root_name) {\n  try {\n    auto lock = global_critical_region_.Acquire();\n    const auto it = open_packages_.find(string::string_key_case(root_name));\n    if (it == open_packages_.end()) return X_ERROR_SUCCESS;\n    const auto& data = it->second->GetPackageContentData();\n    if (!hulk::save::IsHulkSaveSlot(data.file_name())) return X_ERROR_SUCCESS;\n    const uint32_t title = data.title_id == kCurrentlyRunningTitleId\n        ? kernel_state_->title_id() : uint32_t(data.title_id);\n    const auto root = hulk::native_save::WindowsRoot(\n        title, uint32_t(data.content_type.get()), REXCVAR_GET(hulk_native_pc_saves));\n    if (root.empty()) return X_ERROR_SUCCESS;\n    const auto& package = it->second->package_path();\n    if (package.parent_path() != root ||\n        !hulk::save::IsHulkSaveSlot(rex::path_to_utf8(package.filename())))\n      return X_ERROR_SUCCESS;\n    return HulkFlushHostProgress(package, root);\n  } catch (...) {\n    return X_ERROR_ACCESS_DENIED;\n  }\n}\n\nX_RESULT ContentManager::CloseContent(const std::string_view root_name) {\n  ContentPackage* package = nullptr;\n  X_RESULT result = X_ERROR_SUCCESS;"
FLUSH_DECL="  X_RESULT CloseContent(const std::string_view root_name);"
FLUSH_DECL_NEW="  X_RESULT FlushNativeHulkContent(const std::string_view root_name);\n  X_RESULT CloseContent(const std::string_view root_name);"

FLUSH_CLOSE="    package = DetachPackage(it);\n  }\n  delete package;\n  return X_ERROR_SUCCESS;\n}\n\nX_RESULT ContentManager::GetContentThumbnail"
FLUSH_CLOSE_NEW="    // Save paths may omit XamContentFlush. For the verified native slot,\n    // release guest file handles before reopening the host file.\n    // Keep the original lock through publication so another mount cannot\n    // replace the payload between close and mirror creation.\n    const auto& data = it->second->GetPackageContentData();\n    const auto title = data.title_id == kCurrentlyRunningTitleId\n        ? kernel_state_->title_id() : uint32_t(data.title_id);\n    std::filesystem::path native_root, native_package;\n    try {\n      if (hulk::save::IsHulkSaveSlot(data.file_name())) {\n        native_root = hulk::native_save::WindowsRoot(\n            title, uint32_t(data.content_type.get()), REXCVAR_GET(hulk_native_pc_saves));\n        if (!native_root.empty())\n          native_package = it->second->package_path();\n      }\n      if (native_root.empty() || native_package.parent_path() != native_root ||\n          !hulk::save::IsHulkSaveSlot(rex::path_to_utf8(native_package.filename())))\n        native_root.clear();\n    } catch (...) { native_root.clear(); }\n    // DetachPackage closes guest file handles under this lock. Keep the\n    // package destructor outside the lock, as in the original SDK.\n    package = DetachPackage(it);\n    if (!native_root.empty())\n      result = HulkFlushHostProgress(native_package, native_root, true);\n  }\n  delete package;\n  return result;\n}\n\nX_RESULT ContentManager::GetContentThumbnail"

def patch_flush(header,source,xam):
    pairs=((header,FLUSH_DECL,FLUSH_DECL_NEW),(source,FLUSH_CPP,FLUSH_CPP_NEW),
           (xam,FLUSH_XAM,FLUSH_XAM_NEW),(source,FLUSH_CLOSE,FLUSH_CLOSE_NEW))
    if all(s.count(new)==1 for s,old,new in pairs):return header,source,xam,False
    if any(new in s for s,old,new in pairs):raise ValueError('Partial native save flush patch')
    if any(s.count(old)!=1 for s,old,new in pairs):raise ValueError('Native save flush anchor drift')
    return (header.replace(FLUSH_DECL,FLUSH_DECL_NEW,1),
            source.replace(FLUSH_CPP,FLUSH_CPP_NEW,1).replace(FLUSH_CLOSE,FLUSH_CLOSE_NEW,1),
            xam.replace(FLUSH_XAM,FLUSH_XAM_NEW,1),True)

OPEN_IDENTITY_PAIRS=(
    ("    if (data.content_type == pkg.content_type && data.file_name() == pkg.file_name() &&\n        query_title == pkg_title) {","    const bool native_same_slot =\n        data.content_type == pkg.content_type && query_title == pkg_title &&\n        hulk::save::IsHulkSaveSlot(data.file_name()) &&\n        hulk::save::IsHulkSaveSlot(pkg.file_name()) &&\n        !hulk::native_save::WindowsRoot(query_title, uint32_t(data.content_type.get()),\n            REXCVAR_GET(hulk_native_pc_saves)).empty();\n    if (native_same_slot ||\n        (data.content_type == pkg.content_type && data.file_name() == pkg.file_name() &&\n         query_title == pkg_title)) {"),
    ("  return std::any_of(open_packages_.cbegin(), open_packages_.cend(), [&data](const auto& content) {\n    return data == content.second->GetPackageContentData();\n  });","  // HULK/NATIVE-SAVE-OPEN-IDENTITY: the physical Windows slot is shared\n  // by every compatibility device selector and case variant.\n  const uint32_t title = data.title_id == kCurrentlyRunningTitleId\n      ? kernel_state_->title_id() : uint32_t(data.title_id);\n  const bool native_slot = hulk::save::IsHulkSaveSlot(data.file_name()) &&\n      !hulk::native_save::WindowsRoot(title, uint32_t(data.content_type.get()),\n          REXCVAR_GET(hulk_native_pc_saves)).empty();\n  return std::any_of(open_packages_.cbegin(), open_packages_.cend(), [&](const auto& content) {\n    const auto& pkg = content.second->GetPackageContentData();\n    if (!native_slot) return data == pkg;\n    const uint32_t pkg_title = pkg.title_id == kCurrentlyRunningTitleId\n        ? kernel_state_->title_id() : uint32_t(pkg.title_id);\n    return pkg_title == title && pkg.content_type == data.content_type &&\n        hulk::save::IsHulkSaveSlot(pkg.file_name());\n  });"),
)

def patch_open_identity(source):
    if all(source.count(new)==1 for old,new in OPEN_IDENTITY_PAIRS):return source,False
    if any(new in source for old,new in OPEN_IDENTITY_PAIRS):raise ValueError('Partial native slot identity patch')
    for old,new in OPEN_IDENTITY_PAIRS:
        if source.count(old)!=1:raise ValueError('Native slot identity anchor drift')
        source=source.replace(old,new,1)
    return source,True

# The SDK is an independent translation-unit boundary: its xam directory
# must contain the complete reviewed local-header closure. The native core
# include path is deliberately not inherited by rexruntime.
SAVE_SDK_HEADERS = {
    'native_save_metadata.h': 'hulk_native_save_metadata.h',
    'native_pc_save_format.h': 'native_pc_save_format.h',
    'native_pc_save_known_tables.h': 'native_pc_save_known_tables.h',
    'native_pc_progress_store.h': 'native_pc_progress_store.h',
    'native_pc_original_save_header.h': 'native_pc_original_save_header.h',
    'eor_game_settings.h': 'eor_game_settings.h',
    'eor_crc32.h': 'eor_crc32.h',
    'eor_normalized_name_crc.h': 'eor_normalized_name_crc.h',
}
_LOCAL_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)

def install_save_headers(source_dir, destination):
    # The save-names patch owns this shared helper. Reuse its exact copy,
    # checking it rather than silently replacing a different implementation.
    transaction = (source_dir/'native_save_commit.h').read_text(encoding='utf-8')
    shared = destination/'hulk_save_commit.h'
    if not shared.is_file() or shared.read_text(encoding='utf-8') != transaction:
        raise ValueError('Missing or incompatible SDK save transaction helper')
    staged = {}
    for source_name, installed_name in SAVE_SDK_HEADERS.items():
        content = (source_dir/source_name).read_text(encoding='utf-8')
        content = content.replace('#include "native_save_commit.h"', '#include "hulk_save_commit.h"')
        staged[installed_name] = content
    # Fail before modifying the SDK if a future source change introduces
    # an unstaged local dependency. Do not accidentally resolve through
    # some unrelated source/include directory on the build machine.
    for name, content in staged.items():
        for dependency in _LOCAL_INCLUDE.findall(content):
            if dependency not in staged and dependency != shared.name:
                raise ValueError(f'Unstaged native save header dependency: {name} -> {dependency}')
    for dependency in _LOCAL_INCLUDE.findall(transaction):
        if dependency not in staged and dependency != shared.name:
            raise ValueError(f'Unstaged save transaction dependency: {dependency}')
    for name, content in staged.items():
        (destination/name).write_text(content, encoding='utf-8', newline='\n')

def main():
    root=Path(sys.argv[1]);path=root/SOURCE
    before=path.read_text(encoding='utf-8');after,changed=patch_cpp(before)
    after,backup_changed=patch_backup(after)
    changed=changed or backup_changed
    after,identity_changed=patch_open_identity(after)
    changed=changed or identity_changed
    xam_path=root/XAM_SOURCE
    xam_before=xam_path.read_text(encoding='utf-8')
    xam_after,xam_changed=patch_xam(xam_before)
    if patch_xam(xam_after)!=(xam_after,False):raise ValueError('Native save enum not idempotent')
    hp=root/FLUSH_HEADER
    header=hp.read_text(encoding='utf-8')
    new_header,after,xam_after,flush_changed=patch_flush(header,after,xam_after)
    if patch_flush(new_header,after,xam_after)!=(new_header,after,xam_after,False):
        raise ValueError('Native save flush not idempotent')
    changed=changed or flush_changed
    xam_changed=xam_changed or flush_changed
    source_dir=Path(__file__).resolve().parents[1]/'native_port/src'
    install_save_headers(source_dir,root/'include/rex/system/xam')
    if flush_changed:hp.write_text(new_header,encoding='utf-8',newline='\n')
    if changed:path.write_text(after,encoding='utf-8',newline='\n')
    if xam_changed:xam_path.write_text(xam_after,encoding='utf-8',newline='\n')
    print('Hulk native save metadata:', 'installed' if changed else 'verified')
if __name__=='__main__':main()
