THE INCREDIBLE HULK — USA XEXRECOMP / EoR VULKAN QA CANDIDATE
================================================================

This is an interim Windows x64 gameplay-test candidate, not the completed
NativePC remaster and not a zero-Xbox build.

Runtime architecture:
  Windows x64 host + TGP482 Xbox360XEXRecomp (USA PPC title code)
  + the existing NativePort EoR Vulkan host and direct EoR source bridge.

The executable contains the authenticated USA game image and still uses the
XEXRecomp guest CPU/kernel and Xbox XAM/XDK compatibility services. The
generated USA PPC translation units are statically linked into this
current incredible_hulk.exe build. This selected static-built-in layout does
not need a separate game-code DLL. The packager also supports the upstream
split-DLL layout: when that linkage is selected and the executable requires
incredible_hulk.dll, the DLL is included, PE-audited and SHA-256 recorded.
Runtime DLLs are not prohibited merely because they are DLLs; only unused or
unresolved dependencies should be excluded from a release.
It is not ReXGlue, but it is also not independent native Win64 game logic.

The QA ZIP does not contain a loose default.xex, ISO, original ARC/IND archives,
or copied game-data directory. The original USA game-data directory remains
user-owned and must be selected/located separately. The authenticated EoR
shader/material banks are under eor_offline/.

Run incredible_hulk.exe from its extracted folder. Keep all bundled DLLs beside
the executable. The Vulkan loader/driver is supplied by the installed GPU
driver. The first launch may compile translated game code; retain the logs if
startup fails. This package is intended for a manual launch/gameplay test.

Not yet certified:
- first authentic complete gameplay Present and visual correctness;
- complete Havok world/solver/worker/destruction integration;
- full animation, camera, UI/HUD and input parity;
- audio and save/reload end-to-end;
- stable long-session gameplay and full dependency/compatibility acceptance.

The QA manifest records the exact public source commit/tree and SHA-256 of
every shipped member. zero_xbox_compatible is explicitly false.
Do not present this candidate as the final NativePC product.
