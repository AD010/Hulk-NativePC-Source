#!/usr/bin/env python3
"""Validate private cloud archive ranges with the existing original EoR parser."""
from pathlib import Path
import sys
from audit_hulk_pc_x360_ui_assets import parse_index

def validate(index, models, textures, streams):
    parsed = parse_index(Path(index).read_bytes())
    if parsed["endianness"] != "big":
        raise ValueError("Not an original Xbox index")
    for name, expected, file in (("Models", 4174, models),
                                 ("Textures", 6669, textures),
                                 ("TexStreams", 5836, streams)):
        records = parsed["groups"].get(name, [])
        if len(records) != expected:
            raise ValueError("Original graphics census mismatch: " + name)
        if file == "-" and name == "TexStreams":
            continue
        length = Path(file).stat().st_size
        if length <= 0 or any(row["offset"] + row["size"] > length for row in records):
            raise ValueError("Original graphics ranges outside archive: " + name)

if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("Expected index, models, textures, streams (or -)")
    try:
        validate(*sys.argv[1:])
    except (OSError, ValueError):
        # Never print a private filesystem path or raw source data.
        sys.exit("Original graphics archive range validation failed")
    print("Original graphics resource census and ranges verified")
