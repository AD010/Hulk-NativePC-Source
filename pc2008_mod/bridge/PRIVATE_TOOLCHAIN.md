# PC Stuff Pack private toolchain (2026-11-30)

Pinned user forks: AD010/XenosRecomp ad4c2f99db8674f30b955202afbe843d2fe1e0f0; AD010/XenonRecomp ea2934f14a3f74587b84abde17b834c0ba64fd42.

On a Windows build runner with Git, Python, CMake, VS2022 ClangCL and Windows SDK:

```powershell
python pc2008_mod/bridge/tools/bootstrap_stuff_pack_tools.py --work D:\PrivateHulkTools --bank D:\Private\Hulk_EoR_Original_AOT_SourceBank_PRIVATE.zip
```

The command builds both pinned fork revisions, verifies FXC PS2/PS3 compilation with an independent smoke shader, and exports the existing original shader bank in separate resumable processes. Limit can be set for a short first pass. HLSL output is not native D3D9 bytecode. Existing port_xenos_ps.py still requires independently verified PC/Xbox technique pairing and register contracts; SM3 candidates remain isolated. XenonRecomp --hulk-function is an offline reference mode, not a guest runtime. No game assets are stored in Git. No workflow or Xbox recomp changes.

Validation in current Linux environment: 5,194 real original container identities validated; Xenos envelope portable test passed and equivalent bounds accepted all 5,194; batch driver export/cache/corruption/failure cases passed with a mock command. Windows compiler bootstrap and full fork builds not yet executed; no real HLSL or D3D9 shader production claimed.
