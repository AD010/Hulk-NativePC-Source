# Hulk Offline Toolchain and Reverse-Engineering Handoff — 2026-12-11

This note records the recovered offline environment, reproducible binary identities, and the exact reverse-engineering state. It is a handoff for the existing three tracks; it does not merge the PC2008 ASI, NativePC EoR and Xbox 360 recomp into one application.

## Offline toolchain recovery

The handoff archive from Library was `Hulk-Toolchain-Handoff.zip`, SHA-256:

`b8d0aaef9a1ebba28db42671282bc3573357640a7a9a571939818c6896b5d24c`

It contains the restore/activation scripts, SHA256SUMS, README and smoke logs, but not the 16 installation archives. The original archives were separately recovered into `/mnt/data/toolchain-inputs/`; all 16 filenames and SHA-256 values matched the handoff's SHA256SUMS.

Current restored target:

`/mnt/data/Hulk-Offline-Toolchain/`

The handoff scripts remain under:

`/mnt/data/toolchain-handoff/extracted/`

Repeat or repair the restoration in another compatible Linux container:

```bash
bash /mnt/data/toolchain-handoff/extracted/restore.sh \
  /mnt/data/toolchain-inputs \
  /mnt/data/Hulk-Offline-Toolchain
source /mnt/data/Hulk-Offline-Toolchain/activate.sh
```

The activation script must be sourced into the current shell. The restore script verifies all source archives before installation and requires the target's normal system tools/libraries; the handoff package is not self-contained without the 16 original archive files.

Verified versions in this restored environment:

| Tool | Version / source |
|---|---|
| Ghidra | 12.1.4 PUBLIC, 2026-09-21 distribution |
| DXC | 1.9.0.5184 |
| LLVM-MinGW | 2026-06-16; Clang 22.1.8 |
| SPIRV-Tools | 2025.1 |
| SPIRV-Cross | Debian package 2021.01.15 + Vulkan 1.4.304 |
| glslang | package 15.1.0+1.4.309.0-1; CLI reports 15.2.0 |
| Capstone | Python 5.0.6 |
| LIEF | Python 0.16.1 |
| pefile | Python 2024.8.26 |
| Unicorn | Python 2.1.4 |
| Z3 | Python 4.15.4.0 |
| ccache | 4.13.6 |
| sccache | 0.10.0 |
| PowerShell | 7.6.6 |

Smoke outputs are retained under `/mnt/data/Hulk-Offline-Toolchain/tests/`. `toolchain-smoke.summary` says `TOOLCHAIN_SMOKE_SUITE_OK`; `native-tool-smoke.summary` says `SHADER_PIPELINE_OK` and `WINDOWS_CROSS_COMPILE_OK`. The tests cover generic Ghidra PPC, DXIL and SPIR-V generation/validation/reflection, cross-compiling PE32 ASI and PE32+ DLL fixtures, Capstone/Unicorn/Z3 smoke checks, and cache operation. These are toolchain checks, not a game build or game-runtime validation.

The first repeatable Advance485 ASI build used the original saved C sources and matched both pinned outputs:
- `dinput8.dll`, 2,560 bytes, SHA-256 `3e15b423e4f40fb77e79d70798c40f69673100c0d5467c0c04470a289570310f`
- `HulkBridge.asi`, 8,704 bytes, SHA-256 `8ed4be214c21b98f8a68047a0a6ec812cf0112f859da80e5fad77c34f5cc42c2`

A second identical stable build returned those same hashes. The cumulative ccache stats show 4 cacheable calls, two misses from the initial compile and two direct cache hits from the identical rebuild. This validates reproducibility/cache reuse for those two existing translation units; it does not prove the ASI runs correctly in the game. No full game build was executed.

Important compiler limitation: the Linux host Clang and the downloaded LLVM-MinGW Clang both failed to compile the PPC64 guest code in this environment. A separate Xenon/PPC64-capable compiler or a Windows Clang run in the project's supported workflow is still required for full PPC code-generation validation. Do not claim the offline toolchain alone can compile the XEX runtime.

## Original binary identities and local analysis paths

These binaries were retrieved from the user's Library and verified locally. They are not copied into this public source repository:

| Input | Local analysis path | SHA-256 |
|---|---|---|
| Original PC 2008 `HULK.EXE` | `/mnt/data/hulk-analysis/pc2008/HULK.EXE` | `6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233` |
| Original USA X360 `default.xex` | `/mnt/data/hulk-analysis/nativepc/default(2).xex` | `346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89bfee320630b11f0` |
| Extracted USA PPC image `mapped.bin` | `/mnt/data/hulk-analysis/nativepc/mapped.bin` | `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29` |

The original PC EXE is PE32/i386, ImageBase `0x00400000`, entry point `0x0064E129`. The exact USA XEX image is Xbox 360 machine `0x01F2`, ImageBase `0x82000000`, PE32 optional-header format. Different `default.xex` files present in Library had different hashes; only the pinned SHA above is the project USA input.

## Actual Ghidra work performed

PC 2008:
- Script: `/mnt/data/hulk-analysis/ghidra-scripts/HulkPcTargetedDecompile.java`
- Output: `/mnt/data/hulk-analysis/ghidra-output/HULK_PC_TARGETED_DECOMPILE.txt`
- The targeted decompile resolved the virtual-method resolver at `0x006713C0` and the local fixup routine at `0x00672D14`. The latter iterates 0x30-byte records and checks the -1 sentinel.
- `0x006727E0` remains an incomplete/poor Ghidra C result; Capstone disassembly is available, but that function is not certified as fully decompiled.

Xbox 360 USA:
- Script: `/mnt/data/hulk-analysis/ghidra-scripts/HulkXexPpcTargetedDecompile.java`
- Output directory: `/mnt/data/hulk-analysis/ghidra-output-ppc64/`
- Imported `mapped.bin` at `0x82000000` using Ghidra language `PowerPC:BE:64:64-32addr`, compiler `default`, with `-noanalysis` and explicit function boundaries.
- Eleven targeted D3D routines were created/decompiled for source comparison: DrawVertices, DrawIndexedVertices, DrawVerticesUP, ClearF, Resolve, Swap, BeginTiling, EndTiling, SetRenderTarget, SetDepthStencilSurface, plus the short EndVertices helper. The helper was created manually for instruction analysis; it is not a .pdata function.
- The Ghidra log retains two P-code warnings, at `0x82889BC8` in Resolve and `0x8288AC10` in BeginTiling ("Unable to resolve constructor"). The current standard Ghidra PPC model is not a verified full Xenon VMX128 implementation. These two instruction paths remain unresolved; do not claim full ISA coverage from this pass.

USA 6534 PDATA signatures:
- `/mnt/data/hulk-analysis/nativepc/verify_pdata_signatures.py` reproduces the upstream `xex_symbols` masked FNV-1a algorithm: masks relocated external branch displacement, `addis` high immediate and matching D/DS low immediate, then hashes each instruction's bytes in big-endian order.
- All 20 existing entries in `xexrecomp_port/profile/6534/signatures.toml` matched the real mapped image for function start, word length and hash: 20/20. This is an identity/profile check, not proof that those HLE replacements are behaviorally complete.

## EndVertices correction and verification

`D3DDevice_EndVertices` at `0x8288D8F8` is not a normal .pdata function. Its three guest instructions are:
- `0x81633484`: `lwz r11,0x3484(r3)`
- `0x91630030`: `stw r11,0x30(r3)`
- `0x4E800020`: `blr`

The pinned mapped image has exactly two direct `bl` callsites:
- `0x82676340`, inside PDATA owner `0x82676328` (16 words); next instruction / post-call hook address: `0x82676344`
- `0x82676514`, inside PDATA owner `0x82676508` (9 words); next instruction / post-call hook address: `0x82676518`

The recompiler's hook emitter runs a default hook before the specified instruction. Thus hooks at those next instructions execute after the guest helper has completed its own write. The hook register spill set is exactly `r1, r3-r10, r27, r28, r31, lr`, matching the existing EoR capture template's context reads. This is why the correct integration is two instruction hooks, not an invented `[symbols]` entry for a nonexistent PDATA function.

Committed code on main:
- `xexrecomp_port/config/game.toml`: the two verified post-call hooks.
- `xexrecomp_port/src/game/tu1_hooks.cpp`: `HulkCaptureEndVertices`, dispatching the existing EndVertices source-call ID after the original guest helper.
- `xexrecomp_port/tools/test_hulk_endvertices_capture_hooks.py`: regression for the hook addresses, register set, non-PDATA status and host route.
- CMake invokes the regression at configure time.

The standalone offline verifier `xexrecomp_port/tools/verify_endvertices_call_sites.py` accepts only the exact SHA-pinned `mapped.bin`, parses PE/.pdata and executable sections without third-party modules, verifies the helper instruction words, and requires exactly the two known `bl` sites and their PDATA wrapper lengths. Run:

```bash
source /mnt/data/Hulk-Offline-Toolchain/activate.sh
python xexrecomp_port/tools/verify_endvertices_call_sites.py \
  /path/to/private/mapped.bin --json endvertices-callsite-audit.json
```

The audit returned `PASS` on the user's exact mapped image. The game image is private; neither it nor the PC EXE, XEX, mapped.bin or copyrighted game resources are committed.

## Remaining integration gates

The offline research has not closed the full NativePC migration:
1. No integrated NativePC startup path yet installs `HulkXexRuntimeInstallHostServicesV1` from a statically linked XEX runtime in the existing `incredible_hulk.exe`.
2. The newly wired guest HLE and instruction hooks are source-level integration; the Windows XEX codegen/Clang build has not been run for this commit.
3. The ABI V1 still lacks complete bidirectional query/GetData return/writeback and guest-memory ownership semantics.
4. USA 6534 D3D CPU-side device state, command ring, tiling, fences, and Swap/Present ownership are not all transferred to a single EoR Vulkan backend.
5. ReXGlue/XDK/Xenos dependencies remain in the established NativePC build and cannot yet be removed.
6. No authentic game frame through the sole EoR Vulkan Present, nor gameplay QA for audio, input/menu, Havok, saves or TU1 fixes, has been certified.

Current main after this handoff's commits: `32bdc1a5315f56ab2809a682e4440ba73d986d05`. This commit also corrects the verifier's PE/null/newline string escapes; its source is saved at `xexrecomp_port/tools/verify_endvertices_call_sites.py`. The last Windows Actions run `#48872924906` was cancelled at the Windows Build step on an older SHA; it is not validation for these commits.

Future work must start from this state. Do not re-extract original archives, regenerate mapped.bin, re-run all earlier branch cherry-picks, create a second workflow or product folder, or infer a completed game from successful tool smoke tests.
