#!/usr/bin/env python3
"""Verify the USA XAM import backport and its SDK runtime registration."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src" / "sdk" / "hulk_usa_missing_imports.cpp"
CMAKE = ROOT / "CMakeLists.txt"

EXPECTED = {
    0x135: "XNetLogonGetMachineID",
    0x217: "XamUserGetMembershipTierFromXUID",
    0x218: "XamUserGetOnlineCountryFromXUID",
    0x2F5: "XamReadTile",
    0x30A: "XamParseGamerTileKey",
    0x2C0: "XamShowMessagesUI",
    0x2CC: "XamShowMessageComposeUI",
    0x2C5: "XamShowAchievementsUI",
    0x2C7: "XamShowMarketplaceUI",
    0x2C8: "XamShowPlayersUI",
    0x2CD: "XamShowGameInviteUI",
    0x2CE: "XamShowFriendRequestUI",
    0x2CA: "XamShowMessageBoxUI",
}

EXPORT = re.compile(
    r"\bXAM_EXPORT\s*\(\s*(0x[0-9a-fA-F]+|[0-9]+)\s*,\s*([A-Za-z_]\w*)\s*\)"
)


def strip_cpp_comments(source: str) -> str:
    token = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.DOTALL)
    out: list[str] = []
    pos = 0
    for match in token.finditer(source):
        out.append(source[pos:match.start()])
        item = match.group(0)
        out.append(item if item.startswith('"') else "\n" * item.count("\n"))
        pos = match.end()
    out.append(source[pos:])
    return "".join(out)


def collect_exports(runtime: Path) -> dict[int, list[tuple[str, str]]]:
    found: dict[int, list[tuple[str, str]]] = {}
    for path in sorted(runtime.rglob("*.cpp")):
        source = strip_cpp_comments(path.read_text(encoding="utf-8"))
        for match in EXPORT.finditer(source):
            ordinal = int(match.group(1), 0)
            found.setdefault(ordinal, []).append(
                (match.group(2), path.relative_to(runtime).as_posix())
            )
    return found


def main() -> int:
    if not SOURCE.is_file() or not CMAKE.is_file():
        raise SystemExit("Hulk USA XAM backport source or CMake file is missing")

    source = SOURCE.read_text(encoding="utf-8")
    cleaned = strip_cpp_comments(source)
    rows = EXPORT.findall(cleaned)
    observed = {int(ordinal, 0): name for ordinal, name in rows}
    if len(rows) != len(EXPECTED) or observed != EXPECTED:
        print(f"expected XAM export table {EXPECTED!r}, got {observed!r}", file=sys.stderr)
        return 1

    required_semantics = {
        0x135: ("W64(a[0], 0);", "return kNotSignedIn;"),
        0x217: ("return 0;",),
        0x218: ("return 103;",),
        0x2F5: ("Complete(a[7], kErrorNotFound)",),
        0x30A: ("return kErrorNotFound;",),
        0x2C0: ("ShowUi();", "return kErrorSuccess;"),
        0x2CC: ("ShowUi();", "return kErrorSuccess;"),
        0x2C5: ("ShowUi();", "return kErrorSuccess;"),
        0x2C7: ("ShowUi();", "return kErrorSuccess;"),
        0x2C8: ("ShowUi();", "return kErrorSuccess;"),
        0x2CD: ("ShowUi();", "return kErrorSuccess;"),
        0x2CE: ("ShowUi();", "return kErrorSuccess;"),
        0x2CA: ("ShowUi();", "W32(a[7], a[5]);", "Complete(a[8], kErrorSuccess)"),
    }
    for ordinal, needles in required_semantics.items():
        name = EXPECTED[ordinal]
        match = re.search(
            rf"XAM_EXPORT\\s*\\(\\s*(?:0x{ordinal:X}|{ordinal})\\s*,\\s*{re.escape(name)}\\s*\\)\\s*\\{{",
            cleaned,
            re.IGNORECASE,
        )
        if not match:
            print(f"missing function body for {name}", file=sys.stderr)
            return 1
        depth = 1
        i = match.end()
        start = i
        while i < len(cleaned) and depth:
            if cleaned[i] == "{":
                depth += 1
            elif cleaned[i] == "}":
                depth -= 1
            i += 1
        if depth:
            print(f"unterminated function body for {name}", file=sys.stderr)
            return 1
        body = cleaned[start:i - 1]
        if any(needle not in body for needle in needles):
            print(f"ABI/behavior check failed for {name}", file=sys.stderr)
            return 1

    cmake = CMAKE.read_text(encoding="utf-8")
    if cmake.count('src/sdk/hulk_usa_missing_imports.cpp') != 2:
        print("CMake must contain exactly one source copy and one fixture invocation", file=sys.stderr)
        return 1
    if cmake.count('test_hulk_usa_missing_imports.py') != 2:
        print("CMake must run the import fixture and SDK registration audit", file=sys.stderr)
        return 1

    if len(sys.argv) == 2:
        runtime = Path(sys.argv[1]) / "runtime"
        if not runtime.is_dir():
            print(f"SDK runtime directory not found: {runtime}", file=sys.stderr)
            return 1
        exports = collect_exports(runtime)
        for ordinal, name in EXPECTED.items():
            matches = exports.get(ordinal, [])
            if len(matches) != 1 or matches[0][0] != name:
                print(
                    f"SDK export 0x{ordinal:X}: expected one {name}, got {matches}",
                    file=sys.stderr,
                )
                return 1
    elif len(sys.argv) != 1:
        print("usage: test_hulk_usa_missing_imports.py [SDK_ROOT]", file=sys.stderr)
        return 2

    print("[HULK/USA-XAM] 13 source-backed XAM exports and unique SDK registrations verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
