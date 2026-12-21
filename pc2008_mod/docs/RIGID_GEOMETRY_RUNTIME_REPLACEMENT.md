# PC2008 opt-in rigid Xbox geometry replacement

## Target runtime

This feature runs only inside the original 32-bit Windows PC `HULK.EXE` process through the x86 D3D9 ASI bridge. It does not start XEXRecomp, PPC code, an Xbox kernel, XDK runtime, ReX/Xenos GPU or a second executable. The game loop, menu, save ABI and keyboard/mouse handling remain those of the original PC release.

## Activation

The replacement is disabled by default. It is requested only by adding this line under the `[Graphics]` section of the user's `HulkPC.ini`:

`ExperimentalRigidGeometryReplacement=1`

The value `0` or a missing key preserves the previous diagnostic-only behavior.

## Exact admission conditions

A Draw is eligible only when all of the following hold on the live original PC call:

- It is an indexed triangle-list draw with base vertex, minimum vertex and start index all zero, and the existing original-draw geometry witness validates the live PC renderer, mesh, counts and buffers.
- There is exactly one registered live PC model/mesh owner for the draw and it is revalidated before upload.
- The original PC surface crosswalk and the full PC-to-Xbox mesh crosswalk select the same model, PC ordinal, Xbox ordinal, name hash, keys, classes and topology.
- The original PC factory witness and live material pointer/effect identity match the registered model class.
- The original PC material and route snapshots are both valid, stable across double reads, and have the same live effect/wrapper/ordinal.
- The authenticated authored-material catalog selects the same Xbox class and key.
- `GeometryArchive::UploadRigid` validates the exact Xbox source record, model/group/mesh/class/key/effect and topology, and rejects any non-zero bone palette.
- The live original PC mesh must independently expose a stable, structurally valid empty bone-palette array. That PC-side check is repeated immediately before the replacement draw; a skinned or ambiguous PC mesh remains on the original Draw path.
- The current original PC D3D9 vertex shader input declaration can be mapped to the source geometry without guessing ordinal semantics. A shader change invalidates the cache key.

Every required evidence bit is enforced by `Sm3RigidGeometryGate.h`. Unknown shaders, surfaces, classes, materials, skinned records, duplicate owners, missing crosswalks and any bounds/identity mismatch fall back to the original PC Draw.

## What is replaced

Only the rigid vertex/index geometry and matching D3D9 vertex declaration are replaced for the eligible Draw. The original PC vertex shader, pixel shader, effect, material constants, textures, render states, menu, camera and scene pipeline are retained. This does not yet replace Xbox-only shader effects or light/post-processing systems.

The replacement is surrounded by a `D3DSBT_ALL` state block. On successful state restoration, the caller receives the replacement draw result. If upload/draw is rejected, the caller performs the original Draw. If state restoration fails, the replacement is disabled and the current draw is aborted rather than submitted again with unknown D3D9 state.

## Resource lifetime

The D3D9 geometry cache is bounded to eight entries. It is keyed by device, full crosswalk pair and original vertex-shader digest. Cached VB/IB/declaration COM resources are detached before release, then cleared in a second pass to tolerate re-entrant device Release hooks. The cache is cleared before `IDirect3DDevice9::Release` and `Reset`, and can be lazily repopulated on a later eligible Draw.

## Validation boundary

The pure evidence-mask regression is compiled and run with GCC and Clang. This does not compile the complete x86 ASI, validate the retail executable's live vtables, or prove an in-game frame. No Windows/MSVC build, live scene replacement, visual acceptance, mission regression, device-loss test or sustained gameplay test has yet been performed. Keep this switch off until the original PC game is tested with a complete private resource generation.

## 2026-12-21 — draw-call admission hardening

The replacement boundary now receives a `RigidIndexedDrawContract` built from the actual
`DrawIndexedPrimitive` call arguments. The owner function independently rejects the
request unless it is indexed `D3DPT_TRIANGLELIST`, base vertex/min vertex/start index
are zero, and both triangle and vertex counts are nonzero. This repeats the admission
check immediately inside the rigid replacement path rather than relying only on its
current caller.

The regression now tests each rejected field independently as well as the existing
owner/material/source evidence mask. The portable test was compiled and executed with
GCC 14.2 and Clang 17 using C++20, `-O2 -Wall -Wextra -Werror -Wshadow -pedantic`.
Both passed. This is a portable source regression only: no Win32/MSVC x86 ASI build,
live D3D9 call, visual acceptance, device-loss test, or gameplay regression is claimed.
The experimental option remains off by default.
