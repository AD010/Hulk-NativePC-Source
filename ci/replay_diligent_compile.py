#!/usr/bin/env python3
"""Replay the two pinned DiligentCore object commands without the sccache launcher.

This is a diagnostic fallback for the Windows clang-cl build. It uses the exact
compile database arguments and working directory, but starts clang-cl directly
and sequentially so launcher/process failures can be separated from compiler
diagnostics. Output is deliberately limited to safe error summaries.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import re
import subprocess
import sys
from pathlib import Path, PureWindowsPath
from typing import Any

TARGET_SOURCES = ("ColorConversion.cpp", "DynamicAtlasManager.cpp")
COMPILER_NAME = "clang-cl.exe"


def split_windows_command_line(command: str) -> list[str]:
    if os.name != "nt":
        raise OSError("Windows CommandLineToArgvW is required for this diagnostic.")
    argc = ctypes.c_int()
    shell32 = ctypes.WinDLL("shell32", use_last_error=True)
    parse = shell32.CommandLineToArgvW
    parse.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    parse.restype = ctypes.POINTER(ctypes.c_wchar_p)
    argv_ptr = parse(command, ctypes.byref(argc))
    if not argv_ptr:
        raise OSError(ctypes.get_last_error(), "CommandLineToArgvW failed")
    try:
        return [argv_ptr[index] for index in range(argc.value)]
    finally:
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        local_free = kernel32.LocalFree
        local_free.argtypes = [ctypes.c_void_p]
        local_free.restype = ctypes.c_void_p
        local_free(ctypes.cast(argv_ptr, ctypes.c_void_p))


def select_compile_entry(database: list[dict[str, Any]], source: str) -> dict[str, Any]:
    wanted = source.casefold()
    matches = [
        entry for entry in database
        if PureWindowsPath(str(entry.get("file", ""))).name.casefold() == wanted
        and "GraphicsAccessories" in str(entry.get("file", ""))
    ]
    if len(matches) != 1:
        raise ValueError(f"expected one pinned GraphicsAccessories entry for {source}, found {len(matches)}")
    return matches[0]


def compile_entry_argv(entry: dict[str, Any]) -> list[str]:
    if isinstance(entry.get("arguments"), list):
        argv = [str(value) for value in entry["arguments"]]
    else:
        command = entry.get("command")
        if not isinstance(command, str) or not command:
            raise ValueError("compile database entry has no command")
        argv = split_windows_command_line(command)
    if not argv:
        raise ValueError("compile database entry has an empty command")
    return argv


def compiler_argv(entry: dict[str, Any]) -> list[str]:
    argv = compile_entry_argv(entry)
    if "sccache" in PureWindowsPath(argv[0]).name.casefold():
        argv = argv[1:]
    if not argv or PureWindowsPath(argv[0]).name.casefold() != COMPILER_NAME:
        raise ValueError("compile database entry did not resolve to clang-cl after launcher removal")
    return argv


def audit_diligent_launchers(database: list[dict[str, Any]]) -> list[str]:
    findings: list[str] = []
    for source in TARGET_SOURCES:
        entry = select_compile_entry(database, source)
        argv = compile_entry_argv(entry)
        first = PureWindowsPath(argv[0]).name.casefold()
        if first in ("sccache.exe", "sccache"):
            if len(argv) > 1 and PureWindowsPath(argv[1]).name.casefold() == COMPILER_NAME:
                findings.append(f"source={source} launcher=sccache")
            else:
                findings.append(f"source={source} launcher=unknown-wrapper")
        elif first == COMPILER_NAME:
            print(f"[HULK/DILIGENT-LAUNCHER] source={source} launcher=none compiler=clang-cl")
        else:
            findings.append(f"source={source} compiler={first[:48]} unexpected")
    return findings


def format_return_code(code: int) -> str:
    return f"0x{code & 0xFFFFFFFF:08X}"


def safe_compiler_errors(output: str, source: str, cap: int = 4) -> list[str]:
    findings: list[str] = []
    error_re = re.compile(r"(?i)(?:fatal )?error(?:\s+C\d{4})?:\s*(.*)$")
    location_re = re.compile(
        re.escape(source) + r"(?:\((\d+)(?:,\d+)?\)|:(\d+)(?::\d+)?):",
        re.IGNORECASE,
    )
    for line in output.splitlines():
        if len(findings) >= cap:
            break
        match = error_re.search(line)
        if not match:
            continue
        location = location_re.search(line)
        line_number = (location.group(1) or location.group(2)) if location else "?"
        message = re.sub(r"(?i)(?:[A-Z]:)?[\\/][^\s,:;]+", "<path>", match.group(1))
        message = re.sub(r"(?i)\b0x[0-9a-f]{8,}\b", "<hex>", message)
        message = re.sub(r"[^\x20-\x7E]", "?", message)
        message = re.sub(r"\s+", " ", message).strip()[:180]
        if message:
            findings.append(f"compiler_error={source}:line={line_number}:{message}")
    return findings


def replay_source(database: list[dict[str, Any]], source: str) -> int:
    entry = select_compile_entry(database, source)
    argv = compiler_argv(entry)
    directory = str(entry.get("directory", ""))
    if not directory or not Path(directory).is_dir():
        print(f"[HULK/DILIGENT-REPLAY] source={source} result=compile_directory_missing")
        return 2
    print(f"[HULK/DILIGENT-REPLAY] source={source} compiler=clang-cl launcher=bypassed mode=serial")
    try:
        completed = subprocess.run(
            argv,
            cwd=directory,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            check=False,
        )
    except OSError as exc:
        print(f"[HULK/DILIGENT-REPLAY] source={source} process_start_error={type(exc).__name__}")
        return 2
    output = completed.stdout.decode("utf-8", errors="replace") if completed.stdout else ""
    print(
        f"[HULK/DILIGENT-REPLAY] source={source} return_code={format_return_code(completed.returncode)} "
        f"output_bytes={len(completed.stdout or b'')}"
    )
    for finding in safe_compiler_errors(output, source):
        print(f"[HULK/DILIGENT-REPLAY] {finding}")
    if completed.returncode != 0 and not safe_compiler_errors(output, source):
        print(f"[HULK/DILIGENT-REPLAY] source={source} failure_without_compiler_text=true")
    return completed.returncode


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("compile_database", type=Path)
    parser.add_argument("--audit-launcher-only", action="store_true")
    args = parser.parse_args()
    if os.name != "nt":
        print("[HULK/DILIGENT-REPLAY] Windows runner required.")
        return 2
    try:
        database = json.loads(args.compile_database.read_text(encoding="utf-8"))
        if not isinstance(database, list):
            raise ValueError("compile database root is not an array")
        if args.audit_launcher_only:
            findings = audit_diligent_launchers(database)
            for finding in findings:
                print(f"[HULK/DILIGENT-LAUNCHER] {finding}")
            if findings:
                return 1
            print("[HULK/DILIGENT-LAUNCHER] compile database verified: direct clang-cl for both Diligent objects")
            return 0
        results = [replay_source(database, source) for source in TARGET_SOURCES]
    except Exception as exc:
        print(f"[HULK/DILIGENT-REPLAY] diagnostic_failed={type(exc).__name__}:{str(exc)[:160]}")
        return 2
    return 0 if all(code == 0 for code in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
