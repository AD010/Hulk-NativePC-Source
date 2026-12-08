"""Configure an isolated cloud QA copy; never modify retail defaults."""
import json
import re
import sys
import struct
import hashlib
import tomllib
from pathlib import Path

# One ordered matrix shared by the launcher, acceptance gate and tests.
# CPU Vulkan gets a longer observation window for the larger render targets.
CLOUD_CASES = (
    {"id": "source-aspect", "width": 1280, "height": 720, "samples": 104, "missing_intro": False},
    {"id": "source-aspect-2x", "width": 2560, "height": 1440, "samples": 56, "missing_intro": True},
    {"id": "native-16x10", "width": 1280, "height": 800, "samples": 56, "missing_intro": True},
    {"id": "native-16x10-full", "width": 2560, "height": 1600, "samples": 72, "missing_intro": True},
)


def matching_frames(directory: Path, width: int, height: int, visible_only: bool = False):
    """Yield only complete native QA BMPs at the requested physical size."""
    for path in directory.glob("eor-source-*.bmp"):
        with path.open("rb") as stream:
            header = stream.read(54)
        if len(header) != 54 or header[:2] != b"BM":
            continue
        size, = struct.unpack_from("<I", header, 2)
        offset, dib, w, h, planes, bits, compression, pixels = struct.unpack_from(
            "<IIiiHHII", header, 10
        )
        if (offset, dib, w, h, planes, bits, compression, pixels) != (
            54, 40, width, -height, 1, 32, 0, width * height * 4
        ):
            continue
        if size != 54 + pixels or path.stat().st_size != size:
            continue
        if visible_only:
            # Reject a clear, a flat nonblack background, and isolated noise.
            # Sample the actual RGB bytes in a regular grid; alpha is not
            # visual evidence. This is a smoke gate, not scene recognition.
            raw = path.read_bytes()
            if len(raw) != size:
                continue
            colors = []
            for y in range(1, 65):
                row = min(height-1, y*height//65)*width
                for x in range(1, 65):
                    at = 54 + (row+min(width-1, x*width//65))*4
                    colors.append(tuple(raw[at:at+3]))
            bright = sum(max(c) >= 16 for c in colors)
            distinct = {tuple(v//8 for v in c) for c in colors}
            if bright < 16 or len(distinct) < 8:
                continue
        yield path


def count_matching_frames(directory: Path, width: int, height: int, visible_only: bool = False) -> int:
    return sum(1 for _ in matching_frames(directory, width, height, visible_only))


PHASES = ("intro", "menu", "play", "move", "pause", "resume")
FRAME_NAME = re.compile(r"eor-source-(intro|menu|play|move|pause|resume)-(\d+)-(\d+)-(\d+)\.bmp\Z")


def phase_evidence(directory: Path, width: int, height: int) -> dict:
    """A movie, clear, or UI-only draw cannot satisfy a 3D evidence gate.

    The phase is the input driver's requested phase, not game identity.
    The renderer supplies the source epoch and actual 3D draw counts.
    A distinct RGB grid in two epochs is a smoke condition, not a visual
    quality certification or a guarantee of responsive player controls.
    """
    result = {phase: {"visible": 0, "perspective": 0, "archive_3d": 0,
                      "distinct_3d": 0, "distinct_archive_3d": 0}
              for phase in PHASES}
    seen = set()
    grids = {phase: set() for phase in PHASES}
    archive_grids = {phase: set() for phase in PHASES}
    for path in sorted(matching_frames(directory, width, height, True)):
        match = FRAME_NAME.fullmatch(path.name)
        if not match:
            continue
        phase, seq, perspective, models = match.groups()
        seq, perspective, models = map(int, (seq, perspective, models))
        if not seq or models > perspective or seq in seen:
            continue
        seen.add(seq)
        record = result[phase]
        record["visible"] += 1
        if not perspective:
            continue
        record["perspective"] += 1
        raw = path.read_bytes()
        # Ignore alpha and tolerate tiny changes; compare a fixed RGB grid.
        signature = hashlib.sha256(bytes(
            raw[54 + (min(height-1,y*height//33)*width+min(width-1,x*width//33))*4+c]//8
            for y in range(1,33) for x in range(1,33) for c in range(3))).hexdigest()
        grids[phase].add(signature)
        if models:
            record["archive_3d"] += 1
            archive_grids[phase].add(signature)
    # Require independently captured post-movement pixels that differ
    # from the pre-movement evidence; animated scenes may still qualify,
    # so this is explicitly not proof of actual player displacement.
    result["move"]["new_archive_grids"] = len(archive_grids["move"] - archive_grids["play"])
    result["resume"]["new_archive_grids"] = len(archive_grids["resume"] - archive_grids["pause"])
    for phase in PHASES:
        result[phase]["distinct_3d"] = len(grids[phase])
        result[phase]["distinct_archive_3d"] = len(archive_grids[phase])
    return result


def configure(source: str, root: str, width: int, height: int, *, signal_migration: bool = False) -> str:
    if (width, height) not in {(case['width'], case['height']) for case in CLOUD_CASES}:
        raise ValueError("Unknown cloud test viewport")
    original = tomllib.loads(source)
    expected = {
        "game_data_root": "",
        "window_width": 0,
        "window_height": 0,
        "fullscreen": True,
    }
    updates = {
        "game_data_root": root.replace("\\", "/"),
        "window_width": width,
        "window_height": height,
        "fullscreen": False,
    }
    for key, old in expected.items():
        if original.get(key) != old:
            raise ValueError(f"Unexpected retail default: {key}")
        literal = json.dumps(updates[key], ensure_ascii=False)
        source, n = re.subn(
            rf"(?m)^{key}[ \t]*=[^\r\n]*",
            lambda _: f"{key} = {literal}", source,
        )
        if n != 1:
            raise ValueError(f"Missing or ambiguous QA key: {key}")
    if signal_migration:
        key = "hulk_eor_signal_witness"
        if key in original:
            if original[key] is not False:
                raise ValueError("Unexpected retail signal witness setting")
            source, n = re.subn(r"(?m)^hulk_eor_signal_witness[ \t]*=[^\r\n]*",
                                "hulk_eor_signal_witness = true", source)
            if n != 1:
                raise ValueError("Missing or ambiguous signal witness key")
        else:
            source += "\nhulk_eor_signal_witness = true\n"
        updates[key] = True
    parsed = tomllib.loads(source)
    if parsed != {**original, **updates}:
        raise ValueError("Unexpected QA TOML change")
    return source


if __name__ == "__main__":
    if sys.argv[1:] == ["--list-cases"]:
        print(json.dumps(CLOUD_CASES))
        sys.exit(0)
    if len(sys.argv) == 5 and sys.argv[1] in ("--count-frames", "--count-visible-frames"):
        print(count_matching_frames(Path(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]),
                                    visible_only=sys.argv[1] == "--count-visible-frames"))
        sys.exit(0)
    if len(sys.argv) == 5 and sys.argv[1] == "--phase-evidence":
        print(json.dumps(phase_evidence(Path(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]))))
        sys.exit(0)
    args = sys.argv[1:]
    signal_migration = len(args) == 6 and args[-1] == "--signal-migration"
    if signal_migration:
        args = args[:-1]
    original, output, root, w, h = args
    text = Path(original).read_text(encoding="utf-8-sig")
    result = configure(text, root, int(w), int(h), signal_migration=signal_migration)
    Path(output).write_text(result, encoding="utf-8")
