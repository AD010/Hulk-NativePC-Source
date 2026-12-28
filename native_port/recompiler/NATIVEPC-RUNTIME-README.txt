HULK NATIVEPC — TRANSITIONAL RESEARCH HARNESS (NOT A GAME RELEASE)
======================================================================

CURRENT STATUS
--------------
This branch is still a reverse-engineering and renderer/ABI validation
harness. It is NOT the requested complete standalone NativePC game. Do not
install it as the finished port and do not label its executable or ZIP as a
native Windows release.

The production executable still contains and executes translated USA PPC
guest code through XEXRecomp and still relies on XDK/XAM/guest services and
captured original-game command flow. The independent Win64 Vulkan/asset
subsystems do not yet replace the entire original game loop. Physics, world
simulation, collision, animation, audio, input/menu ownership, saves and
source-proven gameplay rendering are not yet integrated as a complete native
engine. A Win32 window, AMD64 PE, Vulkan host or ZIP without loose XEX files
does not establish a standalone port.

CANONICAL GAME ASSET FORMAT
---------------------------
The user's installed game-data tree MUST retain the original indexed format.
The canonical USA asset family is:

* INDEX.IND
* MODELS.ARC
* TEXTURES.ARC
* TEXSTREAMS.ARC

The index and all archives must belong to one coherent data family. Startup
authenticates the USA index, verifies indexed resource extents and the exact
Models (4,174), Textures (6,669) and TexStreams (5,836) source census, and
rejects incomplete or mixed archive roots.

Native Win64 code reads original resources through the index/archive readers.
Original model payloads are decoded into host mesh buffers; original Xenos
texture/stream payloads are decoded on the CPU and uploaded as native Vulkan
images. This is data-format decoding, not an Xbox GPU, XDK, PM4 or EDRAM
runtime.

The application ZIP must NOT contain or rewrite the user's copyrighted game
archives. The user selects the original game-data directory separately.
Converted models.hpk/textures.hpk packages are NOT required, are NOT the
canonical install format and must NOT replace the original IND/ARC family.
They may exist only as optional offline caches or diagnostic artifacts; the
normal asset path must work directly from the original indexed archives.

ZERO-XBOX PRODUCT REQUIREMENT
-----------------------------
The final product must be a genuinely native Windows x64 game and must not
contain or execute:

* an embedded USA guest image, PPC translation units or PPC dispatcher;
* XEXRecomp SDK/runtime, guest address space, guest thread/runtime bridge;
* Xbox kernel, XAM, XDK or Xenos/EDRAM/PM4 command-processing compatibility;
* an Xbox service/runtime dependency in startup, rendering, physics, input,
  audio, save or content loading.

The original USA executable may be used only as a reverse-engineering
reference. Its recovered logic must be implemented as native Windows code.
The original IND/ARC files remain the user-owned content format; their
presence as external data does not authorize running any Xbox executable,
service or GPU runtime.

APPLICATION PACKAGE GATE
------------------------
The app ZIP builder must fail closed unless:

* incredible_hulk.exe is a valid AMD64 PE;
* known PPC guest, XEXRecomp, Xbox kernel/XAM/XDK and Xbox GPU runtime
  markers are absent from the executable;
* no .xex/.xbe/.iso/.xiso/.arc/.ind files or copied game-data directories
  are bundled in the app ZIP;
* the manifest matches every shipped file and the authenticated EoR bank
  inventory.

No HPK package is mandatory or bundled. Original IND/ARC files are resolved
from the separately selected game installation.

These static checks are necessary, not sufficient. They do not prove a
complete native game loop, renderer parity, live Havok simulation, collision,
animation, audio, PC UI/input, saves, stable frame pacing or gameplay parity.
Full acceptance requires a clean standalone Win64 executable and actual
gameplay verification with the original indexed data.

Until those conditions are met, this remains research/build infrastructure,
not a completed NativePC release.
