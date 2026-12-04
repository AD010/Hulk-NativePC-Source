"""Read the pinned original TEXSTREA 7z volumes when 7-Zip is absent.

Uses the system libarchive C API. Never extracts arbitrary archive paths.
"""
import ctypes as C
import ctypes.util
import hashlib
import os
from pathlib import Path
import shutil
import tempfile

EXPECTED_SIZE = 1330443104
EXPECTED_SHA = "4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229"


def extract_libarchive(first, second, dest):
    first, second, dest = map(Path, (first, second, dest))
    if (first.stat().st_size, second.stat().st_size) != (471859200, 252506863):
        raise ValueError("Original TEXSTREA volume sizes differ")
    soname = ctypes.util.find_library("archive")
    if not soname:
        raise RuntimeError("Neither local 7-Zip nor system libarchive is available")
    lib = C.CDLL(soname)
    P, I, S = C.c_void_p, C.c_int, C.c_char_p

    def bind(name, result, args):
        f = getattr(lib, name)
        f.restype, f.argtypes = result, args
        return f

    new = bind("archive_read_new", P, [])
    filters = bind("archive_read_support_filter_all", I, [P])
    formats = bind("archive_read_support_format_7zip", I, [P])
    open_file = bind("archive_read_open_filename", I, [P, S, C.c_size_t])
    next_header = bind("archive_read_next_header", I, [P, C.POINTER(P)])
    pathname = bind("archive_entry_pathname", S, [P])
    filetype = bind("archive_entry_filetype", C.c_uint, [P])
    entry_size = bind("archive_entry_size", C.c_longlong, [P])
    read_data = bind("archive_read_data", C.c_ssize_t, [P, P, C.c_size_t])
    error = bind("archive_error_string", S, [P])
    free = bind("archive_read_free", I, [P])
    output = dest / "TEXSTREA.ARC"
    if output.exists():
        raise ValueError("TEXSTREA output already exists")
    with tempfile.TemporaryDirectory(prefix=".texstreams-", dir=dest) as tmp:
        root = Path(tmp)
        joined = root / "source.7z"
        with joined.open("xb") as sink:
            for part in (first, second):
                with part.open("rb") as source:
                    shutil.copyfileobj(source, sink, 8 << 20)
        candidate = root / "TEXSTREA.ARC"
        reader = new()
        if not reader:
            raise RuntimeError("libarchive allocation failed")

        def check(status):
            if status != 0:
                detail = error(reader) or b"unknown error"
                raise RuntimeError("libarchive: " + detail.decode("utf-8", "replace"))

        try:
            check(filters(reader))
            check(formats(reader))
            check(open_file(reader, os.fsencode(joined), 1 << 20))
            entry = P()
            check(next_header(reader, C.byref(entry)))
            if (pathname(entry), filetype(entry), entry_size(entry)) != (b"TEXSTREA.ARC", 0o100000, EXPECTED_SIZE):
                raise ValueError("Unexpected TEXSTREA archive member")
            digest = hashlib.sha256()
            total = 0
            buffer = C.create_string_buffer(8 << 20)
            with candidate.open("xb") as sink:
                while True:
                    count = read_data(reader, buffer, len(buffer))
                    if count < 0:
                        check(count)
                    if count == 0:
                        break
                    total += count
                    if total > EXPECTED_SIZE:
                        raise ValueError("TEXSTREA exceeds original size")
                    block = memoryview(buffer).cast("B")[:count]
                    sink.write(block)
                    digest.update(block)
            if next_header(reader, C.byref(entry)) != 1:
                raise ValueError("Unexpected additional member or archive error")
            if total != EXPECTED_SIZE or digest.hexdigest() != EXPECTED_SHA:
                raise ValueError("Restored TEXSTREA SHA-256 mismatch")
        finally:
            free(reader)
        if output.exists():
            raise ValueError("TEXSTREA output already exists")
        candidate.rename(output)
    return output
