"""Configure an isolated cloud QA copy; never modify retail defaults."""
import json
import re
import sys
import tomllib
from pathlib import Path


def configure(source: str, root: str, width: int, height: int) -> str:
    if (width, height) not in {(640, 360), (640, 400)}:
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
    original, output, root, w, h = sys.argv[1:]
    text = Path(original).read_text(encoding="utf-8-sig")
    result = configure(text, root, int(w), int(h))
    Path(output).write_text(result, encoding="utf-8")
