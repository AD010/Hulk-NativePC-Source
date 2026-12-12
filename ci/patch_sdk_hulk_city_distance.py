#!/usr/bin/env python3
"""Install a USA city-only runtime view of original QUICKDAT.ARC Levels.

Independent of retired archive-read tracing. No archive modification;
validate the complete original Levels record on every intersecting read.
"""
from pathlib import Path
import sys
from patch_sdk_hulk_world_stream_trace import OLD_READ, NEW_READ as TRACE_READ, NEW_INCLUDES as TRACE_INCLUDES

INCLUDE = '#include <rex/filesystem/devices/host_path_file.h>\n'
CITY_HEADER = '#include <rex/filesystem/hulk_city_distance.h>\n'
CVAR_NEW = '''REXCVAR_DEFINE_DOUBLE(hulk_city_far_plane, 10000.0, "Hulk/World",
                     "Original USA city camera far clip (2000 = retail)").range(2000.0, 10000.0);
REXCVAR_DEFINE_DOUBLE(hulk_city_zone_buffer, 750.0, "Hulk/World",
                     "Original USA city streaming buffer (50 = retail)").range(50.0, 750.0);
REXCVAR_DEFINE_DOUBLE(hulk_city_lod_multiplier, 5.0, "Hulk/World",
                     "Original city-block plus two rooftop LODDistance records; not global city LOD").range(1.0, 5.0);

'''
INCLUDE_NEW = INCLUDE + CITY_HEADER + '''\n#include <rex/cvar.h>\n#include <rex/logging.h>\n#include <algorithm>\n#include <array>\n#include <atomic>\n#include <bit>\n#include <cctype>\n#include <cstdint>\n#include <string>\n\n''' + CVAR_NEW
READ = '  const bool ok = file_handle_->Read(byte_offset, buffer.data(), buffer.size(), out_bytes_read);\n'
READ_NEW = READ + '''  // HULK/CITY-DISTANCE: the original indexed Levels record, not
  // shader fog guesses or global magic-number replacement.
  const auto far=static_cast<float>(REXCVAR_GET(hulk_city_far_plane));
  const auto zone=static_cast<float>(REXCVAR_GET(hulk_city_zone_buffer));
  const auto lod=static_cast<float>(REXCVAR_GET(hulk_city_lod_multiplier));
  if(ok && entry_ && out_bytes_read && *out_bytes_read<=buffer.size() &&
     (far!=hulk::city::kOriginalFarPlane || zone!=hulk::city::kOriginalZoneBuffer || lod!=1.0f) &&
     (hulk::city::IsTargetRead(byte_offset,*out_bytes_read) ||
      hulk::city::IsSkyFogRead(byte_offset,*out_bytes_read) ||
      hulk::city::FindLodRead(byte_offset,*out_bytes_read))) {
    std::string name=entry_->name();
    std::transform(name.begin(),name.end(),name.begin(),
                   [](unsigned char c){return static_cast<char>(std::toupper(c));});
    const auto returned=buffer.first(*out_bytes_read);
    const auto read_original=[&](size_t offset,uint8_t* bytes,size_t size,size_t* read) {
      return file_handle_->Read(offset,bytes,size,read);
    };
    if(name=="QUICKDAT.ARC" && hulk::city::IsTargetRead(byte_offset,*out_bytes_read)) {
      std::array<uint8_t,hulk::city::kLevelsBytes> original{};
      const auto source=hulk::city::ReadOriginalRecord(returned,byte_offset,
          hulk::city::kLevelsOffset,original,read_original);
      if(hulk::city::ApplyToRead(returned,byte_offset,source,far,zone)) {
        static std::atomic<bool> logged{false};
        if(!logged.exchange(true,std::memory_order_relaxed))
          REXLOG_INFO("[HULK/CITY-DISTANCE] original USA Levels city far={} zone_buffer={} (runtime only)",far,zone);
      }
    } else if(name=="OBJECTS.ARC") {
      if(far!=hulk::city::kOriginalFarPlane &&
         hulk::city::IsSkyFogRead(byte_offset,*out_bytes_read)) {
        std::array<uint8_t,hulk::city::kSkyBytes> original{};
        const auto source=hulk::city::ReadOriginalRecord(returned,byte_offset,
            hulk::city::kSkyOffset,original,read_original);
        if(hulk::city::ApplySkyFogToRead(returned,byte_offset,source,far)) {
          static std::atomic<bool> logged{false};
          if(!logged.exchange(true,std::memory_order_relaxed))
            REXLOG_INFO("[HULK/CITY-DISTANCE] original SkyManager day/night FogFar={} (runtime only)",far);
        }
      }
      // A bulk read can contain more than one real prototype; patch each
      // separately rather than stopping at the first match.
      if(lod!=1.0f)for(size_t index=0;index<hulk::city::kLodRecords.size();++index) {
        const auto& record=hulk::city::kLodRecords[index];
        if(!hulk::city::Intersects(byte_offset,*out_bytes_read,record.offset+record.field))continue;
        std::array<uint8_t,hulk::city::kMaxLodRecordBytes> original{};
        const auto source=hulk::city::ReadOriginalRecord(returned,byte_offset,
            record.offset,std::span<uint8_t>(original.data(),record.size),read_original);
        if(hulk::city::ApplyLodToRead(returned,byte_offset,source,record,lod)) {
          // Repeated streaming reads must not flood the game/render threads
          // with identical synchronous log work. Emit on first successful
          // patch of each original record, or on a changed multiplier.
          static std::array<std::atomic<uint32_t>,hulk::city::kLodRecords.size()> logged{};
          const auto scale_bits=std::bit_cast<uint32_t>(lod);
          if(logged[index].exchange(scale_bits,std::memory_order_relaxed)!=scale_bits)
            REXLOG_INFO("[HULK/CITY-LOD] original resource offset={} LODDistance={} -> {}",
                         record.offset,record.original_distance,record.original_distance*lod);
        }
      }
    }
  }
'''

def patch(source: str) -> tuple[str, bool]:
    retail_read = READ_NEW + "  return ok ? X_STATUS_SUCCESS : X_STATUS_END_OF_FILE;"
    if INCLUDE_NEW in source and retail_read in source:
        if source.count(INCLUDE_NEW) != 1 or source.count(retail_read) != 1 or "hulk_world_stream_trace" in source:
            raise ValueError("Mixed retail city patch")
        return source, False

    # Migrate an exact older cached SDK which installed city distance after
    # the trace. Keep the real archive transformation, remove only tracing.
    legacy_includes = TRACE_INCLUDES.replace(INCLUDE, INCLUDE + CITY_HEADER).replace(
        'REXCVAR_DEFINE_BOOL(hulk_world_stream_trace, false, "Hulk",',
        CVAR_NEW + 'REXCVAR_DEFINE_BOOL(hulk_world_stream_trace, false, "Hulk",')
    legacy_read = TRACE_READ.replace(READ, READ_NEW)
    variants = ((legacy_includes, legacy_read),
                (TRACE_INCLUDES, TRACE_READ),
                (INCLUDE, OLD_READ))
    for includes, read in variants:
        if source.count(includes) == 1 and source.count(read) == 1:
            if includes == INCLUDE and ("HULK/CITY-DISTANCE" in source or
                                       "hulk_world_stream_trace" in source or CITY_HEADER in source):
                break
            result = source.replace(includes, INCLUDE_NEW).replace(read, retail_read)
            if "hulk_world_stream_trace" in result or "HULK/STREAM-LIFETIME" in result:
                raise ValueError("Retired trace remains after city migration")
            return result, True
    raise ValueError("Unknown or partial Hulk host archive read path")

def main():
    if len(sys.argv)!=2:
        raise SystemExit("Usage: patch_sdk_hulk_city_distance.py SDK_ROOT")
    root=Path(sys.argv[1])
    cpp=root/"src/filesystem/devices/host_path_file.cpp"
    source=cpp.read_text(encoding="utf-8")
    patched,changed=patch(source)
    header=root/"include/rex/filesystem/hulk_city_distance.h"
    header.parent.mkdir(parents=True,exist_ok=True)
    template=Path(__file__).resolve().parents[1]/"native_port/src/native_city_distance.h"
    header.write_text(template.read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    if changed:cpp.write_text(patched,encoding="utf-8",newline="\n")
    print("Hulk original city camera/streaming distance:", "installed" if changed else "already installed")

if __name__=="__main__":
    main()
