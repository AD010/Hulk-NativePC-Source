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

# Match OriginalArchiveLocations/FindAutomaticArchives in the native host.
# The QA ZIP path must authenticate the same coherent physical family as
# the Drive path, instead of proving only that default.xex is present.
def validate_game_root(root: Path):
    from hashlib import sha256
    pins = {
        "ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d",
        "46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820",
    }
    names = ("INDEX.IND", "indexXBOX360.ind", "index(1).ind", "index(2).ind")
    legacy = (root / "DATA" / "XENON", root / "Data" / "Xenon", root / "XENON")
    candidates = []
    for base in (root / "Data", root / "DATA", root / "Assets", *legacy, root):
        dirs = (base, base / "USENGLISH", base / "UKENGLISH")
        for directory in dirs:
            for name in names:
                index = directory / name
                for physical in ((directory, base) if directory != base else dirs):
                    candidates.append((index, physical))
    for name in names:
        for base in legacy:
            for physical in (base, base / "USENGLISH", base / "UKENGLISH"):
                candidates.append((root / name, physical))
    resident = False
    for index, physical in dict.fromkeys(candidates):
        models, textures = physical / "MODELS.ARC", physical / "TEXTURES.ARC"
        if not all(p.is_file() for p in (index, models, textures)):
            continue
        if index.stat().st_size != 534176 or sha256(index.read_bytes()).hexdigest() not in pins:
            continue
        streams = next((physical / name for name in
                        ("TEXSTREAMS.ARC", "TEXSTREAM.ARC", "TexStreams.arc", "TEXSTREA.ARC")
                        if (physical / name).is_file()), None)
        try:
            validate(index, models, textures, streams if streams is not None else "-")
        except (OSError, ValueError):
            continue
        if streams is not None:
            return True
        resident = True
    if not resident:
        raise ValueError("No coherent original graphics ARC family")
    return False


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--game-root":
        try:
            complete = validate_game_root(Path(sys.argv[2]))
        except (OSError, ValueError):
            sys.exit("Original graphics archive family validation failed")
        if not complete:
            sys.exit("Full-game visual QA requires original texture stream ARC")
        print("Complete original graphics archive family verified")
        sys.exit(0)
    if len(sys.argv) != 5:
        sys.exit("Expected index, models, textures, streams (or -)")
    try:
        validate(*sys.argv[1:])
    except (OSError, ValueError):
        # Never print a private filesystem path or raw source data.
        sys.exit("Original graphics archive range validation failed")
    print("Original graphics resource census and ranges verified")
