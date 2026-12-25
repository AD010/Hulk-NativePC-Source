# The Incredible Hulk (2008) PC — Resource/Shader ASI Bridge v0.1

This is a **real compiled 32-bit Windows modding framework for the official
PC version**, not a finished Xbox 360 graphics remaster. The alternative
full Xbox EoR Vulkan recomp project is kept separate and intact.

## Verified original 2008 PC executable

Owner's original `HULK.EXE` SHA-256:
`6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233`.
PE32 x86, 2008-06-11; imports `dinput8.dll!DirectInput8Create`,
`kernel32!CreateFileA` (IAT RVA `0x003CC118`), and
`d3d9!Direct3DCreate9` (IAT RVA `0x003CC310`).

## Components and safe defaults

- `dinput8.dll`: own x86 system DirectInput8 forwarding shim; loads
  `HulkBridge.asi` and `HulkShader.asi`. When they are present it will **not**
  also load previous experimental `HulkPC.asi`, to avoid repeating the 4:3
  HUD/16:10 distortion visible in the user's screenshots.
- `HulkBridge.asi`: hooks the game's own original `CreateFileA` IAT import,
  *read-only and opt-in*. `index.ind` and selected `SHADEREF.ARC` or
  `MODELS.ARC` will be resolved from `HulkBridge/` **only** after an
  externally built PC-format source package with `HulkBridge.map` is present.
  If a redirected file cannot be opened, the original PC filename is used.
  Original game resources and DXVK `d3d9.dll` are never changed.
- `HulkShader.asi`: separately hooks original `Direct3DCreate9` ->
  `IDirect3D9::CreateDevice` -> `IDirect3DDevice9::CreateVertexShader` /
  `CreatePixelShader`. Obtains original D3D9 bytecode through `GetFunction`,
  computes FNV-1a32 + CRC32 + byte length, looks for an **explicit** matching
  `HulkBridge/shaders/{VS,PS}_FNV_CRC_LENGTH.hlsl` file, compiles via the
  Windows `d3dcompiler_47.dll` `D3DCompile` API for **vs_3_0/ps_3_0**,
  validates the compiled shader stage, and replaces the original shader
  object **only if** the new one successfully creates. If there is no
  match, HLSL has errors, the DXVK D3D9 device refuses it, or D3DCompiler
  is missing: the original PC shader stays in use. **Raw Xenos shader
  bytecode or unported Sonic/XenosRecomp HLSL is NOT compatible** with
  D3D9 SM3, and cannot be loaded by this mechanism.
- `HulkBridge.ini`: both resource and shader bridges start OFF.

## Original ARC format recovered and handled

The original PC `indexPC.ind` (241,488 B) contains 26 EoR categories with
sorted resource hashes and endian-native `(offset,size,reserved)` records.
A PC ARC also has a SECOND internal directory starting at the little-endian
`uint32` stored at file offset zero. For example, original `MODELS.ARC`
contains 1,823 directory records, `SHADEREF.ARC` contains 36. Each internal
record holds `(hash,offset,size,zero-terminated-name,8-byte FILETIME)` and
is sorted by resource hash, ending with zero padding to a 32-byte file size.

`tools/build_hulk_pc_bridge.py` now truly repacks **both** the external
`index.ind` and the internal ARC name/timestamp directory; an endian-only
index converter would be insufficient and could crash the game. It also
keeps original PC data unchanged and adds explicit PC-format overrides as
separate new records, never modifying the game's installed PC data.

Strict first supported payload types: PC Models (PC endianness, safe model
name and resource hash, original resource record header) and PC
ShaderEffects with genuine paired D3D9 CTAB shader comment tokens.
Xbox 360 Models and Xenos shaders are rejected without genuine translation.
**Textures, TexStreams, new graphics techniques and other Xbox-only types
are not yet supported.** File redirection alone does not teach the game
how to use features absent in the 2008 PC engine.

## Actual completed checks

- All three DLL/ASI images built locally with `clang-cl` + `lld-link` and
  are PE32/i386 without VC++ runtime requirements. `dinput8.dll` has the
  correct `DirectInput8Create` export. Imports use real Windows kernel32.
- PC original `indexPC.ind`: read and repacked **byte-for-byte identical**.
- Original PC `MODELS.ARC` internal directory: 1,823 records read and
  reproduced byte-for-byte, preserving all names/timestamps.
- Original PC `SHADEREF.ARC` internal directory: all 36 records read and
  reproduced byte-for-byte.
- Actual original PC model record used privately to create a consistent
  virtual ARC and index with **1,824 model resources**, and then the new
  internal ARC catalog was decoded and checked. No game data is packaged.
- Original 35/36 PC ShaderEffects pass the strict nonempty PC D3D9 shader
  pair validator; the remaining resource has no embedded shader programs.
- 196 source PC shaders extracted into a non-proprietary identity map:
  98 VS + 98 PS; hashes and original IDs only, not shader bytecode.
- Four Python tests pass: index roundtrip, ARC pack and extra-ID insertion,
  PC-vs-Xenos payload rejection, and shader identity hashes.

## Not yet verified / unresolved

Live Windows gameplay, early loader hook timing, 16:10 HUD layout, dynamic
conversion of the 5,194 original Xbox shaders, 2,977 Xbox-only models,
5,940 Xbox-only textures, 5,836 TexStreams, and additional EoR rendering
passes are NOT implemented by these DLLs. SM3 runtime HLSL compilation is
not an Xbox-to-PC shader translator. The validated Xenos Vulkan shader
bank belongs to the separate recomp effort, not the PC D3D9 API.

Do not replace original `index.ind`, install raw Xbox `.ARC` files, disable
DXVK, or enable empty resource mappings. No game build of the ongoing x64
EoR recomp was launched for this new PC mod code.

## Experimental coherent multi-archive bridge

Category=3 reads a generated world-v1 HulkBridge.map at the sidecar root and
redirects Data/index.ind plus all explicitly selected Models, ShaderEffects
and Textures archives together. Category=4 is a separate append-only physics
resource transaction: it requires HAVOKS.ARC, HAVOKMOP.ARC and SKELETON.ARC
as one generation, preserves every original PC physics record extent, and
validates all three original archive prefixes before hook activation. It only
makes converted resource records addressable through the original PC loader;
it does not activate QuickData breakable graphs, resolve missing model owners,
or establish Havok object creation/update/release semantics. Stage the entire
generated candidate as HulkBridge; do not mix single-archive and world layouts or edit files while
the game is running. EnableResourceBridge remains 0 by default. The map
must have exact known entries, no duplicates and no extra paths. All mapped
files must open before hook activation; a subsequent failure opening a mapped
file is returned to the engine, not silently substituted with original data
whose offsets may differ from the already-read virtual index. The map is a
layout contract, not a cryptographic or visual certification of assets. The
legacy single-archive modes remain supported with the same fail-closed policy.
A portable map parser regression was compiled and run (10 assertions); the
full Win32 bridge and actual game behavior are not certified by this test.

## Full original-PC archive generation (Category=11)

Category 11 is a strict, single-generation route for the complete original PC
index family. It requires the HULKBRIDGE-PC-retail-v1 map header, the sidecar
HulkBridge/Data/index.ind, and all 19 non-empty PC archive groups:

- MODELS.ARC, SHADEREF.ARC, TEXTURES.ARC, HAVOKS.ARC, HAVOKMOP.ARC,
  PCLEFFEC.ARC, QUICKDAT.ARC, SKELETON.ARC, SOUNDS.ARC, FMODPROJ.ARC,
  WAVEBANK.ARC, DATASETS.ARC, ANIMATIO.ARC, OBJECTS.ARC, QDMETADA.ARC,
  FONTS.ARC, BINARIES.ARC, SURFACED.ARC, and TONEMAPC.ARC.

The index parser still validates all 26 original groups in their original
order. The six additional groups are now recognized as first-class routed
groups; the seven empty groups remain byte-identical and do not need physical
archives. Before publishing the IAT hook, CheckPackageIndex verifies every
mapped archive's indexed extents and internal name/timestamp directory
against the same selected index. Duplicate, missing and unknown map entries
fail closed. The original installed game files remain untouched.

This change only makes a complete, already converted PC archive generation
addressable as one transaction. It does not create the Advance485 archive
bytes, convert Xbox resources, translate the unmerged experimental
Advance486-499 shader deltas, resolve the remaining 360/818 world graphs,
or implement the missing Havok/renderer lifecycle. The private Advance485
handoff records a byte-identically replayed 19-ARC + index.ind set and
rebuild of its ASI, but also explicitly records no Windows/GPU/game test and
no installation approval. The production map must only be generated from
that verified checkpoint or an equivalent independently authenticated
generation; do not combine indices or archives from different Advance
generations.

The full 19-file map is below the runtime's fixed 512-byte map buffer. The
existing particle_ready prerequisite remains active for Category 11, as do
the original PC executable identity check, read-only access policy, pinned
index and no-fallback-after-generation-selection rules. No claim of live
Windows gameplay verification follows from this category parser change.

## Unified HulkPC.asi integration

The MSVC Win32 HulkPC target now links the read-only resource bridge directly.
Configure [ResourceBridge] in HulkPC.ini, not the legacy HulkBridge.ini.
The bundled smoke proxy calls the optional HulkPCInitialize export after
LoadLibrary; the worker and first D3D9 call share the same once gate. This
keeps the modern D3D9 hooks and world archive redirection in one ASI, without
loading the legacy HulkShader shader replacement owner. The embedded bridge
pins its module and takes the original IAT slot with compare-exchange. It
must still be tested whether the original executable opens its first index
before any of these initialization entry points. Do not claim an actual
Windows build or GPU/game verification based on these source changes.


## Advance485 Category=11 staging tool

The stable Advance485 checkpoint already contains the converted PC archive
generation as a verified manifest and replay delta; do not rerun its Xbox/PC
asset conversion. Once its exact parent Advance461 directory has been
reconstructed and `tools/apply485.py` has produced all 20 files, stage those
bytes without modifying them:

```text
python tools/apply485.py <retail461-dir> <new-retail485-dir>
python pc2008_mod/bridge/tools/stage_hulk_pc_retail_sidecar.py ^
  --archive-dir <new-retail485-dir> ^
  --manifest <Advance485-checkpoint>/manifest485.json ^
  --output <new-sidecar-output>
```

The stager accepts only the exact Advance485 20-file inventory, checks every
manifest size/SHA-256, parses all 26 original PC IND groups, verifies that
exactly the 19 named groups are non-empty, and validates each ARC's indexed
payload extents and internal name/timestamp directory. It then copies
`index.ind` and all 19 `.ARC` files byte-for-byte into
`HulkBridge/Data/` and writes the Category=11 map. It does not decompress,
reconvert, rename, recompress or synthesize resource payloads.

Advance485's actual archive payloads are not embedded in its source checkpoint
ZIP; they must be supplied from the exact authenticated parent/replay output.
The stager refuses partial, mixed-generation or hash-mismatched inputs.
Category 11 now skips the particle-ready startup prerequisite and permits
checked archive files up to the Win32 2 GiB boundary; categories 5-10 retain
their previous particle gate and size policy.

This remains a routing/staging step, not a gameplay certification. Advance485
has 458/818 global graphs with dependencies resolved; 360 remain blocked.
No Windows/game test is implied by successful offline staging.
