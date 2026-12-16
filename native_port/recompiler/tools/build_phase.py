#!/usr/bin/env python3
"""Run an isolated Windows build phase; keep raw game-derived logs private."""
import argparse
from pathlib import Path
import re
import subprocess
import sys

# Primary-source diagnostics are restricted to authored project code,
# including the isolated regression fixtures which execute during configure.
SOURCE = re.compile(
    r"(?i)(?:^|[\\/])(?P<path>(?:runtime|tools[\\/](?:recomp|symbols)|"
    r"src[\\/](?:game|common)|native_port/recompiler[\\/](?:tests|tools)|"
    r"native_port[\\/]src)[\\/][A-Za-z0-9_.\\/-]+\.(?:cpp|cc|c|h|hpp)):"
    r"(?P<line>\d+):(?P<col>\d+):\s*(?P<kind>fatal error|error):\s*(?P<msg>.*)$"
)
MESSAGE = re.compile(
    r"(?i)^(?:use of undeclared identifier|no member named|no matching function|no viable|"
    r"cannot initialize|cannot assign|cannot convert|cannot bind|incompatible|"
    r"invalid (?:operands|conversion|application|use)|expected |"
    r"unknown type name|redefinition of|conflicting types|too (?:few|many) arguments|"
    r"call to .* is ambiguous|non-constant-expression|static assertion failed|"
    r"'[^']+' file not found|variable .* is uninitialized|"
    r"out-of-line definition|member reference|return type|expression is not assignable|"
    r"implicit instantiation|incomplete type|not a member|"
    r"cannot form|does not refer to|explicit specialization|template argument|"
    r"unable to resolve|cannot take|default argument|use of deprecated|deprecated declaration|"
    r"'.*' is deprecated|declaration of .* is deprecated)"
)
CMAKE_ERROR = re.compile(
    r"(?i)^\s*CMake Error at (.+?):(\d+)\s+\(([^)]+)\):\s*(.*)$|"
    r"^\s*CMake Error:\s*(.*)$"
)
PYTHON_EXCEPTION = re.compile(
    r"^\s*(?P<kind>(?:[A-Za-z_][\w.]*\.)?(?:AssertionError|CalledProcessError|IndexError|KeyError|"
    r"RuntimeError|SystemExit|TypeError|ValueError|OSError|ImportError|"
    r"ModuleNotFoundError|FileNotFoundError)):\s*(?P<message>.*)$"
)
TEMP_CPP = re.compile(
    r"(?i)(?:^|[\\/])(?P<file>(?:constructors|metadata|draw|cache|"
    r"vertex_up_range_test|vertex_up_sdk_test|indexed_up_sdk_test|"
    r"bound_index_sdk_test)\.cpp|methods\.inc):"
    r"(?P<line>\d+):(?P<col>\d+):\s*(?P<kind>fatal error|error):\s*(?P<msg>.*)$"
)
ANY_CPP = re.compile(
    r"(?i)(?:^|[\\/])(?P<path>[A-Za-z0-9_.\\/-]+\.(?:cpp|cc|c|h|hpp)):"
    r"(?P<line>\d+):(?P<col>\d+):\s*(?P<kind>fatal error|error):\s*(?P<msg>.*)$"
)
MSVC_CPP = re.compile(
    r"(?i)(?:^|[\\/])(?P<path>[A-Za-z0-9_.\\/-]+\.(?:cpp|cc|c|h|hpp))"
    r"\((?P<line>\d+)(?:,(?P<col>\d+))?\):\s*"
    r"(?P<kind>fatal error|error|warning)(?:\s+[A-Z]+\d+)?\s*:\s*(?P<msg>.*)$"
)
# Do not scan arbitrary source/context lines for words such as "undefined" or
# "error code": they are common identifiers/comments and used to exhaust the
# bounded diagnostics list before the actual compiler failure. Exact source,
# MSVC and compiler-driver diagnostics are parsed above; this fallback is only
# for Ninja's failed-target marker and linker/driver lines not covered there.
NINJA_FAILURE_SIGNAL = re.compile(
    r"(?i)^\s*(?:FAILED:\s+|"
    r"(?:clang(?:\+\+|-cl)?|lld-link|ld\.lld|link|lib|llvm-lib|ninja|cmake)(?:\.exe)?"
    r"\s*:\s*(?:fatal error|error)(?:\s+[A-Z]+\d+)?\s*:|"
    r"(?:LINK|LNK)\s*:\s*fatal error\s+LNK\d{4}\b)"
)
NINJA_LINK_FAILURE = re.compile(
    r"(?i)\b(?:unresolved external symbol|undefined reference to|LNK\d{4})\b"
)

DRIVER_ERROR = re.compile(
    r"(?i)^\s*(?P<tool>clang(?:\+\+|-cl)?|lld-link|ld\.lld|ld|link|lib|llvm-lib|llvm-ar|"
    r"ninja|cmake)(?:\.exe)?\s*:\s*(?P<kind>fatal error|error)"
    r"(?:\s+(?P<code>[A-Z]+\d+))?\s*:\s*(?P<message>.*)$"
)
BUILD_TOOL_FAILURE = re.compile(
    r"(?i)^\s*(?:ninja|cmake)(?:\.exe)?:\s*"
    r"(?P<message>build stopped:.*|subcommand failed.*)$"
)
CTEST_FAILED = re.compile(
    r"^\s*(?:(?:\d+/\d+\s+)?Test\s+#\d+:\s+)?"
    r"(?P<name>hulk_xex_[A-Za-z0-9_]+)\s+.*\*{3}(?P<status>Failed|Not Run|Exception|Timeout|SEGFAULT)\b",
    re.IGNORECASE,
)
CTEST_FAILED_SUMMARY = re.compile(
    r"^\s*\d+\s*-\s*(?P<name>hulk_xex_[A-Za-z0-9_]+)\s+\((?P<status>[^)]+)\)\s*$",
    re.IGNORECASE,
)
CTEST_PERCENT_SUMMARY = re.compile(
    r"^\s*(?P<passed>\d+)%\s+tests?\s+passed,\s*(?P<failed>\d+)\s+tests?\s+failed(?:\s+out\s+of\s+(?P<total>\d+))?",
    re.IGNORECASE,
)

TEST_CHECK_FAILURE = re.compile(
    r"^\s*FAIL:\s*(?P<message>.*?)\s+at line\s+(?P<line>\d+)\s*$",
    re.IGNORECASE,
)

PYTHON_FRAME = re.compile(
    r"(?i)File [\"'].*?[\\/]native_port/recompiler[\\/]tools[\\/](?P<file>[A-Za-z0-9_.-]+\.py)"
    r"[\"'], line (?P<line>\d+), in (?P<function>[^\"']+)"
)
SAFE_PROGRESS = re.compile(r"^\[HULK_SHADER_QA\] [A-Za-z0-9 _=.-]{1,160}$")
ASSERTION = re.compile(r"(?i)^Assertion failed:\s*(.*?)(?:,\s*(?:file|function)\s+.*)?$")
CVAR_PROGRESS = re.compile(
    r"^\s*\d+:\s*\[CVAR\]\s*"
    r"(?P<message>(?:global-before|global-bool|global-int|global-double|global-string|"
    r"entered main|static registration passed|scalar conversion passed|"
    r"runtime updates passed|dynamic lifetime passed|validation passed|successful return))"
    r"\s*$"
)
PRIVATE_PATH_COMPONENTS = {"generated", "assets", "private-codegen-probe", ".."}


def sanitize(text):
    """Remove runner-local paths, download URLs and credential-like values."""
    value = re.sub(r"https?://[^\s)]+", "<remote URL withheld>", text)
    value = re.sub(
        r"(?i)\b(gh_token|token|password|authorization)\s*[:=]\s*[^\s,;]+",
        r"\1=<redacted>",
        value,
    )
    value = re.sub(r"\b[A-Z]:[\\/][^\s)]+", "<runner path withheld>", value)
    value = re.sub(r"(?i)\bdefault\.xex\b", "<private game input>", value)
    value = re.sub(r"(?i)\b(?:assets|generated)[\\/][^\s)]+", "<private build input>", value)
    value = re.sub(r"\s+", " ", value).strip()
    return value[:400]


def diagnostics(log):
    """Yield only actionable, sanitized diagnostics from an otherwise private log."""
    lines = log.splitlines()
    emitted = set()
    records = []

    def emit(record):
        if record and record not in emitted and len(emitted) < 30:
            emitted.add(record)
            records.append(record)

    index = 0
    while index < len(lines) and len(emitted) < 30:
        line = lines[index]
        match = SOURCE.search(line)
        if match:
            full_path = line[:match.end("path")].replace("\\", "/").lower()
            components = full_path.split("/")
            if not any(part in PRIVATE_PATH_COMPONENTS for part in components):
                path = match["path"].replace("\\", "/")
                message = sanitize(match["msg"].strip())
                emit(
                    f'{path}:{match["line"]}:{match["col"]}: '
                    f'{match["kind"]}: {message}'
                )
                index += 1
                continue
            # Let the private-path classifier below emit only a safe label.

        fixture = TEMP_CPP.search(line)
        if fixture:
            message = sanitize(fixture["msg"].strip())
            emit(
                f'{fixture["file"]}:{fixture["line"]}:{fixture["col"]}: '
                f'{fixture["kind"]}: {message}'
            )
            index += 1
            continue

        any_cpp = ANY_CPP.search(line)
        if any_cpp:
            source_path = any_cpp["path"].replace("\\", "/")
            components = [part.lower() for part in source_path.split("/")]
            basename = source_path.rsplit("/", 1)[-1]
            if "assets" in components:
                pass  # Original private asset sources are never summarized.
            elif any(part in {"generated", "private-codegen-probe", ".."} for part in components):
                emit(
                    f"Generated/private game-code compile failure: "
                    f'{basename}:{any_cpp["line"]}:{any_cpp["col"]} '
                    "(source details withheld)"
                )
            else:
                emit(
                    f'{basename}:{any_cpp["line"]}:{any_cpp["col"]}: '
                    f'{any_cpp["kind"]}: {sanitize(any_cpp["msg"])}'
                )
            index += 1
            continue

        # clang-cl's Windows renderer uses file(line,column): error Cxxxx: ...
        # Do not expose symbols or messages from generated game-derived code.
        msvc_cpp = MSVC_CPP.search(line)
        if msvc_cpp:
            # Warnings can be numerous in DiligentCore and must never exhaust
            # the bounded diagnostic budget before the first actionable error.
            if "error" not in msvc_cpp["kind"].lower():
                index += 1
                continue
            source_path = msvc_cpp["path"].replace("\\", "/")
            components = [part.lower() for part in source_path.split("/")]
            basename = source_path.rsplit("/", 1)[-1]
            column = msvc_cpp["col"] or "?"
            if "assets" in components:
                pass
            elif any(part in {"generated", "private-codegen-probe", ".."} for part in components):
                emit(
                    f"Generated/private game-code compile failure: "
                    f'{basename}:{msvc_cpp["line"]}:{column} (source details withheld)'
                )
            else:
                emit(
                    f'{basename}:{msvc_cpp["line"]}:{column}: '
                    f'{msvc_cpp["kind"]}: {sanitize(msvc_cpp["msg"])}'
                )
            index += 1
            continue

        driver = DRIVER_ERROR.match(line)
        if driver:
            code = f' {driver["code"]}' if driver["code"] else ""
            message = sanitize(driver["message"])
            # Link diagnostics may contain generated PPC override identifiers;
            # keep the actionable linker code but never publish guest symbols.
            message = re.sub(
                r"(?i)(?:__imp__)?sub_[0-9a-f]{8}",
                "<generated PPC symbol withheld>",
                message,
            )
            emit(f'{driver["tool"]}: {driver["kind"]}{code}: {message}')
            index += 1
            continue

        stopped = BUILD_TOOL_FAILURE.match(line)
        if stopped:
            emit(f"Build tool: {sanitize(stopped['message'])}")
            index += 1
            continue

        failed_test = CTEST_FAILED.match(line) or CTEST_FAILED_SUMMARY.match(line)
        if failed_test:
            emit(f'CTest failed: {failed_test["name"]} ({sanitize(failed_test["status"])})')
            index += 1
            continue

        ctest_summary = CTEST_PERCENT_SUMMARY.match(line)
        if ctest_summary:
            total = ctest_summary["total"] or "unknown"
            emit(f'CTest summary: {ctest_summary["passed"]}% passed; {ctest_summary["failed"]} failed of {total}')
            index += 1
            continue

        check_failure = TEST_CHECK_FAILURE.match(line)
        if check_failure:
            emit(f'Test assertion: {sanitize(check_failure["message"])} at line {check_failure["line"]}')
            index += 1
            continue

        if "No tests were found" in line:
            emit("CTest error: no registered tests were found")
            index += 1
            continue

        frame = PYTHON_FRAME.search(line)
        if frame:
            emit(
                f'Python frame: native_port/recompiler/tools/{frame["file"]}:'
                f'{frame["line"]} ({frame["function"].strip()})'
            )
            index += 1
            continue

        progress = SAFE_PROGRESS.match(line.strip())
        if progress:
            emit(progress.group(0))
            index += 1
            continue

        cvar_progress = CVAR_PROGRESS.match(line)
        if cvar_progress:
            emit(f'[CVAR] {cvar_progress["message"]}')
            index += 1
            continue

        assertion = ASSERTION.match(line.strip())
        if assertion:
            emit(f'C++ test assertion failed: {sanitize(assertion.group(1))}')
            index += 1
            continue

        cmake = CMAKE_ERROR.match(line)
        if cmake:
            if cmake.group(1) is not None:
                cmake_file = re.split(r"[\\/]", cmake.group(1))[-1]
                header = (
                    f"CMake Error at {cmake_file}:{cmake.group(2)} "
                    f"({cmake.group(3)})"
                )
                first_message = cmake.group(4)
            else:
                header = "CMake Error"
                first_message = cmake.group(5)
            details = []
            if first_message:
                details.append(sanitize(first_message))
            cursor = index + 1
            while cursor < len(lines) and len(details) < 4:
                candidate = lines[cursor].strip()
                if (
                    not candidate
                    or candidate.startswith(("Call Stack", "CMake Error", "CMake Warning", "-- "))
                ):
                    break
                if candidate:
                    details.append(sanitize(candidate))
                cursor += 1
            detail = " | ".join(part for part in details if part)
            emit(f"{header}: {detail}" if detail else header)
            index = max(index + 1, cursor)
            continue

        exception = PYTHON_EXCEPTION.match(line)
        if exception:
            kind = exception.group("kind")
            message = exception.group("message").strip()
            if kind.endswith("CalledProcessError"):
                message = "subprocess command failed; arguments withheld"
            else:
                message = sanitize(message)
            emit(f"Python {kind}: {message}" if message else f"Python {kind}")
        index += 1

    if any(item.startswith("Build tool:") for item in records):
        # Ninja sometimes emits only "subcommand failed" on stderr although
        # the useful clang-cl/LINK line is present in the private combined log.
        # Add a small sanitized failure tail when structured diagnostics miss it.
        failure_lines = []
        seen_failure_lines = set()
        for line in lines:
            stripped = line.strip()
            if not stripped:
                continue
            if stripped.startswith("FAILED:"):
                target = stripped[len("FAILED:"):].strip()
                target = re.split(r"\s+", target)[-1].replace("\\", "/").rsplit("/", 1)[-1]
                record = f"FAILED target: {sanitize(target)}"
            elif NINJA_FAILURE_SIGNAL.search(stripped) or NINJA_LINK_FAILURE.search(stripped):
                safe = sanitize(stripped)
                safe = re.sub(r"(?i)(?:__imp__)?sub_[0-9a-f]{8}",
                              "<generated PPC symbol withheld>", safe)
                if "generated" in safe.lower() or "private-codegen-probe" in safe.lower():
                    safe = re.sub(
                        r"(?i)(?:[A-Za-z0-9_.-]+[\\/])*[A-Za-z0-9_.-]+\.(?:cpp|cc|c|h|hpp|obj)",
                        "<generated source withheld>", safe)
                record = f"Failure context: {safe[:360]}"
            else:
                continue
            if record not in seen_failure_lines:
                seen_failure_lines.add(record)
                failure_lines.append(record)
            if len(failure_lines) >= 12:
                break
        for record in failure_lines:
            emit(record)

    yield from records


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--phase",
        required=True,
        choices=("configure", "abi-tests", "scanner", "recompiler", "codegen", "host", "game-dll"),
    )
    p.add_argument("--log", required=True, type=Path)
    p.add_argument("command", nargs=argparse.REMAINDER)
    a = p.parse_args()
    cmd = a.command[1:] if a.command[:1] == ["--"] else a.command
    if not cmd:
        p.error("missing command")
    a.log.parent.mkdir(parents=True, exist_ok=True)
    print(f"XEXRecomp build phase: {a.phase}", flush=True)
    with a.log.open("ab") as stream:
        stream.write(f"\n===== {a.phase} =====\n".encode())
        stream.flush()
        begin = stream.tell()
        result = subprocess.run(cmd, stdout=stream, stderr=subprocess.STDOUT, check=False)
        stream.write(f"\n===== {a.phase}: exit {result.returncode} =====\n".encode())
    if result.returncode:
        with a.log.open("rb") as stream:
            stream.seek(begin)
            data = stream.read().decode("utf-8", errors="replace")
        count = 0
        for record in diagnostics(data):
            print(record, flush=True)
            count += 1
        print(f"FAILED BUILD_PHASE={a.phase}; exit={result.returncode}; actionable diagnostics={count}", flush=True)
    else:
        print(f"COMPLETED BUILD_PHASE={a.phase}", flush=True)
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
