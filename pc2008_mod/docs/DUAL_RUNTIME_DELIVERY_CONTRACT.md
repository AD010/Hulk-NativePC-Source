# Dual-runtime delivery and shared asset pipeline

**Status:** target architecture and integration contract, dated 2026-12-18. This document does not certify a finished remaster, installable combined package, or gameplay parity.

## 1. Decision

The deliverable should be **one installed game directory with two independent Windows entrypoints**, sharing one source-provenance and cooked-asset catalog:

- **Classic PC:** the original 32-bit HULK.EXE, left byte-for-byte unchanged, with the existing x86 HulkPC.asi and x86 dinput8.dll proxy. It continues to use the original PC/D3D9 ABI and original PC game data.
- **Remastered:** the separate 64-bit NativePC application with the EoR Vulkan renderer. It runs in its own process and uses a Windows x64 ABI.

The two executables are not two builds of one interchangeable runtime. An x86 ASI cannot be loaded into an x64 process; x86 PC structure layouts, D3D9 shader bytecode, x86 calling conventions and original PC Havok objects must not be treated as x64 NativePC ABI. Likewise, XEX/PPC addresses, XDK layouts, Xenos shader containers and Xbox material/effect identities must not be passed into the original PC ASI without independently established PC-side evidence.

A 32-bit recompiled executable in the style of other community recomp projects remains a possible **future alternative** for the Classic entrypoint. It is not a current accepted product and must not become a third unvalidated executable. The current executable that actually exists for the PC route is the original PC game plus its ASI.

The intended integration is therefore:

1. shared source archive inventory, decompilation, matching and provenance;
2. one canonical, metadata-only asset catalog;
3. separately cooked outputs for the PC D3D9 and NativePC Vulkan consumers;
4. one transactional distribution/installer that places both entrypoints in one installation tree and keeps their dependency closures separate.

Do not combine the two runtime source trees, link one process to the other runtime, or try to make one binary load both ABIs.

## 2. Three layers — never mix their contents

### A. Private source vault

This is the owner-controlled store for original PC and Xbox inputs, mapped images, extracted containers, archive parts, captures and research checkpoints. It is not part of the final game installation.

Each source generation is identified by at least:

- platform and region (PC-Win32, Xbox360-USA, etc.);
- executable/index/archive SHA-256 values;
- archive name, index group, resource key, byte offset and length where applicable;
- extraction/decoder revision and the exact checkpoint which produced the bytes.

Never use a matching basename as proof that two generations are the same. Never silently mix an older PC index with a newer archive, a USA Xbox resource with a European Title Update, or two experimental archive generations.

### B. Shared asset and evidence catalog

A single AssetCatalog.json (or equivalent versioned binary manifest) is the source of truth for **identity and evidence**, not a container for copyrighted asset bytes. It links source records to the cooked variants and carries:

- original source identity and SHA-256;
- PC/Xbox crosswalk candidates and the exact evidence used;
- model/surface/mesh/vertex declaration and index topology evidence;
- texture identity, dimensions, format, mip/face order and ownership evidence;
- material/effect/pass, shader pair, sampler, blend/depth/raster and render-target requirements;
- skeleton, bone palette, animation, Havok/MOPP and destruction-resource dependencies;
- audio event/project/sample identity and codec/rate/channel facts;
- per-target output paths, hashes, sizes, converter/compiler revision and validation status.

Every match and output has an explicit evidence state:

| State | Meaning | May ship as an active replacement? |
|---|---|---|
| unresolved | No sufficient source/target correspondence | No |
| candidate | A name, ID, hash, topology or partial layout suggests a match | No |
| offline-validated | The converter and structural/byte-level regressions pass | Not by itself |
| runtime-verified | The exact target loader, resource owner and draw/use path are verified in that target process | Only for that target |
| gameplay-verified | The packaged target has passed real gameplay and visual/behavioral checks | Yes, for that target |

A model name, resource hash, shader constant-table name or matching topology alone never promotes a candidate to runtime-verified. Promotions require target-specific evidence. Keep rejected candidates and their rejection reasons in the catalog so they are not rediscovered and re-counted on every pass.

### C. Target-specific cooked outputs

The shared source and evidence catalog may be common, but executable-facing assets are separated by their consumer:

- **PC-D3D9:** PC-compatible model/texture/material records, SM3 bytecode or verified D3D9 shader variants, original PC ABI and ASI resource routing.
- **NativePC-Vulkan:** native x64 resource records, verified Vulkan/SPIR-V programs, Vulkan material/PSO bindings, native host geometry and target/synchronization metadata.

Only assets whose serialized representation and runtime semantics are proven identical may be stored once in a genuinely backend-neutral common subfolder. Otherwise retain two small target variants which both point to the same source record. Do not duplicate entire raw Xbox archives into both outputs, and do not force D3D9 and Vulkan shader bytecode into one bank.

The final installed package must not require default.xex, XBE/XISO/ISO files, Xenia, ReX/Xenos GPU runtime, PM4/EDRAM replay, an Xbox controller layer or an Xbox runtime to launch either entrypoint. Xbox source data may be used in the private cook pipeline; it must not remain a runtime requirement of the finished NativePC.

## 3. Development-time matching and decompilation loop

“On the fly” means incremental work as the port is developed, **not JIT decompilation or unreviewed shader compilation inside the retail game process**.

The development loop should be:

1. A development build records a bounded request for an unknown function, shader hash, model/surface, texture, effect/pass, audio sample or physics resource. The request contains identity and provenance fields, not an unbounded dump of game memory.
2. The matching worker resolves it against the already authenticated mapped images, original archives and saved ledgers. Exact machine matches, semantic reconstructions, structural candidates and runtime integrations are counted separately.
3. A converter runs only for the affected resource/function family. It consumes the existing extracted data and writes to a new immutable candidate generation; it never repeats a completed archive extraction just because another subsystem needs the same bytes.
4. Target-specific regression tests verify the output. Shader modules are compiled offline (for example, XenosRecomp → HLSL → DXC → SPIR-V for Vulkan, or the separate original-profile FXC/SM3 path for D3D9).
5. The catalog is updated atomically with the new input/output hashes, tool revision, evidence tier and regression results.
6. A target runtime may consume only entries admitted for that target. Unknown or incomplete entries remain on the existing verified path or fail visibly; do not silently draw placeholder materials or mix resource generations.

Do not transfer a PPC/XDK function address to x86 PC code, or an x86 PC function address to the USA PPC image. Matching is shared as a **method and evidence ledger**, not by assuming the two executables have the same code or object layout.

## 4. Expected one-installation layout

The exact paths may be finalized when the remastered loader and installer are ready. The boundary should look like this:

~~~text
The-Incredible-Hulk/
  HULK.EXE                 # user's original Win32 executable; unchanged
  Data/                    # user's original PC assets
  dinput8.dll              # x86 proxy only
  HulkPC.asi               # x86 plugin only
  HulkPC.ini               # Classic/D3D9 settings

  NativePC/
    incredible_hulk.exe   # x64 Vulkan entrypoint
    incredible_hulk.toml  # NativePC settings
    [x64 app-local DLLs required by its verified import/load closure]
    Assets/
      AssetCatalog.json
      Common/              # only truly backend-neutral cooked assets
      Vulkan/              # Vulkan-specific programs/material/resource data

  Shared/
    AssetCatalog.json     # canonical source-to-output index, metadata only
    PC-D3D9/              # PC-specific cooked outputs, if not already in Data/
~~~

This is one installation tree, not two installers or two copies of the original game. The two executables should have separate shortcuts; no third launcher is required. Keep the user's original HULK.EXE, Data, saves and existing d3d9.dll/DXVK installation intact. Keep Classic and Remastered settings and saves in distinct namespaces so the two processes cannot corrupt each other's formats.

Do not create the final combined package yet. The current NativePC startup still resolves and reads the original USA INDEX.IND, MODELS.ARC and TEXTURES.ARC source family. Before the finished package can omit those Xbox source archives, the NativePC asset provider must be migrated to authenticated cooked outputs and tested without opening the original Xbox archive family at runtime. A documentation layout is not permission to ship a package that still secretly needs those files.

## 5. Dependency policy — two exact closures, not a DLL collection

Every executable and plugin gets its own architecture-tagged dependency manifest. Audit both static PE imports and dynamic LoadLibrary/delay-load paths; include the exact DLL SHA-256, PE machine, provenance, feature owner and reason it is needed.

**Classic x86:** HULK.EXE, HulkPC.asi and dinput8.dll must all be PE32/i386. The ASI/proxy are the only bridge modules installed by this track. Preserve the original game's D3D9/D3DX and any existing DXVK setup; do not replace an existing d3d9.dll with a proxy from the other target. The current freestanding ASI/proxy build has a minimal Windows import closure; the original game may have its own pre-existing runtime requirements.

**NativePC x64:** the current candidate package explicitly includes DXC (dxcompiler.dll, dxil.dll), the pinned LGPL FFmpeg modules used by native audio/XMA (avcodec-*.dll, avutil-*.dll, swresample-*.dll), and the app-local VC runtime closure (msvcp140.dll, msvcp140_atomic_wait.dll, vcruntime140.dll, vcruntime140_1.dll). The Windows Vulkan loader/driver and Windows system libraries are OS/driver dependencies, not game DLLs to copy into the package. The existing PE import audit has reported no unresolved external imports for the successful candidate.

Those x64 DLLs are not to be deleted by appearance or filename. DXC is tied to the current shader pipeline; FFmpeg is tied to the XMA/audio routes; VC runtime files close the built executable's import graph. Each can be reduced only after a measured replacement (for example, precompiled internal shaders or a different supported audio decoder), a clean rebuild, static **and dynamic** dependency audit, and the full relevant regression set. Conversely, any library with no reachable import/load path and no required runtime feature should be removed from the allowlist and tested absent. Never copy x86 ASI dependencies into NativePC or x64 DLLs into the Classic process.



### Current dependency-audit evidence boundary

The current `ci/audit_hulk_runtime_imports.py` is a PE import/dependent-DLL audit based on `dumpbin /dependents`. It catches normal and delay-load import names, but it does **not** independently discover arbitrary runtime `LoadLibraryEx` calls or prove that every packaged dynamic module is reachable. The next dependency-audit revision must add a source-derived dynamic-load inventory and verify transitive PE imports for each dynamically loaded module before any DLL is removed.

Source inspection confirms that `native_port/src/eor_fsb3_xma.cpp::Api::Load` constructs and loads `avcodec-<major>.dll` and `avutil-<major>.dll` with `LoadLibraryExW`, then resolves the required API through `GetProcAddress`. The package builder currently requires exactly one `avcodec-*.dll`, one `avutil-*.dll` and one `swresample-*.dll`. The directly observed loader above proves the first two dynamic edges; the `swresample` edge still needs to be located in the dependency/import closure. Do not remove it on the basis that this one source file does not load it directly. Likewise, keep `dxcompiler.dll` and `dxil.dll` until the Diligent shader path has a measured no-DXC replacement and a clean regression/audit result.

## 6. What the saved work already supplies — and what it does not

Reuse these checkpoints and their exact source identities. Do not repeat the extraction or re-count a historical matching pass.

- The PC2008 private inventory contains 13 authenticated PC resource files (about 2.10 GB) and is marked offline_validated=true, but game_verified=false, asi_included=false and installation_approved=false. It is an offline inventory, not a final game package.
- The Advance499 Retail Bridge checkpoint contains experimental D3D9 SM3 translation and effect work. Its latest recorded bank is 2,574/2,597 VS candidates, 1,800/2,597 PS candidates and 1,788 interface-screened pairs. It explicitly lacks GPU/visual acceptance; its effect archive is experimental and the active retail Advance485 package was not changed.
- The PC2008 model/asset crosswalk covers 1,197 same-ID/same-name PC/Xbox model pairs and 1,069 strict named surface pairs. These are correspondence counts, not 1,197 converted or game-verified models. The December 17 Emissive batch stages five narrowly verified meshes into a test PC archive; it is not installed or runtime-tested.
- The separate PC2008/tank403 checkpoint records 818 physical dependency graphs offline, 471 direct resource chains and 403 structurally bound chains. It still records live ASI dispatch, Windows integration and gameplay as outstanding. These counters belong to that checkpoint's definitions and must not be merged arithmetically with the Advance499 or NativePC counters.
- The decompilation checkpoints contain a separate authenticated USA mapped image, PC x86 evidence and multiple original PPC/PC function replays. The latest private USA VM resume is Update 23 / PE-map correction 267. It remains source/interpreter evidence, not proof of a live Windows x64 kernel/heap ABI.
- NativePC's Windows Actions run #848 on 0b488fa completed a Windows x64 Release build and source-free candidate package audit. The ZIP SHA-256 was 825755750b7775d459bc442fe2894a459d017789c17d4e49493d7108184d7582. This proves that candidate compiled and passed its packaging/import audit; it does not prove the first authentic gameplay Vulkan Present or a completed ReX-free runtime.

## 7. Release gates for the combined install

A combined release is blocked until **both** target rows pass independently.

| Gate | Classic x86 / D3D9 | Remastered x64 / Vulkan |
|---|---|---|
| Correct binary ABI | PE32 original EXE, ASI and proxy | PE32+ x64 executable and all app-local DLLs |
| Asset source | Authenticated PC sources plus individually admitted Xbox conversions | Native cooked catalog; no Xbox source archive required at runtime |
| Shader/material | Exact PC SM3 program/effect/sampler/draw ownership | Complete original EoR program, material, binding and target coverage |
| Geometry/animation | Verified PC vertex layout, skinning, animation and destruction ownership | Native x64 layout, bone/animation and destruction behavior |
| Physics | Original PC Havok lifecycle and verified converted resources | Native x64 Havok/physics lifecycle, timing and collision behavior |
| Audio | PC project/events and sample semantics preserved | Native host audio, correct XMA/sample rate, event and DSP behavior |
| Input/UI/display | Keyboard/mouse, original PC UI and D3D9 options | Native keyboard/mouse, PC-style UI/options, DPI/HDR/resolution |
| Save data | Original PC save format untouched | Native PC-style save format and independent path |
| Real acceptance | Boot, playthrough, rendering, audio, destruction, save/restore | Boot, authentic Vulkan Present, full scene/menus, physics/audio, save/restore |
| Dependency audit | Only the x86 import/load closure | Only the x64 import/load closure; no Xbox/emulator runtime |

The final installer must verify both executable machine types, every shipped file hash, the catalog-to-output references and each target's dependency manifest before making any changes. It must stage first, back up atomically, and preserve rollback. A failure in one target must not leave the other half-installed.

## 8. Immediate implementation order

1. Keep the current source workstreams and their tests separate, but introduce the canonical catalog schema and per-target manifests without copying or regenerating existing banks.
2. Finish source-to-target matching and incremental offline cook jobs using the saved PC/Xbox corpora and decompilation ledgers. Prioritize model/material/texture/effect groups that are actually referenced by the game; do not promote by name-only matches.
3. Complete the PC D3D9 path with live draw/material/shader-state evidence for each newly staged resource family, including Emissive and skinned models.
4. Complete the NativePC Vulkan first-frame path, then replace its runtime dependency on original Xbox archive readers with the cooked NativePC asset provider.
5. Reduce the x64 runtime and DLL closure only after function-by-function reachability and replacement tests. Keep the x86 ASI's architecture-specific closure independent.
6. Build one combined, transactional install tree and test both entrypoints from a clean copy of the same installed directory.

No manual Release dispatch or private game-package publication is implied by this source change. Both remain subject to the existing approval process.
