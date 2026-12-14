#pragma once
// Host-file transaction shared by the Hulk SDK adapter and regression tests.
// Payload bytes are opaque: this does not convert the Xbox save format.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <cstdint>
#ifndef _WIN32
#include <cerrno>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif

namespace hulk::save {
inline FILE* OpenCommitFile(const std::filesystem::path& path, bool write) {
#ifdef _WIN32
  FILE* file = nullptr;
  return _wfopen_s(&file, path.c_str(), write ? L"wb" : L"r+b") == 0 ? file : nullptr;
#else
  return std::fopen(path.c_str(), write ? "wb" : "r+b");
#endif
}
inline bool FlushCommitFile(FILE* file) {
  if (std::fflush(file) != 0) return false;
#ifdef _WIN32
  return _commit(_fileno(file)) == 0;
#else
  return ::fsync(fileno(file)) == 0;
#endif
}
inline bool ReplaceCommitFile(const std::filesystem::path& from,
                              const std::filesystem::path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  return !ec;
#endif
}

// Publish a new name without ever replacing a concurrently created file.
inline bool PublishNewCommitFile(const std::filesystem::path& from,
                                 const std::filesystem::path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
#else
  std::error_code ec;
  std::filesystem::create_hard_link(from, to, ec);
  if (ec) return false;
  std::filesystem::remove(from, ec);
  return true;
#endif
}

// A target that did not exist when the transaction began must be
// published create-only, even when the caller permits normal overwrites.
// Do not overwrite a file that appeared while staging/flushing the data.
inline bool PublishPreparedCommitFile(const std::filesystem::path& from,
                                      const std::filesystem::path& to,
                                      bool existed) {
  return existed ? ReplaceCommitFile(from,to) : PublishNewCommitFile(from,to);
}

inline bool SyncCommitDirectory(const std::filesystem::path& path) {
#ifdef _WIN32
  // Windows commit uses MoveFileExW with WRITE_THROUGH below. Do not claim
  // POSIX directory-fsync semantics for Windows filesystems/cloud providers.
  (void)path;
  return true;
#else
  const int directory = ::open(path.c_str(), O_RDONLY | O_DIRECTORY);
  if (directory < 0) return false;
  const bool synced = ::fsync(directory) == 0;
  const bool closed = ::close(directory) == 0;
  return synced && closed;
#endif
}

// HULK/SAVE-COMMIT: never truncate the currently readable header in place.
// Requires one writer process. In-process writers are serialized. Each prior
// version gets its own backup; existing backups are never overwritten/deleted.
inline bool CommitMetadata(const std::filesystem::path& target,
                           const void* bytes, size_t size, bool replace_existing = true) {
  if (!bytes || !size || target.empty() || target.filename().empty()) return false;
  static std::mutex mutex;
  static std::atomic<uint64_t> counter{0};
  std::lock_guard lock(mutex);
  namespace fs = std::filesystem;
  fs::path staging;
  try {
    std::error_code ec;
    const auto parent = target.has_parent_path() ? target.parent_path() : fs::path(".");
    fs::create_directories(parent, ec);
    if (ec) return false;
    auto status = fs::symlink_status(target, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) return false;
    const bool existed = fs::exists(status);
    if (existed && (!replace_existing || !fs::is_regular_file(status))) return false;
    // An exclusively created directory owns both temporary names. A crashed
    // transaction may leave one behind; it is never mistaken for a live save.
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
      auto candidate = target;
      candidate += ".pending-" + std::to_string(
          uint64_t(std::chrono::steady_clock::now().time_since_epoch().count())) +
          "-" + std::to_string(counter.fetch_add(1));
      ec.clear();
      if (fs::create_directory(candidate, ec)) { staging = candidate; break; }
      if (ec && ec != std::errc::file_exists) return false;
    }
    if (staging.empty()) return false;
    const auto temporary = staging / "new";
    FILE* output = OpenCommitFile(temporary, true);
    if (!output) { fs::remove(staging, ec); return false; }
    const bool written = std::fwrite(bytes, 1, size, output) == size;
    const bool flushed = written && FlushCommitFile(output);
    const bool closed = std::fclose(output) == 0;
    if (!written || !flushed || !closed) {
      fs::remove(temporary, ec); fs::remove(staging, ec); return false;
    }
    if (existed) {
      const auto backup = staging / "previous";
      ec.clear();
      if (!fs::copy_file(target, backup, fs::copy_options::none, ec) || ec) {
        fs::remove(temporary, ec); fs::remove(backup, ec); fs::remove(staging, ec); return false;
      }
      FILE* previous = OpenCommitFile(backup, false);
      bool durable = false;
      if (previous) {
        durable = FlushCommitFile(previous);
        if (std::fclose(previous) != 0) durable = false;
      }
      if (!durable) {
        fs::remove(temporary, ec); fs::remove(backup, ec); fs::remove(staging, ec); return false;
      }
    }
    // Persist recovery-directory entries before replacing the live name.
    if (!SyncCommitDirectory(staging) || !SyncCommitDirectory(parent))
      return false;
    if (!PublishPreparedCommitFile(temporary,target,existed)) {
      fs::remove(temporary, ec);
      // Retain the verified previous version even on a failed replacement.
      if (!existed) fs::remove(staging, ec);
      return false;
    }
    // The rename crosses from staging into its parent; persist both
    // directory entries before reporting a completed replacement.
    if (!SyncCommitDirectory(staging) || !SyncCommitDirectory(parent)) return false;
    // A successful overwrite keeps its backup directory. First creation
    // leaves no empty transaction directory behind.
    if (!existed) fs::remove(staging, ec);
    return true;
  } catch (...) {
    // Preserve all pre-existing bytes and any staged recovery material.
    return false;
  }
}

// NativePC flat-slot commit: temporary and recovery artifacts are sibling
// files, never transaction directories inside the user's PC save folder.
// One latest backup is retained as <target>.bak.
inline bool WriteExclusiveCommitFile(const std::filesystem::path& path,
                                     const void* bytes,size_t size) {
  if(!bytes || !size)return false;
#ifdef _WIN32
  HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                          FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file==INVALID_HANDLE_VALUE)return false;
  const auto* data=static_cast<const uint8_t*>(bytes);
  size_t offset=0;
  bool written=true;
  while(offset<size) {
    const DWORD chunk=static_cast<DWORD>(
        (size-offset)>static_cast<size_t>(MAXDWORD)?MAXDWORD:(size-offset));
    DWORD count=0;
    if(!WriteFile(file,data+offset,chunk,&count,nullptr)||count==0) {
      written=false;break;
    }
    offset+=count;
  }
  const bool flushed=written && FlushFileBuffers(file)!=FALSE;
  const bool closed=CloseHandle(file)!=FALSE;
  return written && flushed && closed;
#else
  const int fd=::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
  if(fd<0)return false;
  const auto* data=static_cast<const uint8_t*>(bytes);
  size_t offset=0;
  bool written=true;
  while(offset<size) {
    const auto count=::write(fd,data+offset,size-offset);
    if(count<0 && errno==EINTR)continue;
    if(count<=0) {written=false;break;}
    offset+=static_cast<size_t>(count);
  }
  const bool flushed=written && ::fsync(fd)==0;
  const bool closed=::close(fd)==0;
  return written && flushed && closed;
#endif
}

inline bool CommitFlatFile(const std::filesystem::path& target,
                           const void* bytes,size_t size,
                           bool replace_existing=true) {
  if(!bytes || !size || target.empty() || target.filename().empty())return false;
  static std::mutex mutex;
  static std::atomic<uint64_t> counter{0};
  std::lock_guard lock(mutex);
  namespace fs=std::filesystem;
  fs::path pending,backup_pending;
  try {
    std::error_code ec;
    const auto parent=target.has_parent_path()?target.parent_path():fs::path(".");
    fs::create_directories(parent,ec);
    if(ec)return false;
    const auto status=fs::symlink_status(target,ec);
    if(ec && ec!=std::errc::no_such_file_or_directory)return false;
    const bool existed=fs::exists(status);
    if(existed && (!replace_existing || !fs::is_regular_file(status)))return false;
    const auto token=std::to_string(
        uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()))+
        "-"+std::to_string(counter.fetch_add(1));
    pending=target;
    pending += ".pending-"+token;
    if(!WriteExclusiveCommitFile(pending,bytes,size)) {
      fs::remove(pending,ec);return false;
    }
    if(existed) {
      auto backup=target;
      backup += ".bak";
      ec.clear();
      const auto backup_status=fs::symlink_status(backup,ec);
      if(ec && ec!=std::errc::no_such_file_or_directory) {
        fs::remove(pending,ec);return false;
      }
      if(!ec && fs::exists(backup_status) && !fs::is_regular_file(backup_status)) {
        fs::remove(pending,ec);return false;
      }
      backup_pending=backup;
      backup_pending += ".pending-"+token;
      ec.clear();
      if(!fs::copy_file(target,backup_pending,fs::copy_options::none,ec)||ec) {
        fs::remove(pending,ec);fs::remove(backup_pending,ec);return false;
      }
      FILE* previous=OpenCommitFile(backup_pending,false);
      bool durable=false;
      if(previous) {
        durable=FlushCommitFile(previous);
        if(std::fclose(previous)!=0)durable=false;
      }
      if(!durable || !ReplaceCommitFile(backup_pending,backup)) {
        fs::remove(pending,ec);fs::remove(backup_pending,ec);return false;
      }
    }
    if(!PublishPreparedCommitFile(pending,target,existed)) {
      fs::remove(pending,ec);
      if(!backup_pending.empty())fs::remove(backup_pending,ec);
      return false;
    }
    return SyncCommitDirectory(parent);
  } catch(...) {
    std::error_code ec;
    if(!pending.empty())fs::remove(pending,ec);
    if(!backup_pending.empty())fs::remove(backup_pending,ec);
    return false;
  }
}
}  // namespace hulk::save
