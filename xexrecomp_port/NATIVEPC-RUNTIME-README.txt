HULK NATIVEPC — STATIC USA XEXRECOMP WINDOWS RUNTIME CANDIDATE
==================================================================

This package contains one Windows executable with the USA XDK 6534 PPC
translation statically linked into it. There is no separate game-code DLL
and no first-launch compiler shipped in the package.

REQUIRED ORIGINAL GAME DATA
---------------------------
Use your own legally obtained USA release. Place the original default.xex
and the matching extracted USA game data under this package's assets folder.
Do not substitute a European executable or apply a European title update.

Required default.xex SHA-256:
346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0

STARTUP
-------
1. Extract the complete ZIP into a writable folder.
2. Put default.xex and the original matching game data in assets/.
3. Start HulkXexNative.exe.
4. The executable verifies the supplied XEX fingerprint and binds the
   statically linked USA PPC tables before guest kernel startup.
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
This is a single-executable direct XEXRecomp candidate built from the pinned
TGP482 XEXRecomp SDK and authenticated USA XDK 6534 profile. Its static PPC
translation removes the first-launch DLL compiler and the separate guest
code DLL. It does not certify that every XEX import, kernel ABI, guest sync,
GPU writeback, render-target, tiled texture, query, or gameplay path works.

This candidate is not yet the final EoR NativePC port. The independent EoR
Vulkan renderer is not integrated into this XEXRecomp host, and the original
EoR frame graph, original PC menu/input parity, save migration, audio event
coverage, Havok frame independence, collision fixes and stable full-game
performance remain separate acceptance gates. A successful compile or
successful static table binding alone is not proof of playable parity.

The four USA-specific Title Update behavior corrections remain represented
by the existing instruction hooks. Their gameplay effects still require
in-game verification. Do not overwrite another build or existing saves.
