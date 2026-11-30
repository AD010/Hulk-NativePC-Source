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


def count_matching_frames(directory: Path, width: int, height: int) -> int:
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
        if size == 54 + pixels and path.stat().st_size == size:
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
    if len(sys.argv) == 5 and sys.argv[1] == "--count-frames":
        print(count_matching_frames(Path(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])))
        sys.exit(0)
    original, output, root, w, h = sys.argv[1:]
    text = Path(original).read_text(encoding="utf-8-sig")
    result = configure(text, root, int(w), int(h))
    Path(output).write_text(result, encoding="utf-8")
