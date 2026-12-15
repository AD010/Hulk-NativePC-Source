HULK NATIVEPC — STATIC USA XEXRECOMP WINDOWS RUNTIME CANDIDATE
==================================================================

This package contains one Windows executable with the USA XDK 6534 PPC
translation statically linked into it. There is no separate game-code DLL
and no first-launch compiler shipped in the package.

REQUIRED ORIGINAL GAME DATA
---------------------------
Use your own legally obtained USA release. Extract the matching USA game
data (the original game archives and loose data files) into assets/.
Do not place default.xex, an XEX loader, an ISO, or a European release there.

The USA executable identity, loaded-image metadata and PPC translation are
authenticated and built into HulkXexNative.exe. The retail runtime does not
search for, open, parse, or require a separate default.xex.

STARTUP
-------
1. Extract the complete ZIP into a writable folder.
2. Extract the matching USA game data into assets/.
3. Keep the supplied incredible_hulk.toml beside HulkXexNative.exe.
4. Start HulkXexNative.exe.
5. Keep logs/ if startup fails; include the logs and NATIVEPC-MANIFEST.json
   when reporting the failure.

PACKAGE CONTENTS
----------------
The ZIP contains the single host executable, its runtime dependencies,
upstream license notices and this README. It excludes clang, lld, xex_recomp,
generated source files, build/compiler trees, the copyrighted original XEX,
and private game archives. The translated USA guest code is already in the
executable; the original XEX and matching game data remain user supplied.

SCOPE AND LIMITATIONS
---------------------
This package is a single-executable Windows x64 static recompilation.
The PPC translation and a normalized, decoded USA guest memory image are
built into the executable at build time. It contains no default.xex, XEX/XBE
loader, first-launch compiler, generated-code DLL, Xenia, ReX runtime, ReXGlue,
Xenos GPU runtime, or Xbox image file. The original game archives in assets/
remain user-supplied data.

The host still implements the guest kernel/XAM/XDK contracts required by the
recompiled title. This is a static recompilation compatibility boundary, not
a complete hand-written rewrite of the original Edge of Reality engine.
The independent EoR Vulkan renderer and host own graphics/presentation; no
Xenos PM4/EDRAM renderer is shipped in this runtime.

This candidate is not yet certified for complete retail parity. XEX import
and kernel API coverage, original EoR frame graph parity, menus, saves,
interactive audio events, Havok timing, collision corrections, visual
fidelity and sustained gameplay performance remain acceptance gates.
A successful compile, a clean PE import audit, or an isolated Vulkan pixel
fixture alone is not proof of a glitch-free full-game port.

The four USA-specific Title Update behavior corrections remain represented
by the existing instruction hooks. Their gameplay effects still require
in-game verification. Do not overwrite another build or existing saves.
