HULK NATIVEPC — TRANSITIONAL RESEARCH HARNESS (NOT A GAME RELEASE)
======================================================================

STATUS
------
This build tree is a transitional reverse-engineering and renderer/ABI
validation harness. It is NOT the requested standalone NativePC game.
Do not install it as the finished port and do not label its executable or
ZIP as a native Windows release.

The current harness still contains and executes translated USA PPC guest code,
uses the XEXRecomp runtime and implements guest Xbox kernel/XAM/XDK contracts.
It also still resolves the original USA INDEX.IND/MODELS.ARC/TEXTURES.ARC
resource root for the active guest/EoR capture path. The presence of a Win32
window, Vulkan host, Windows PE, or ZIP without loose XEX files does not remove
those dependencies.

PRODUCT REQUIREMENT
-------------------
The final product is a genuinely native Windows x64 game. It must contain no:

* embedded USA guest image, PPC translation units or PPC dispatcher;
* XEXRecomp SDK/runtime, guest address space, guest thread/runtime bridge;
* Xbox kernel, XAM, XDK or Xenos/EDRAM/PM4 compatibility layer;
* launch-time lookup or dependency on INDEX.IND, DATA/ARC, MODELS.ARC,
  TEXTURES.ARC, TEXSTREA.ARC or any original Xbox-format resource container.

The Xbox 360 executable is a reverse-engineering reference only. Recovered
behavior, schemas and content may be used to produce native Windows code and
converted host asset packages, but the final game must not execute or depend
on Xbox binaries, services, memory layouts, APIs, containers or runtime
components.

NATIVE ASSET REQUIREMENTS
-------------------------
The product installer must contain validated host packages:
* models.hpk (HULKMPK1 v1)
* textures.hpk (HULKTPK1 v1)

Their directory counts, payload extents, hashes, and decoded resources must
be validated. The live production game must load them without fallback to the
original archive provider. Any required collision, animation, effects, UI,
audio, skeleton, world, destruction or other resource classes must likewise
have native host representations and be consumed by production code.

PACKAGE GATE
------------
The release package builder now fails closed unless:
* incredible_hulk.exe is a valid AMD64 PE with no known guest/Xbox/XDK/Xenos
  runtime markers;
* models.hpk and textures.hpk are present and their HULKMPK1/HULKTPK1 v1
  headers and exact directory/payload extents are valid;
* no .xex/.xbe/.iso/.xiso/.arc/.ind files or original game-data trees occur
  in the package.

These static checks are necessary, not sufficient. They do not prove complete
gameplay, renderer parity, physics, audio, UI/input, saves or stability. The
release must additionally pass full target-system gameplay acceptance.

Until those conditions are met, only source analysis and internal research
harness testing are permitted. A successful transitional harness build is
not a NativePC release.
