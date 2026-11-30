#!/usr/bin/env python3
"""Apply both reviewed Xenos disassembler safety fixes to one SDK source.

Retain the original vertex-format and six texture-filter checks, strict
anchors and idempotence. Apply in memory in dependency order and only write
after both succeed. No shader translation or executable microcode changes.
"""
from pathlib import Path
import sys

FILE = "src/graphics/pipeline/shader/translator_disasm.cpp"
OLD = "  if (attributes.data_format != xenos::VertexFormat::kUndefined) {\n    out->AppendFormat(\", DataFormat={}\",\n                      kVertexFetchDataFormats[static_cast<int>(attributes.data_format)].name);\n  }"
NEW = "  if (attributes.data_format != xenos::VertexFormat::kUndefined) {\n    // The Xenos format table has unnamed slots: passing their null names to\n    // fmt throws \"string pointer is null\" and aborts shader *analysis*.\n    // Disassembly is for diagnostics; an unknown name must not make the\n    // underlying GPU microcode fail its translation.\n    const uint32_t format_id = static_cast<uint32_t>(attributes.data_format);\n    const char* format_name =\n        format_id < sizeof(kVertexFetchDataFormats) / sizeof(kVertexFetchDataFormats[0])\n            ? kVertexFetchDataFormats[format_id].name : nullptr;\n    if (format_name) {\n      out->AppendFormat(\", DataFormat={}\", format_name);\n    } else {\n      out->AppendFormat(\", DataFormat=unlisted(0x{:X})\", format_id);\n    }\n  }"


def patch_vertex_text(data: str) -> tuple[str, bool]:
    if data.count(NEW) == 1 and OLD not in data:
        return data, False
    if data.count(OLD) != 1 or NEW in data:
        raise ValueError("ReXGlue vertex-format disassembler changed or partial patch")
    return data.replace(OLD, NEW, 1), True


FETCH_OLD = """  static const char* kAnisoFilterNames[] = {
      "disabled", "max1to1", "max2to1", "max4to1", "max8to1", "max16to1", "keep",
  };"""
FETCH_NEW = FETCH_OLD + """
  // HULK/TEXTURE-FETCH-DISASM-BOUNDS: malformed/unknown decoded shader
  // attributes must not index diagnostic C-string arrays out of bounds.
  // Return a printable fallback; shader filter bits remain unchanged.
  const auto hulk_texture_filter_name = [&](xenos::TextureFilter filter) {
    const auto index = static_cast<int>(filter);
    return index >= 0 &&
                   static_cast<unsigned>(index) <
                       sizeof(kTextureFilterNames) / sizeof(kTextureFilterNames[0])
               ? kTextureFilterNames[index]
               : "unknown";
  };
  const auto hulk_aniso_filter_name = [&](xenos::AnisoFilter filter) {
    const auto index = static_cast<int>(filter);
    return index >= 0 &&
                   static_cast<unsigned>(index) <
                       sizeof(kAnisoFilterNames) / sizeof(kAnisoFilterNames[0])
               ? kAnisoFilterNames[index]
               : "unknown";
  };"""
REPLACEMENTS = {
    "kTextureFilterNames[static_cast<int>(attributes.mag_filter)]": "hulk_texture_filter_name(attributes.mag_filter)",
    "kTextureFilterNames[static_cast<int>(attributes.min_filter)]": "hulk_texture_filter_name(attributes.min_filter)",
    "kTextureFilterNames[static_cast<int>(attributes.mip_filter)]": "hulk_texture_filter_name(attributes.mip_filter)",
    "kAnisoFilterNames[static_cast<int>(attributes.aniso_filter)]": "hulk_aniso_filter_name(attributes.aniso_filter)",
    "kTextureFilterNames[static_cast<int>(attributes.vol_mag_filter)]": "hulk_texture_filter_name(attributes.vol_mag_filter)",
    "kTextureFilterNames[static_cast<int>(attributes.vol_min_filter)]": "hulk_texture_filter_name(attributes.vol_min_filter)",
}

def patch_fetch_text(source: str) -> tuple[str, bool]:
    ready = FETCH_NEW in source and all(
        new in source and old not in source for old, new in REPLACEMENTS.items()
    )
    if ready:
        return source, False
    if "HULK/TEXTURE-FETCH-DISASM-BOUNDS" in source or any(
        new in source for new in REPLACEMENTS.values()
    ):
        raise ValueError("Partial Hulk texture fetch disassembly guard")
    if source.count(FETCH_OLD) != 1 or not all(
        source.count(old) == 1 for old in REPLACEMENTS
    ):
        raise ValueError("ReXGlue texture fetch disassembly anchors changed")
    if "DataFormat=unlisted" not in source:
        raise ValueError("Apply prior vertex format disassembly fix first")
    source = source.replace(FETCH_OLD, FETCH_NEW, 1)
    for old, new in REPLACEMENTS.items():
        source = source.replace(old, new, 1)
    return source, True

def patch_text(source: str) -> tuple[str, bool]:
    vertex, vertex_changed = patch_vertex_text(source)
    result, fetch_changed = patch_fetch_text(vertex)
    return result, vertex_changed or fetch_changed

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_hulk_shader_disasm.py <rexglue-sdk>")
    path = Path(sys.argv[1]) / FILE
    updated, changed = patch_text(path.read_text(encoding="utf-8-sig"))
    if changed:
        path.write_text(updated, encoding="utf-8", newline="\n")
    print("Hulk Xenos vertex and texture-filter disassembly guards:",
          "installed" if changed else "already patched")


if __name__ == "__main__":
    main()
