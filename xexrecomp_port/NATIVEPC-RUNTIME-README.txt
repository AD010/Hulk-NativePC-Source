HULK NATIVEPC — DIRECT XEXRECOMP WINDOWS RUNTIME
=================================================

This is the single direct-XEXRecomp NativePC runtime package. It does not
load ReXGlue, NativeXRenderer or the legacy Xbox GPU runtime.

REQUIRED ORIGINAL GAME DATA
---------------------------
Use your own legally obtained USA release. Place the original default.xex
and the matching extracted USA game data under this package's assets folder.
Do not substitute a European executable or apply a European title update.

Required default.xex SHA-256:
346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0

FIRST LAUNCH
------------
1. Extract the complete ZIP into a writable folder.
2. Put default.xex and the original matching game data in assets/.
3. Start HulkXexNative.exe.
4. The bundled first-launch compiler translates the authenticated game code
   locally. Keep compiler/ intact until compilation and first launch finish.
5. Keep logs/ if startup or compilation fails; include compile.log and the
   NATIVEPC-MANIFEST.json when reporting the failure.

PACKAGE CONTENTS
----------------
The ZIP contains the native Windows host, its runtime dependencies, the
pinned first-launch compiler and its required configuration. It intentionally
does not contain the copyrighted original XEX, game archives, generated game
code, or a prebuilt game DLL. The executable creates the generated game DLL
from the user's own XEX at first launch.

SCOPE
-----
This is the primary migrated Windows runtime path using the pinned
TGP482 XEXRecomp SDK and USA XDK 6534 profile. It is built without ReXGlue.

The four USA-specific Title Update behavior corrections are represented by
the existing instruction hooks. Their gameplay effects still require
in-game verification.

The current source does not yet certify complete EoR graphics parity,
all 6534 synchronization/tiling/query edge cases, original PC-style menu
and mouse/keyboard parity, full audio/save migration, or stable gameplay
performance. A successful compile or first-launch code generation alone
does not certify those systems. Do not overwrite another build or saves.
