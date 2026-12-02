#!/usr/bin/env python3
"""Connect SHA-validated PC-style physical data to the remaining file ABI."""
from pathlib import Path
import sys

SOURCE = "src/filesystem/devices/host_path_device.cpp"
HEADER = "include/rex/filesystem/devices/hulk_flat_asset_path.h"
INCLUDE = "#include <rex/filesystem/devices/host_path_entry.h>\n"
INCLUDE_NEW = INCLUDE + """#include <rex/cvar.h>
#include <rex/filesystem/devices/hulk_flat_asset_path.h>
REXCVAR_DEFINE_STRING(hulk_verified_flat_asset_directory, "", "Hulk/Internal",
                     "Internal authenticated physical resource layout");
"""
ANCHOR = "Entry* HostPathDevice::ResolvePath(const std::string_view path) {\n"
MISSING = "      if (match == child_infos.end()) {\n        return nullptr;\n      }\n"
MISSING_NEW = r"""      if (match == child_infos.end()) {
        // Existing lookup failed. Recover only an authentic same-name
        // intro USM in a supported alternate layout of the same root.
        if (read_only_ && mount_path() == "\\Device\\Harddisk0\\Partition1") {
          if (const auto movie = hulk::assets::FindOriginalIntroMovieAlias(host_path_, path)) {
            return ResolvePath(*movie);
          }
        }
        return nullptr;
      }
"""
NEW = ANCHOR + r"""  // Only the immutable game-data device participates. Never map save,
  // update, profile, or writable game mounts. Application startup verifies
  // the USA index before supplying the internal layout.
  if (read_only_ && mount_path() == "\\Device\\Harddisk0\\Partition1") {
    if (const auto mapped = hulk::assets::FlatAssetPath(
            path, REXCVAR_GET(hulk_verified_flat_asset_directory))) {
      return ResolvePath(*mapped);
    }
  }
"""

def patch(source: str) -> tuple[str,bool]:
    if source.count(NEW)==1 and source.count(INCLUDE_NEW)==1 and source.count(MISSING_NEW)==1:
        return source,False
    if "hulk_verified_flat_asset_directory" in source or source.count(INCLUDE)!=1 or source.count(ANCHOR)!=1 or source.count(MISSING)!=1:
        raise ValueError("Unexpected or partial host path source")
    return source.replace(INCLUDE,INCLUDE_NEW,1).replace(ANCHOR,NEW,1).replace(MISSING,MISSING_NEW,1),True

def main():
    if len(sys.argv)!=2: raise SystemExit("Usage: patch_sdk_hulk_flat_assets.py SDK_ROOT")
    root=Path(sys.argv[1])
    source=root/SOURCE
    content,changed=patch(source.read_text(encoding="utf-8"))
    header=(Path(__file__).resolve().parents[1]/"native_port/src/native_flat_asset_path.h").read_text(encoding="utf-8")
    target=root/HEADER
    target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(header,encoding="utf-8",newline="\n")
    if changed: source.write_text(content,encoding="utf-8",newline="\n")
    print("Hulk authenticated flat data path installed")

if __name__=="__main__": main()
