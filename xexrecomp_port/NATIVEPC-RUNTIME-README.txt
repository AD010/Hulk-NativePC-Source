HULK NATIVEPC — PREBUILT WINDOWS STANDALONE CANDIDATE
=======================================================

EXECUTABLES
-----------
Hulk.exe is the Windows host.
Hulk.dll is the game-code module generated and compiled by the pinned CI toolchain
from the authenticated original USA default.xex. The two files are a matched pair.

This ZIP intentionally has no compiler/ directory and no first-launch code
generation. The runtime checks the USA executable identity and loads Hulk.dll.
It fails with an explicit message if the supplied XEX is wrong, the module is
missing, or an unsupported Title Update is present. It will not fall back to
a bundled compiler.

REQUIRED ORIGINAL GAME DATA
---------------------------
Use your own legally obtained USA release. Place default.xex and its matching
extracted USA game data under this package's assets folder. Do not substitute
a European executable or apply a European Title Update.

Required default.xex SHA-256:
346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0

START
-----
1. Extract the complete ZIP into a writable folder.
2. Put the original matching default.xex and game data in assets/.
3. Start Hulk.exe.
4. Keep logs/ if startup fails; include hulk.log and NATIVEPC-MANIFEST.json
   when reporting the failure.

PACKAGE CONTENTS
----------------
The ZIP contains Hulk.exe, its matched prebuilt Hulk.dll, only the runtime
DLLs needed by the host, license files and the manifest. The compiler,
recompiler, intermediate objects, generated C++ sources, private shader banks,
original XEX and copyrighted game archives are not included.

CURRENT TECHNICAL SCOPE
----------------------
This is a compiler-free direct-XEXRecomp standalone candidate using the pinned
TGP482 SDK and USA XDK 6534 profile. It does not load ReXGlue, NativeXRenderer,
or the legacy Xbox GPU runtime.

It is not yet the final retail game release:
- the direct XEX guest/HLE Draw path is not integrated with the production
  Edge of Reality Vulkan Draw/Resolve/Present path;
- this host still inherits the upstream SDK renderer/settings UI, including
  its ImGui layer, rather than the original EoR PC frontend and keyboard/mouse UI;
- remaining USA 6534 synchronization, tiling, query and gameplay semantics
  still need actual in-game verification;
- full EoR graphics parity, audio event playback, Havok behaviour, save
  migration, PC input/menu parity and stable gameplay performance are not
  certified by a successful compile or isolated GPU pixel tests.

The prebuilt game-code DLL targets the explicit x86-64-v3 CPU baseline
(AVX2), not the build runner's native CPU. A CPU without AVX2 cannot run this
candidate package.

The manifest records the source revision, authenticated USA XEX fingerprint,
CPU baseline and SHA-256 of every packaged file. Do not mix Hulk.exe and
Hulk.dll from different builds. Keep existing game data and saves separate.
