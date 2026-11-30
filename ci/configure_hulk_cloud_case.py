"""Configure an isolated cloud QA copy; never modify retail defaults."""
import json
import re
import sys
import struct
import tomllib
from pathlib import Path

# One ordered matrix shared by the launcher, acceptance gate and tests.
# CPU Vulkan gets a longer observation window for the larger render targets.
CLOUD_CASES = (
    {"id": "source-aspect", "width": 1280, "height": 720, "samples": 18},
    {"id": "source-aspect-2x", "width": 2560, "height": 1440, "samples": 24},
    {"id": "native-16x10", "width": 1280, "height": 800, "samples": 18},
    {"id": "native-16x10-full", "width": 2560, "height": 1600, "samples": 24},
)


def count_matching_frames(directory: Path, width: int, height: int, visible_only: bool = False) -> int:
    """Count only complete native QA BMPs at the requested physical size."""
    count = 0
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
        count += 1
    return count


def configure(source: str, root: str, width: int, height: int) -> str:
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
    original, output, root, w, h = sys.argv[1:]
    text = Path(original).read_text(encoding="utf-8-sig")
    result = configure(text, root, int(w), int(h))
    Path(output).write_text(result, encoding="utf-8")
