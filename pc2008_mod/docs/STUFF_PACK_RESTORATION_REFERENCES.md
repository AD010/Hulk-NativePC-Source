# PC Stuff Pack: restoration references and implementation boundaries (2026-11-30)

The original PC executable and D3D9 remain authoritative. Do not run a second
D3D9 IAT owner (legacy HulkShader.asi) alongside HulkPC.asi. The new pixel
shader cache is in the existing CreatePixelShader hook, disabled by default.
CaptureOriginalPixelShaders=1 writes original PC shaders to the local
HulkBridge/local_shader_dump/PS_<SHA256>.bin folder, without overwriting
existing captures. Never commit or distribute these game binaries.
EnableExperimentalPixelShaderCache=1 checks an explicitly supplied compiled
PC SM2/SM3 pixel shader in HulkBridge/shaders/PS_<original SHA256>.bin.
Requires identical CTAB payload, DCL tokens and shader version, then real
D3D9 CreatePixelShader success. This is a deliberately conservative gate,
not semantic equivalence or full Xenos translation. Restore by disabling
the option and restarting. No runtime shader compiler and no per-draw work.
No converted Xbox shader is supplied. Portable synthetic contract test
passed; complete Windows ASI and actual game are not yet tested.

## External examples and actionable differences

- NFS MW Xbox 360 Stuff Pack / HD Reflections / HD Content Support /
  NextGenGraphics: https://www.pcgamingwiki.com/wiki/NFS_MW
  Restore original lighting, sky, textures, normals, reflection passes.
- NFS MW XenonEffects: https://github.com/xan1242/NFSMW_XenonEffects
  Restore effect lifecycle and emitters as engine code as well as shaders.
- NFS Carbon streak flares: https://github.com/xan1242/nfsc_fixstreakflares
  Explicit sampler assignments and missing game-side constants are essential.
- NFS Carbon visual treatment: https://github.com/xan1242/NFSC_CustomVT
  Native postprocess shader and parameters, not a global screen tint.
- reTHAWed: https://www.skatemods.com/blog/rethawed-5/
  Console textures and native effects (pedestrian shadows, animated textures).
- SR2 Juiced: https://github.com/kobraworksmodding/Saints-Row-2-Juiced-Patch
  Havok frame timing, shader bugs, gamma, LOD, console animations; game-specific.
- SR2 BlingGFX: https://www.saintsrowmods.com/forum/threads/blinggfx.25386/
  Time of day/weather interpolation, cutscene lighting and interior override.
- Spider-Man 3 xeSM3: https://github.com/TSGAMING264/xeSM3
  Native postFX, depth recovery, loose resources and deterministic conflicts.
- Hulk TXFL extraction: https://www.zenhax.com/viewtopic.php%40t%3D9223.html
- Hulk console characters: https://www.nexusmods.com/theincrediblehulk2008/mods/16
  Demonstrates a specific community restoration. No third-party assets copied.

## Required independent restoration lanes

1. Texture cache: original PC DDS identity, Xbox BC mip content, verified
   in-game texture ownership and quality. Current source only.
2. Shader/materials: compare common effect IDs, map constants, samplers,
   vertex declarations, render states and missing passes. Translate to
   native D3D9 shader model, do not load Xenos directly. Capture enables
   exact PC shader identification. Current replacement path pixel-only.
3. Objects: compare Objects, Models, QuickDatas, QDMetadatas, SurfaceDatas,
   Datasets, Actions, Skeletons, Animations and texture references.
   Additional IDs are not spawn placements. Restore placements and dependency
   closure, collision and mission compatibility before enabling.
4. Time of day: locate original PC world clock/update and sky, sun,
   ambient/fog, lightmap and ToneMapCurves consumers; compare USA datasets
   and corresponding XEX functions. Preserve mission/cutscene time overrides.
   Do not use gamma alone as a day/night cycle.
5. Destruction: compare USA XEX object damage, fracture transitions, Havok
   shape/constraint data, debris lifecycle and streaming with original PC.
   Translate only confirmed functions/data ABI; preserve PC save and mission
   logic. Separate frame-time fix from fracture behavior.
6. HUD 16:10, input, performance, safe installer/rollback: remain mandatory.
   Actual GPU and game scene acceptance required, no claim of visual parity.

These references are behavioral/architectural leads; not proof of ABI
compatibility, or permission to redistribute code/assets. No change to
native_port or workflows. No new automated task.
