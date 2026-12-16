HULK NATIVEPC — INTEGRATED WINDOWS X64 RUNTIME CANDIDATE
==================================================================

PACKAGE CONTENTS
----------------
The package contains the single Windows x64 executable, the matching TOML
configuration, the runtime dependencies required by the linked PE imports,
license notices, and the authenticated EoR source banks in eor_offline/.

It does NOT contain the original Xbox DATA/ARC/IND game-data tree,
default.xex, XEX/XBE loaders, ISO/XISO images, Xenia, Xenos GPU plug-ins,
generated C++ sources, compiler tools, or the private build workspace.

BUILD-TIME INPUT BOUNDARY
-------------------------
The integrated guest recompiler still consumes the authenticated USA
default.xex privately as a build-time PPC translation input and embeds the
normalized guest image in the PE resource. It is embedded in the resulting single EXE; it is not copied into the release
ZIP or opened as a loose file at launch.

This is not yet a hand-written native replacement of all original EoR
gameplay logic. The executable still contains translated PPC guest code and
host implementations of guest kernel/XAM/XDK contracts. It must not be
described as a completed pure-native EoR rewrite.

RUNTIME DATA BOUNDARY
---------------------
The runtime ZIP does not bundle the original Xbox DATA/ARC/IND tree. The
current game-data locator still expects a separately installed, matching
USA resource root. The converted PC-format asset provider is not yet proven
to replace every live EoR archive lookup, so this remains a compact runtime
candidate, not a certified self-contained retail installation.

The executable has no launch-time dependency on a separate default.xex file.
This candidate does not certify full gameplay, visual parity, Havok behavior,
audio event coverage, save compatibility, or sustained frame-rate stability.
