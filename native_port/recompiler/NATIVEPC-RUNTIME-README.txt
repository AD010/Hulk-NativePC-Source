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

WINDOWS RUNTIME DEPENDENCY INVENTORY
------------------------------------
Only the following non-OS runtime DLL groups are packaged:

* dxcompiler.dll and dxil.dll: Microsoft's DXC compiler used by the Diligent
  EoR Vulkan shader pipeline. The Vulkan loader and GPU driver are supplied
  by the player's installed graphics driver; vulkan-1.dll is not bundled.
* avcodec-62.dll, avutil-60.dll and swresample-6.dll: the pinned LGPL FFmpeg
  shared build. The translated XDK compatibility path still uses its WMA Pro/
  WMA v2 decoder; the independent NativeXAudio2 path now also uses WMA Pro
  decoding for original FSB3 XMA samples. Removing these DLLs requires
  replacing and validating both codec paths, not merely deleting the files.
* The four app-local VC143 runtime DLLs are the exact MSVC runtime group
  required by this Windows build, including msvcp140_atomic_wait.dll for
  the MSVC standard-library atomic-wait implementation.

Windows inbox imports (for example bcryptprimitives.dll, d2d1.dll,
dnsapi.dll, dwrite.dll, iphlpapi.dll, msimg32.dll and usp10.dll) are never
copied into the ZIP. The strict PE audit classifies them as Windows system
libraries. SDL3 is linked statically in this target, so no SDL3.dll is shipped.
The system Vulkan loader/driver and Windows XAudio2 APIs are also not bundled.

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
