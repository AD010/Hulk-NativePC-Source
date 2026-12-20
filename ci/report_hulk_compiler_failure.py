#!/usr/bin/env python3
"""Emit bounded, sanitized compiler failures from a PRIVATE Hulk build log.

Only diagnostic categories and public/SDK *source filenames* are printed.
Never print PPC instructions, generated guest code, XEX bytes or arbitrary
log lines. Designed for the already-existing public Windows workflow.
"""
from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path
import re

ERROR = re.compile(
    r"(?i)\b(?:fatal error|error C\d{4}|error LNK\d{4}|"
    r"error MSB\d{4}|error:|CMake Error|ValueError:|"
    r"AssertionError:|ModuleNotFoundError:|Exception:|"
    r"Command failed with exit code|FAILED:|ninja: (?:error|build stopped)|"
    r"undefined reference|unresolved external symbol|duplicate symbol|cannot open output file)"
)
MSVC = re.compile(r"(?i)\b(?:fatal )?error (C\d{4}|LNK\d{4}|MSB\d{4})\b")
STAGE = re.compile(r"(?i)(?:^|\s)RUN:\s*(.*)")
SOURCE = re.compile(
    r"(?i)([\w.-]+\.(?:cpp|c|h|hpp|py|cmake|ps1))"
)
EXTRA = re.compile(
    r"(?i)\b(?:ValueError|AssertionError|ModuleNotFoundError|Exception|"
    r"CMake Error|ninja: error|ninja: build stopped|undefined reference|"
    r"fatal error|error:|FAILED:|Command failed with exit code|unresolved external symbol|duplicate symbol|cannot open output file)"
)
# A function named sub_XXXXXXXX or a generated guest-source filename must not
# accidentally be published in CI. The standard errors keep only the class,
# compiler error code, and non-proprietary source basename.
PRIVATE = re.compile(r"(?i)(?:sub_[0-9a-f]{8}|[\w]+_recomp\.\d+\.cpp)")
SECRET = re.compile(r"(?i)(?:GH_TOKEN|GITHUB_TOKEN|password|secret|xex|xexp)")



# Only well-known compiler command names and PUBLIC script basenames.
# Never copy a command's arbitrary arguments (they can contain guest paths).
KNOWN_TOOLS = ("python", "cmake", "ninja", "clang++", "clang-cl",
               "git", "rexglue.exe", "powershell.exe", "ctest")
ALLOWED_FAILURE_HINTS = {
    "unrecognized arguments": "invalid-cli-arguments",
    "invalid choice": "invalid-cli-choice",
    "no such file or directory": "missing-file-or-directory",
    "not found": "file-or-tool-not-found",
    "not recognized": "command-not-recognized",
    "unable to": "tool-unable-to",
    "failed to": "tool-reported-failure",
    "access is denied": "filesystem-access-denied",
    "permission denied": "filesystem-permission-denied",
    "unknown argument": "unknown-cli-argument",
    "unknown option": "unknown-cli-option",
    "out of memory": "out-of-memory",
    "no space left on device": "disk-full",
    "invalid syntax": "python-syntax",
    "missing terminating": "unterminated-token",
    "expected expression": "expected-expression",
    "expected identifier": "expected-identifier",
    "expected parameter declarator": "expected-parameter-declarator",
    "expected ')'": "expected-close-paren",
    "no member named": "missing-member",
    "use of undeclared identifier": "undeclared-identifier",
    "no matching function": "no-matching-function",
    "too many arguments": "too-many-arguments",
    "too few arguments": "too-few-arguments",
    "syntaxerror": "python-syntax",
    "could not resolve": "unresolved-dependency",
    "command failed with exit code": "build-command-exit-nonzero",
    "expected one linked production vulkan pixel test": "vulkan-pixel-test-output-count",
    "unified direct runtime did not link incredible_hulk.exe": "nativepc-executable-missing",
    "ninja: build stopped": "ninja-subcommand-failed",
    "subcommand failed": "build-subcommand-failed",
    "failed:": "ninja-failed-step",
    "exception:": "powershell-build-exception",
}


# Unittest case names are from source-only test_*.py and are safe to
# expose. The private compiler log may contain game paths and PPC code:
# NEVER print full failure lines, assertions or tracebacks.
UNITTEST_FAILURE = re.compile(
    r"(?m)^(?:FAIL|ERROR): (test_[A-Za-z0-9_]{3,100}) "
    r"\([A-Za-z0-9_.]{1,128}\)\s*$"
)

def failed_source_tests(log: str, cap: int = 8) -> list[str]:
    names = Counter(UNITTEST_FAILURE.findall(log))
    if not names:
        return ["failing_source_tests=none-identified"]
    return ["failing_source_tests=" + ", ".join(
        f"{name}:{count}" for name, count in names.most_common(cap))]


def stage_report(log: str, cap: int = 8) -> list[str]:
    stages = []
    for line in log.splitlines():
        match = STAGE.search(line)
        if not match:
            continue
        command = match.group(1).strip()
        if not command:
            continue
        tool = next((name for name in KNOWN_TOOLS
                     if re.search(r"(?i)(?:^|[\\/\s])" + re.escape(name) +
                                  r"(?:\s|$)", command)), None)
        if not tool:
            continue
        files = SOURCE.findall(command)
        # Source only: reveal ci/python script filename when it is part of the
        # repository's own CI directory. No paths/command args are printed.
        script = next((name for name in files
                       if name.startswith(("test_", "patch_", "audit_", "repair_",
                                           "check_", "seed_", "run_", "hulk_"))
                       and name.endswith(".py") and not SECRET.search(name)), "")
        label = tool + (" script=" + script if script else "")
        if tool == "cmake":
            target = re.search(
                r"(?i)(?:^|\s)--target\s+([A-Za-z0-9_.-]+)(?:\s|$)",
                command)
            allowed_targets = {
                "hulk_cloud_vulkan_pixel_test",
                "hulk_original_target_graph_test",
                "hulk_xex_abi_tests",
                "hulk_xex_scan",
                "xex_recomp",
                "recompile_incredible_hulk",
                "incredible_hulk",
            }
            if target and target.group(1) in allowed_targets:
                label += " target=" + target.group(1)
        # Three distinct source mutations share a filename. The 21-Nov
        # Windows failure redacted their modes, so an index fix and a mip fix
        # were indistinguishable. Only literal audited mode names are safe.
        if script == "patch_sdk_hulk_xenia_edge.py":
            modes = [mode for mode in ("index-pool", "packed-mip", "spirv-scalar")
                     if re.search(r"(?<![A-Za-z0-9_-])" + re.escape(mode) +
                                  r"(?![A-Za-z0-9_-])", command)]
            if len(modes) == 1:
                label += " mode=" + modes[0]
        stages.append(label)
    if not stages:
        return ["last_commands=unavailable"]
    return ["last_commands=" + " -> ".join(stages[-cap:])]


def hint_report(log: str, cap: int = 12) -> list[str]:
    hints = []
    for line in log.splitlines():
        if not ERROR.search(line):
            continue
        lower = line.lower()
        hints.extend(name for needle, name in ALLOWED_FAILURE_HINTS.items()
                     if needle in lower)
    counts = Counter(hints)
    return ["error_hints=" + ", ".join(
        f"{name}:{count}" for name, count in counts.most_common(cap)
    )] if counts else ["error_hints=unclassified"]


def summarize(text: str, cap: int = 16) -> list[str]:
    lines = text.splitlines()
    matches = []
    for line in lines:
        if not ERROR.search(line):
            continue
        codes = MSVC.findall(line)
        if codes:
            category = codes[-1].upper()
        else:
            found = EXTRA.search(line)
            category = found.group(0).lower() if found else "unknown compiler failure"
        source = SOURCE.findall(line)
        safe = [name for name in source
                if not PRIVATE.search(name) and not SECRET.search(name)
                and not name.lower().endswith((".xex", ".xexp"))]
        basename = safe[0] if safe else "source-unavailable"
        matches.append(f"{category} [{basename}]")
    if not matches:
        return ["No classified compiler errors; inspect private diagnostics"]
    unique = Counter(matches)
    result = [f"{name} count={n}" for name, n in unique.most_common(cap)]
    result.append(f"classified_error_lines={len(matches)}")
    return result



# Only locations in checked-in public native_port/src or ci files. Never
# publish generated PPC paths, source text, diagnostic message or arguments.
PUBLIC_LOCATION = re.compile(
    r"(?i)(?:(?:^|[\\/])(?:native_port[\\/]src[\\/]|native_port[\\/]recompiler[\\/]|ci[\\/])(?:[\w.-]+[\\/])*|(?:^|\s)(?=CMakeLists\.txt))"
    # Expose only tracked public basenames, including relative CMake diagnostics.
    r"([\w.-]+\.(?:cpp|c|h|hpp|py|txt))"
    r"(?::(\d{1,6})(?::\d{1,6})?|\((\d{1,6})(?:,\d{1,6})?\))"
)

# CMake can fail inside the pinned XEXRecomp submodule or a CMake module.
# Publish only its basename and line, never the external absolute source path.
CMAKE_ERROR_LOCATION = re.compile(
    r"(?i)\bCMake Error at\s*(?:[A-Za-z]:)?(?:[^:\r\n]*[\\/])?"
    r"([\w.-]+\.(?:cmake|txt)):(\d{1,6})(?:\s+\([^)]*\))?:"
)

PUBLIC_TRACEBACK_FRAME = re.compile(
    r"""(?i)\bFile\s+["'](?:[^"']*[\\/])?(?:native_port[\\/](?:src|recompiler[\\/](?:src|tools|tests))|ci)[\\/](?:[\w.-]+[\\/])*([\w.-]+\.(?:cpp|c|h|hpp|py))["'],\s*line\s+(\d+)\b"""
)


def public_error_locations(log: str, cap: int = 16) -> list[str]:
    locations = Counter()
    lines = log.splitlines()
    traceback_start: int | None = None
    for index, line in enumerate(lines):
        if "Traceback (most recent call last):" in line:
            traceback_start = index
            continue
        if not ERROR.search(line):
            continue
        match = PUBLIC_LOCATION.search(line)
        if match:
            name, clang_line, msvc_line = match.groups()
            line_number = clang_line or msvc_line
        else:
            cmake_match = CMAKE_ERROR_LOCATION.search(line)
            if cmake_match:
                name, line_number = cmake_match.groups()
                locations[f"{name}:{line_number}"] += 1
                continue
            # Python AssertionError/ValueError lines do not repeat their
            # source path. Associate the failure with the innermost frame
            # in the active traceback, but publish only a whitelisted
            # repository basename and line number.
            name = line_number = None
            if traceback_start is not None:
                for frame in reversed(lines[traceback_start + 1:index]):
                    frame_match = PUBLIC_TRACEBACK_FRAME.search(frame)
                    if frame_match:
                        name, line_number = frame_match.groups()
                        break
                traceback_start = None
            if not name:
                continue
        if PRIVATE.search(name) or SECRET.search(name):
            continue
        locations[f"{name}:{line_number}"] += 1
    return ["public_error_location=" + name + f" count={n}"
            for name, n in locations.most_common(cap)]



PUBLIC_COMPILER_DIAGNOSTICS = (
    (r"(?i)C4530|exception.*(?:disabled|unwind)|unwind semantics|cannot use.*(?:throw|try|catch).*exceptions", "exceptions_not_enabled"),
    (r"(?i)no member named|no type named|no template named|unknown type name", "compiler_type_or_member_lookup"),
    (r"(?i)use of undeclared identifier|undeclared identifier|was not declared in this scope", "compiler_undeclared_identifier"),
    (r"(?i)no matching function|no viable conversion|candidate function", "compiler_overload_or_conversion"),
    (r"(?i)no such file or directory|cannot open (?:include )?file|file not found|C1083", "compiler_input_missing"),
    (r"(?i)expected|extraneous|unterminated", "compiler_syntax_error"),
    (r"(?i)deleted function|attempting to reference a deleted", "compiler_deleted_operation"),
    (r"(?i)invalid operands to binary expression|no viable overloaded", "compiler_operator_overload"),
    (r"(?i)undefined reference|unresolved external symbol|undefined symbol", "linker_unresolved_symbol"),
    (r"(?i)duplicate symbol|multiple definition", "linker_duplicate_symbol"),
    (r"(?i)cannot open output file|permission denied", "linker_output_file"),
)


def safe_public_compiler_context(log: str, cap: int = 16) -> list[str]:
    """Classify compiler errors at checked-in public source locations without echoing code or paths."""
    findings = Counter()
    for line in log.splitlines():
        if not ERROR.search(line):
            continue
        location = PUBLIC_LOCATION.search(line)
        if not location:
            continue
        name, clang_line, msvc_line = location.groups()
        if PRIVATE.search(name) or SECRET.search(name):
            continue
        message = re.search(r"(?i)\b(?:fatal )?error(?: C\d{4})?:\s*(.*)$", line)
        if not message:
            continue
        body = message.group(1)
        category = next(
            (label for pattern, label in PUBLIC_COMPILER_DIAGNOSTICS
             if re.search(pattern, body)),
            None,
        )
        if category:
            line_number = clang_line or msvc_line
            findings[f"{name}:{line_number}:{category}"] += 1
    return [
        "safe_public_compile_error=" + item + f" count={count}"
        for item, count in findings.most_common(cap)
    ]

CPU_REJECT = re.compile(
    r"^\[HULK/CPU-REJECT\] ([A-Za-z0-9_./-]{1,240}) ([-A-Za-z0-9_./+:=]+)$"
)


def cpu_baseline_rejections(log: str, cap: int = 16) -> list[str]:
    findings = Counter()
    for line in log.splitlines():
        match = CPU_REJECT.fullmatch(line.strip())
        if not match:
            continue
        source, flag = match.groups()
        if source.startswith("/") or ".." in source.split("/"):
            source = "source-path-unavailable"
        findings[f"{source} {flag}"] += 1
    return ["cpu_baseline_reject=" + item + f" count={count}"
            for item, count in findings.most_common(cap)]


PS_COMMAND_FAILURE = re.compile(
    r"(?i)Command failed with exit code (\d+): (cmake|python|ctest|ninja)(?:\.exe)?"
)
PIXEL_TEST_COUNT = re.compile(
    r"(?i)Expected one linked production Vulkan pixel test, found (\d+)"
)

# Direct Diligent replay output is deliberately parsed through a strict
# allowlist. The private build log may contain arbitrary compiler output,
# command lines and runner paths; only two public source basenames, an 8-digit
# process return code, byte count, and known diagnostic classes are exposed.
REPLAY_SOURCE = r"(ColorConversion\.cpp|DynamicAtlasManager\.cpp)"
DILIGENT_REPLAY_RESULT = re.compile(
    r"(?i)^\[HULK/DILIGENT-REPLAY\] source=" + REPLAY_SOURCE +
    r" return_code=(0x[0-9a-f]{8}) output_bytes=(\d{1,12})$"
)
DILIGENT_REPLAY_NO_TEXT = re.compile(
    r"(?i)^\[HULK/DILIGENT-REPLAY\] source=" + REPLAY_SOURCE +
    r" failure_without_compiler_text=true$"
)
DILIGENT_REPLAY_PROCESS_ERROR = re.compile(
    r"(?i)^\[HULK/DILIGENT-REPLAY\] source=" + REPLAY_SOURCE +
    r" process_start_error=(OSError|PermissionError|FileNotFoundError|ValueError|TypeError|SubprocessError)$"
)
DILIGENT_REPLAY_DIRECTORY_ERROR = re.compile(
    r"(?i)^\[HULK/DILIGENT-REPLAY\] source=" + REPLAY_SOURCE +
    r" result=compile_directory_missing$"
)
DILIGENT_REPLAY_COMPILER_ERROR = re.compile(
    r"(?i)^\[HULK/DILIGENT-REPLAY\] compiler_error=" + REPLAY_SOURCE +
    r":line=(\d{1,6}|\?):(.+)$"
)

FAILED_OBJECT = re.compile(
    r"(?i)^FAILED:\s+.*(?:ColorConversion|DynamicAtlasManager)\.cpp\.(?:obj|o)\s*$"
)
COMPILER_NAME = re.compile(r"(?i)(?<![A-Za-z0-9_-])(clang-cl|sccache|cl)(?:\.exe)?(?![A-Za-z0-9_.-])")
STD_FLAG = re.compile(r"(?i)(?:/std:|[-/]std=)(c\+\+|gnu\+\+)?(17|20|23|latest)")
INCLUDE_SWITCH = re.compile(r'(?i)(?:^|\s)(?:/I|-I)(?:"[^"]+"|\S+)')
SAFE_FLAGS = (
    (r"(?i)(?:^|\s)/GL(?:\s|$)", "msvc_ltcg"),
    (r"(?i)(?:^|\s)/MP(?:\s|$)", "msvc_mp"),
    (r"(?i)(?:^|\s)/WX(?:\s|$)", "warnings_as_errors"),
    (r"(?i)(?:^|\s)-Werror(?:\s|$)", "warnings_as_errors"),
    (r"(?i)(?:^|\s)-fno-exceptions(?:\s|$)", "exceptions_disabled"),
    (r"(?i)(?:^|\s)-fno-rtti(?:\s|$)", "rtti_disabled"),
    (r"(?i)(?:^|\s)/GR-(?:\s|$)", "rtti_disabled"),
    (r"(?i)(?:^|\s)/EH(?:s|a)[cr-]?(?:\s|$)", "msvc_eh_mode"),
    (r"(?i)(?:^|\s)-march=[^\s]+", "march_set"),
    (r"(?i)(?:^|\s)-mno-avx2(?:\s|$)", "avx2_disabled"),
    (r"(?i)(?:^|\s)-mavx2(?:\s|$)", "avx2_enabled"),
    (r"(?i)(?:^|\s)/arch:AVX2(?:\s|$)", "avx2_enabled"),
    (r"(?i)(?:^|\s)/O[0-2sdtxy](?:\s|$)", "msvc_optimization"),
    (r"(?i)(?:^|\s)-O[0-3sz](?:\s|$)", "clang_optimization"),
)
DIAGNOSTIC_PATTERNS = (
    (r"(?i)internal compiler error|clang frontend command failed", "compiler_internal_failure"),
    (r"(?i)out of memory|not enough memory|memory allocation failed", "compiler_out_of_memory"),
    (r"(?i)CreateProcess failed|failed to launch|cannot execute", "compiler_process_launch_failure"),
    (r"(?i)unknown argument|unsupported option|invalid argument", "compiler_option_rejected"),
    (r"(?i)no such file or directory|cannot open (?:include )?file|file not found", "compiler_input_missing"),
    (r"(?i)access is denied|permission denied|sharing violation", "compiler_file_access_denied"),
    (r"(?i)error C\d{4}|fatal error C\d{4}", "msvc_frontend_error"),
    (r"(?i)(?:fatal )?error:.*(?:no member named|no type named|no template named|unknown type name)", "compiler_type_or_member_lookup"),
    (r"(?i)(?:fatal )?error:.*(?:use of undeclared identifier|undeclared identifier|was not declared in this scope)", "compiler_undeclared_identifier"),
    (r"(?i)(?:fatal )?error:.*(?:no matching function|no viable conversion|candidate function)", "compiler_overload_or_conversion"),
    (r"(?i)(?:fatal )?error:.*(?:expected|extraneous|unterminated)", "compiler_syntax_error"),
    (r"(?i)(?:fatal )?error:.*(?:requires|concept|consteval|constexpr|C\+\+17|C\+\+20|C\+\+23)", "compiler_language_feature_or_standard"),
    (r"(?i)warning.*treated as error|(?:^|\s)(?:/WX|-Werror)(?:\s|$)", "warnings_as_errors"),
    (r"(?i)(?:fatal )?error:", "compiler_frontend_error"),
)

# Direct replay strips the leading "error:" token before logging the
# diagnostic. Keep this classifier equivalent but match the message body.
REPLAY_DIAGNOSTIC_PATTERNS = (
    (r"(?i)internal compiler error|clang frontend command failed", "compiler_internal_failure"),
    (r"(?i)out of memory|not enough memory|memory allocation failed", "compiler_out_of_memory"),
    (r"(?i)CreateProcess failed|failed to launch|cannot execute", "compiler_process_launch_failure"),
    (r"(?i)unknown argument|unsupported option|invalid argument", "compiler_option_rejected"),
    (r"(?i)no such file or directory|cannot open (?:include )?file|file not found", "compiler_input_missing"),
    (r"(?i)access is denied|permission denied|sharing violation", "compiler_file_access_denied"),
    (r"(?i)no member named|no type named|no template named|unknown type name", "compiler_type_or_member_lookup"),
    (r"(?i)use of undeclared identifier|undeclared identifier|was not declared in this scope", "compiler_undeclared_identifier"),
    (r"(?i)no matching function|no viable conversion|candidate function", "compiler_overload_or_conversion"),
    (r"(?i)expected|extraneous|unterminated", "compiler_syntax_error"),
    (r"(?i)requires|concept|consteval|constexpr|C\+\+17|C\+\+20|C\+\+23", "compiler_language_feature_or_standard"),
    (r"(?i)warning.*treated as error|(?:^|\s)(?:/WX|-Werror)(?:\s|$)", "warnings_as_errors"),
    (r"(?i).+", "compiler_frontend_error"),
)

def safe_compiler_error_messages(diagnostic_text: str, source: str, cap: int = 2) -> list[str]:
    """Return only compiler error messages from the two public, pinned DiligentCore sources."""
    findings = []
    for line in diagnostic_text.splitlines():
        if len(findings) >= cap:
            break
        match = re.search(r"(?i)(?:fatal )?error(?: C\d{4})?:\s*(.*)$", line)
        if not match:
            continue
        location = re.search(
            re.escape(source) + r"(?:\((\d+)(?:,\d+)?\)|:(\d+)(?::\d+)?):",
            line,
            re.IGNORECASE,
        )
        line_number = (location.group(1) or location.group(2)) if location else "?"
        message = match.group(1)
        message = re.sub(r"(?i)(?:[A-Z]:)?[\\/][^\s,:;]+", "<path>", message)
        message = re.sub(r"(?i)\b0x[0-9a-f]{8,}\b", "<hex>", message)
        message = re.sub(r"\s+", " ", message).strip()
        message = re.sub(r"[^\x20-\x7E]", "?", message)[:180]
        if message:
            findings.append(f"failed_object_error={source}:line={line_number}:{message}")
    return findings


def failed_compile_context(log: str, cap: int = 8) -> list[str]:
    """Expose compile settings and classified diagnostics for the two pinned dependency failures."""
    lines = log.splitlines()
    findings = []
    for index, line in enumerate(lines):
        if not FAILED_OBJECT.search(line.strip()):
            continue
        source = "ColorConversion.cpp" if "ColorConversion" in line else "DynamicAtlasManager.cpp"
        command = lines[index + 1] if index + 1 < len(lines) else ""
        compiler_matches = COMPILER_NAME.findall(command)
        compiler = compiler_matches[-1].lower().removesuffix(".exe") if compiler_matches else "unidentified"
        std_match = STD_FLAG.search(command)
        standard = std_match.group(2) if std_match else "compiler_default"
        include_count = len(INCLUDE_SWITCH.findall(command))
        flags = [name for pattern, name in SAFE_FLAGS if re.search(pattern, command)]
        findings.append(
            f"failed_object={source} compiler={compiler} cxx_standard={standard} "
            f"include_switches={include_count} command_chars={len(command)} "
            f"response_file={'yes' if re.search(r'(?i)(?:^|\s)@[^ ]+', command) else 'no'} "
            f"flags={','.join(flags) if flags else 'none'}"
        )
        end = min(len(lines), index + 160)
        for stop in range(index + 2, min(len(lines), index + 160)):
            if FAILED_OBJECT.search(lines[stop].strip()):
                end = stop
                break
            if re.search(r"(?im)^ninja: build stopped", lines[stop]):
                end = stop
                break
        diagnostic_text = "\n".join(lines[index + 2:end])
        categories = [name for pattern, name in DIAGNOSTIC_PATTERNS
                      if re.search(pattern, diagnostic_text)]
        if categories:
            findings.append(
                f"failed_object_diagnostic={source}:{','.join(dict.fromkeys(categories))}"
            )
        else:
            findings.append(f"failed_object_diagnostic={source}:compiler_diagnostic_not_emitted")
        findings.extend(safe_compiler_error_messages(diagnostic_text, source, cap=2))
    return ["safe_compile_context=" + item for item in findings[:cap]]

def diligent_replay_report(log: str, cap: int = 12) -> list[str]:
    """Expose only the replayed source, compiler exit code and safe error classes."""
    findings = []
    for line in log.splitlines():
        result = DILIGENT_REPLAY_RESULT.fullmatch(line.strip())
        if result:
            source, return_code, output_bytes = result.groups()
            findings.append(
                f"diligent_replay={source} return_code={return_code.upper()} "
                f"output_bytes={int(output_bytes)}"
            )
            continue

        no_text = DILIGENT_REPLAY_NO_TEXT.fullmatch(line.strip())
        if no_text:
            findings.append(f"diligent_replay_no_compiler_text={no_text.group(1)}")
            continue

        process_error = DILIGENT_REPLAY_PROCESS_ERROR.fullmatch(line.strip())
        if process_error:
            source, error_type = process_error.groups()
            findings.append(f"diligent_replay_process_start={source}:{error_type}")
            continue

        directory_error = DILIGENT_REPLAY_DIRECTORY_ERROR.fullmatch(line.strip())
        if directory_error:
            findings.append(f"diligent_replay_directory_missing={directory_error.group(1)}")
            continue

        compiler_error = DILIGENT_REPLAY_COMPILER_ERROR.fullmatch(line.strip())
        if compiler_error:
            source, line_number, message = compiler_error.groups()
            categories = [
                name for pattern, name in REPLAY_DIAGNOSTIC_PATTERNS
                if re.search(pattern, message)
            ]
            category = ",".join(dict.fromkeys(categories)) if categories else "compiler_frontend_error"
            findings.append(
                f"diligent_replay_error={source}:line={line_number}:{category}"
            )

    if not findings:
        return ["diligent_replay=not-reached-or-no-allowlisted-output"]
    return ["safe_diligent_replay=" + item for item in list(dict.fromkeys(findings))[:cap]]


HAVOK_IMAGE_FAILURE = re.compile(
    r"^\[HULK/HAVOK-IMAGE-(ASSERT|EXCEPTION)\]\s+case=(owned-pc|owned-xbox|unknown-signature|rejected-input)(?:\s+line=(\d{1,4}))?\s*$"
)


CTEST_MARKER = re.compile(
    r"^\[HULK/(CTEST|XEX-CTEST)-FAIL\]\s+failed-test=([A-Za-z0-9_]+|unavailable|unclassified)\s*$"
)
NATIVE_CTEST_NAMES = {
    "eor_native_havok_heap_test",
    "eor_native_havok_backend_test",
    "eor_native_havok_packfile_image_test",
    "eor_native_havok_scheduler_test",
    "eor_native_havok_fixed_provider_test",
}


def havok_image_failure_report(log: str, cap: int = 4) -> list[str]:
    """Expose only fixed test-case identities and assertion line numbers."""
    findings = []
    for line in log.splitlines():
        match = HAVOK_IMAGE_FAILURE.fullmatch(line.strip())
        if not match:
            continue
        kind, case, line_number = match.groups()
        if kind == "ASSERT" and line_number:
            findings.append(f"havok_image_failure={case}:assert-line-{line_number}")
        else:
            findings.append(f"havok_image_failure={case}:exception")
    if not findings:
        return ["havok_image_failure=not-emitted"]
    return list(dict.fromkeys(findings))[:cap]


def ctest_failure_report(log: str, cap: int = 8) -> list[str]:
    """Publish only known CTest names emitted by the private build wrapper."""
    findings = []
    for line in log.splitlines():
        match = CTEST_MARKER.fullmatch(line.strip())
        if not match:
            continue
        family, name = match.groups()
        if name in ("unavailable", "unclassified"):
            findings.append(f"ctest_failed_test={family.lower()}-{name}")
        elif family == "CTEST" and name in NATIVE_CTEST_NAMES:
            findings.append("ctest_failed_test=" + name)
        elif family == "XEX-CTEST" and re.fullmatch(r"hulk_xex_[A-Za-z0-9_]+", name):
            findings.append("ctest_failed_test=" + name)
        else:
            # Never echo unrecognized/private names from a CTest failure log.
            continue
    if not findings and re.search(
        r"(?i)Command failed with exit code [1-9]\d*: ctest(?:\.exe)?", log
    ):
        findings.append("ctest_failed_test=identity-not-emitted")
    if not findings:
        return ["ctest_failed_test=not-reached-or-not-failed"]
    return list(dict.fromkeys(findings))[:cap]


def safe_runtime_failures(log: str, cap: int = 8) -> list[str]:
    """Report only allowlisted build-stage failures; never expose private text."""
    findings = []
    for code, tool in PS_COMMAND_FAILURE.findall(log):
        findings.append(f"build_command_failure={tool.lower()} exit={code}")
    for count in PIXEL_TEST_COUNT.findall(log):
        findings.append(f"vulkan_pixel_test_executable_count={count}")
    if re.search(r"(?i)Unified direct runtime did not link incredible_hulk\.exe", log):
        findings.append("nativepc_executable_missing")
    if re.search(r"(?i)Direct XEXRecomp configure did not emit compile_commands\.json", log):
        findings.append("compile_commands_missing")
    if re.search(r"(?i)Expected one original target graph regression executable", log):
        findings.append("target_graph_test_executable_count_mismatch")
    if re.search(r"(?i)hulk_original_target_graph_test.*(?:assertion|failed|exception|abnormal)", log):
        findings.append("target_graph_regression_failed")
    if re.search(r"(?im)^ninja: build stopped: subcommand failed", log):
        findings.append("ninja_subcommand_failed")
    # These are fixed source-controlled build target names, not arbitrary
    # filenames or compiler arguments from the private log.
    for target in ("hulk_cloud_vulkan_pixel_test", "hulk_original_target_graph_test",
                   "hulk_xex_abi_tests", "hulk_xex_scan", "xex_recomp",
                   "recompile_incredible_hulk", "incredible_hulk"):
        if re.search(r"(?i)--target\s+" + re.escape(target) + r"(?:\s|$)", log):
            findings.append("attempted_target=" + target)
    return ["safe_build_detail=" + item for item in list(dict.fromkeys(findings))[:cap]]



PRIVATE_DIAGNOSTIC_CLASSES = (
    (r"(?i)internal compiler error|clang frontend command failed", "compiler_internal_failure"),
    (r"(?i)out of memory|not enough memory|memory allocation failed", "compiler_out_of_memory"),
    (r"(?i)CreateProcess failed|failed to launch|cannot execute", "compiler_process_launch_failure"),
    (r"(?i)unknown argument|unsupported option|invalid argument", "compiler_option_rejected"),
    (r"(?i)no such file or directory|cannot open (?:include )?file|file not found|C1083", "compiler_input_missing"),
    (r"(?i)access is denied|permission denied|sharing violation", "compiler_file_access_denied"),
    (r"(?i)no member named|no type named|no template named|unknown type name", "compiler_type_or_member_lookup"),
    (r"(?i)use of undeclared identifier|undeclared identifier|was not declared in this scope", "compiler_undeclared_identifier"),
    (r"(?i)no matching function|no viable conversion|candidate function", "compiler_overload_or_conversion"),
    (r"(?i)expected|extraneous|unterminated", "compiler_syntax_error"),
    (r"(?i)deleted function|attempting to reference a deleted", "compiler_deleted_operation"),
    (r"(?i)invalid operands|no viable overloaded", "compiler_operator_overload"),
    (r"(?i)unresolved external symbol|undefined reference|undefined symbol", "linker_unresolved_symbol"),
    (r"(?i)duplicate symbol|multiple definition", "linker_duplicate_symbol"),
    (r"(?i)cannot open output file", "linker_output_file"),
    (r"(?i)requires|concept|consteval|constexpr|C\\+\\+17|C\\+\\+20|C\\+\\+23", "compiler_language_feature_or_standard"),
)

CMAKE_OBJECT = re.compile(
    r"(?i)CMakeFiles[\\/](?P<target>[A-Za-z0-9_.+-]+)\.dir[\\/]"
    r"(?P<source>[^\s\"'<>|]*?\.(?:cpp|cc|cxx|c)\.(?:obj|o))"
)
LIBRARY_OBJECT = re.compile(
    r"(?i)(?P<library>[A-Za-z0-9_.+-]+)\.lib\((?P<object>[^()\s]+\.obj)\)"
)
DUPLICATE_LINK_LINE = re.compile(
    r"(?i)\b(?:error\s+LNK2005|duplicate symbol|multiple definition of)\b"
)
UNRESOLVED_LINK_LINE = re.compile(
    r"(?i)(?:\berror\s+LNK(?:2001|2019)\b|\bundefined reference to\s*['\x60]|\bundefined symbol\s*:)"
)


def _safe_link_object(raw: str) -> str:
    """Return only a CMake target and source-relative object path, never a runner path."""
    match = CMAKE_OBJECT.search(raw)
    if match:
        target = match.group("target")
        source = match.group("source").replace("\\", "/")
        while source.startswith("../") or source.startswith("__/"):
            source = source[3:]
        if "generated/" in source.lower() or re.search(
            r"(?i)(?:ppc_recomp|default\.xex|\.xexp(?:$|[.)])|sub_[0-9a-f]{8})", source
        ):
            source = "<generated-object>"
        else:
            source_parts = [part for part in source.split("/") if part not in ("", ".", "..", "__")]
            source = "/".join(source_parts)
            if not source or not re.search(r"(?i)\.(?:cpp|cc|cxx|c)\.(?:obj|o)$", source):
                source = "<source-unavailable>"
        return f"{target}:{source}"

    library = LIBRARY_OBJECT.search(raw)
    if library:
        object_name = library.group("object")
        if PRIVATE.search(object_name) or re.search(
            r"(?i)(?:generated|ppc_recomp|default\.xex|\.xexp(?:$|[.)])|sub_[0-9a-f]{8})", object_name
        ):
            object_name = "<generated-object>"
        return f"{library.group('library')}.lib({object_name})"

    # A basename is still useful when the linker omits CMake's object path.
    candidates = re.findall(r"(?i)([A-Za-z0-9_.+-]+\.(?:cpp|cc|cxx|c)\.(?:obj|o))", raw)
    if candidates:
        name = candidates[-1]
        if PRIVATE.search(name) or re.search(
            r"(?i)(?:generated|ppc_recomp|default\.xex|\.xexp(?:$|[.)])|sub_[0-9a-f]{8})", name
        ):
            return "object:<generated-object>"
        return "object:" + name
    return "object:<unavailable>"


def _safe_link_symbol(raw: str) -> str:
    """Keep ordinary public C++ symbol spelling; redact generated/guest identities."""
    quoted = re.search(r'"([^"]{1,240})"', raw)
    candidate = quoted.group(1) if quoted else raw.strip()
    candidate = re.sub(r"\s+", " ", candidate).strip()
    if (not candidate or len(candidate) > 180 or PRIVATE.search(candidate)
            or re.search(r"(?i)(?:default\.xex|\.xexp\b|password|secret|token)", candidate)
            or re.search(r"(?i)(?:sub_[0-9a-f]{8}|0x[0-9a-f]{6,}|ppc_recomp|guest[_:])", candidate)
            or "/" in candidate or "\\" in candidate
            or not re.fullmatch(r"[A-Za-z0-9_:~<>,*&()\[\] .?=+\-]+", candidate)):
        return "<private/generated-symbol>"
    return candidate


def duplicate_linker_detail_report(log: str, cap: int = 24) -> list[str]:
    """Expose exact duplicate public object ownership without private paths or guest symbols."""
    lines = log.splitlines()
    findings: list[str] = []
    duplicate_count = 0
    for index, line in enumerate(lines):
        if not DUPLICATE_LINK_LINE.search(line):
            continue
        duplicate_count += 1
        code_match = re.search(r"(?i)\b(LNK2005|duplicate symbol|multiple definition of)\b", line)
        code = code_match.group(1).upper() if code_match else "duplicate-symbol"
        symbol_match = re.search(
            r"(?i)error\s+LNK2005\s*:\s*(.*?)\s+already defined in\b", line
        )
        if not symbol_match:
            symbol_match = re.search(r"(?i)duplicate symbol\s*:\s*(.+)$", line)
        if not symbol_match:
            symbol_match = re.search(r"(?i)multiple definition of\s+(.+?)(?:\s*\(|$)", line)
        symbol = _safe_link_symbol(symbol_match.group(1)) if symbol_match else "<symbol-unavailable>"

        block = [line]
        for following in lines[index + 1:min(len(lines), index + 10)]:
            if DUPLICATE_LINK_LINE.search(following):
                break
            if re.search(r"(?i)\b(?:error\s+LNK\d{4}|ninja: build stopped)\b", following):
                break
            block.append(following)

        objects: list[str] = []
        for entry in block:
            for match in CMAKE_OBJECT.finditer(entry):
                obj = _safe_link_object(match.group(0))
                if obj not in objects:
                    objects.append(obj)
            for match in LIBRARY_OBJECT.finditer(entry):
                obj = _safe_link_object(match.group(0))
                if obj not in objects:
                    objects.append(obj)
            if not CMAKE_OBJECT.search(entry) and not LIBRARY_OBJECT.search(entry):
                for obj_match in re.finditer(
                    r"(?i)([A-Za-z0-9_.+-]+\.(?:cpp|cc|cxx|c)\.(?:obj|o))", entry
                ):
                    obj = _safe_link_object(obj_match.group(1))
                    if obj not in objects:
                        objects.append(obj)
        object_text = ",".join(objects[:4]) if objects else "<object-unavailable>"
        findings.append(f"linker_duplicate={code} symbol={symbol} objects={object_text}")
        if len(findings) >= cap:
            break

    if duplicate_count == 0:
        return ["linker_duplicate_details=none-identified"]
    return [f"linker_duplicate_records={duplicate_count}"] + findings


def unresolved_linker_detail_report(log: str, cap: int = 24) -> list[str]:
    """Expose safe unresolved symbols and their object owners, not runner paths or guest addresses."""
    lines = log.splitlines()
    findings: list[str] = []
    unresolved_count = 0
    for index, line in enumerate(lines):
        if not UNRESOLVED_LINK_LINE.search(line):
            continue
        unresolved_count += 1
        code_match = re.search(r"(?i)\b(LNK2001|LNK2019)\b", line)
        code = code_match.group(1).upper() if code_match else "undefined-symbol"
        symbol_match = re.search(
            r"(?i)unresolved external symbol\s+(.*?)(?:\s+referenced in function\b|$)", line
        )
        if not symbol_match:
            symbol_match = re.search(r"(?i)undefined reference to\s*['\x60](.+?)['\x60]", line)
        if not symbol_match:
            symbol_match = re.search(r"(?i)undefined symbol\s*:\s*(.+)$", line)
        symbol = _safe_link_symbol(symbol_match.group(1)) if symbol_match else "<symbol-unavailable>"
        owners: list[str] = []
        # MSVC puts the requesting object on the diagnostic line; lld/LLVM
        # generally put it in one or more following "referenced by" records.
        for entry in lines[index:index + 10]:
            for match in CMAKE_OBJECT.finditer(entry):
                owner = _safe_link_object(match.group(0))
                if owner not in owners:
                    owners.append(owner)
            for match in LIBRARY_OBJECT.finditer(entry):
                owner = _safe_link_object(match.group(0))
                if owner not in owners:
                    owners.append(owner)
            if not CMAKE_OBJECT.search(entry) and not LIBRARY_OBJECT.search(entry):
                for obj_match in re.finditer(
                    r"(?i)([A-Za-z0-9_.+-]+\.(?:cpp|cc|cxx|c)\.(?:obj|o))", entry
                ):
                    owner = _safe_link_object(obj_match.group(1))
                    if owner not in owners:
                        owners.append(owner)
        owner_text = ",".join(owners[:4]) if owners else "<object-unavailable>"
        findings.append(f"linker_unresolved={code} symbol={symbol} owners={owner_text}")
        if len(findings) >= cap:
            break
    if unresolved_count == 0:
        return ["linker_unresolved_details=none-identified"]
    return [f"linker_unresolved_records={unresolved_count}"] + findings


def private_diagnostic_class_report(log: str, cap: int = 16) -> list[str]:
    """Classify private/generated compiler diagnostics without exposing guest paths or text."""
    findings = Counter()
    for line in log.splitlines():
        if not ERROR.search(line):
            continue
        codes = MSVC.findall(line)
        code = codes[-1].upper() if codes else None
        body_match = re.search(r"(?i)\b(?:fatal )?error(?: C\d{4}| LNK\d{4})?:\s*(.*)$", line)
        body = body_match.group(1) if body_match else line
        category = next((name for pattern, name in PRIVATE_DIAGNOSTIC_CLASSES
                         if re.search(pattern, body)), None)
        if code:
            findings["compiler_code_" + code] += 1
        if category:
            findings[category] += 1
        elif not code:
            findings["unclassified_compiler_diagnostic"] += 1
    if not findings:
        return ["private_diagnostic_classes=none-identified"]
    return ["private_diagnostic_class=" + name + f" count={count}"
            for name, count in findings.most_common(cap)]

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    # Large build logs are fine; output is capped. Not a log redistributor.
    log = args.log.read_text(encoding="utf-8-sig", errors="replace")
    for item in (summarize(log) + stage_report(log) + hint_report(log) +
                 safe_runtime_failures(log) + ctest_failure_report(log) + havok_image_failure_report(log) + diligent_replay_report(log) + failed_compile_context(log) +
                 safe_public_compiler_context(log) + private_diagnostic_class_report(log) + cpu_baseline_rejections(log) +
                 failed_source_tests(log) + public_error_locations(log) +
                 duplicate_linker_detail_report(log) + unresolved_linker_detail_report(log)):
        print("[HULK/PRIVATE-COMPILER/REDACTED]", item)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
