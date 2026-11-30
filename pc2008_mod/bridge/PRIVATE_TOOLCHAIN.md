# PC Stuff Pack private toolchain (2026-11-30)

Pinned user forks: AD010/XenosRecomp ad4c2f99db8674f30b955202afbe843d2fe1e0f0; AD010/XenonRecomp ea2934f14a3f74587b84abde17b834c0ba64fd42.

On a Windows build runner with Git, Python, CMake, VS2022 ClangCL and Windows SDK:

```powershell
python pc2008_mod/bridge/tools/bootstrap_stuff_pack_tools.py --work D:\PrivateHulkTools --bank D:\Private\Hulk_EoR_Original_AOT_SourceBank_PRIVATE.zip
```

The command builds both pinned fork revisions, verifies FXC PS2/PS3 compilation with an independent smoke shader, and exports the existing original shader bank in separate resumable processes. Limit can be set for a short first pass. HLSL output is not native D3D9 bytecode. Existing port_xenos_ps.py still requires independently verified PC/Xbox technique pairing and register contracts; SM3 candidates remain isolated. XenonRecomp --hulk-function is an offline reference mode, not a guest runtime. No game assets are stored in Git. No workflow or Xbox recomp changes.

Validation in current Linux environment: 5,194 real original container identities validated; Xenos envelope portable test passed and equivalent bounds accepted all 5,194; batch driver export/cache/corruption/failure cases passed with a mock command. Windows compiler bootstrap and full fork builds not yet executed; no real HLSL or D3D9 shader production claimed.

## Exact original shader candidate batch

The new build_pc_shader_candidates.py reads the pinned PC SHADEREF archive
and existing private original Xbox bank, extracts five exact single-stage
pairs by SHA-256, invokes the AD010 XenosRecomp HLSL command, then attempts
both the original profile and the SM3 research profile through FXC. The
results are isolated .candidate files, never runtime replacements. Report
records independent compiler failures. These are not proven live material
pairs, and mostly represent screen/UI effects rather than missing world
lighting. Ribbon remains ambiguous and is deliberately excluded.

Actual private archive extraction verified all five exact PC/Xbox pairs;
a one-byte modification of PC SHADEREF was rejected. No real compiler
was available in the Linux environment, so actual D3D9 compilation and
visual parity are unverified. No original shader bytes committed.

Use --pc-archive, --bank, --xenosrecomp, --common, --fxc, --out. Use
--extract-only to verify source identities without compilers or bytecode
output. Keep all inputs and outputs outside Git.

## Independent Windows runner verification

The existing manual Windows Release workflow now runs the PC converter Python
regressions before the x86 ASI build and includes a Win32 test of the actual
system D3DCompiler runtime path (both PS2 and PS3, original CTAB/DCL,
cache reuse, changed-register rejection and missing-file fallback). The
optional pc2008_toolchain input also builds both pinned tool forks and checks
FXC. No additional workflow, no automatic push build, no change to the Xbox
job steps, no proprietary files uploaded. The workflow is not yet dispatched:
this connector does not expose dispatch, and both local execution interfaces
return ClientError even for an empty command. Therefore no Windows test or
successful release is claimed. Private game input banks are not staged on
this PC job yet; actual console content and visual acceptance remain separate.
