# Original source texture slot types and owned setter semantics

Continues 9374eb808f0f8a78e43f6974d1ba65fdcdfb86f2. Reuses the
pinned original USA ShaderEffects/index/MAT1 and mapped executable.
No original asset extraction. Original PPC 825f6d20..825f6d74:
the wrapper+8 points to 16-byte slots, encoded index low 10 bits.
825f6d38 stores owner in word0 and clears word1; 825f6d58 clears
word0 and stores direct reference in word1; 825f6d20 sets word2
to preset OR bit31. None of these write word3; binding changes
preserve word2. The original consumer 825f9d48 chooses owner+14h
or direct reference, independently applies flagged preset.
Opaque source tokens are not PC pointers. Source-side state here
is explicitly created/owned, never inferred from an existing
retail PC material, and does not replace the live Draw.

The direct call 8266a75c is inside 8266a6f8..8266a768;
the surrounding original 8266a5a0..8266a5fc constructor names
EParticleShaderMotionBlur. All three code regions pinned. The
call passes preset6; no assertion that all indirect callers are
known, nor that Metal/Plastic slots receive the same override.
No MotionBlur effect in this exact archived 233-effect corpus.

Independent complete record traversal found 699 group layouts,
3976 typed texture fields: 3029 global type 100a, 696 serialized
material type 2a, 18 dynamic material type 102a, 233 lighting
type 4a. Exact slot extent, type, name and route checked against
MAT1 across all 2597 passes. 4420 VS/PS texture uses, 4419 pixel.
Two archived effects (ToneMap and Shared) have no passes.
HSM3TSL1.bin 61712 bytes SHA256
5ea8691580e4530d8cf833408fe3d974a669caa043a24935a3593c9f320b01ac.
Two complete generation outputs identical.

C++20 SourceTextureSlotCatalog parses the exact layouts and
cross-checks MAT1. OwnedSourceTextureBlock implements bounded
original setters with type checks; newly initialized source-owned
blocks use the verified source allocator zero-fill. Unknown or
nontexture fields cannot become sampler witnesses. Serialized
authored ID is tracked separately from the resolver's opaque
owner token. Generic owner/direct writes revoke the ID; preset
writes retain it. Initialization validates the complete authored
texture set and is transactional. NativeShaderBank authenticates
the private catalog, invalidates it when material/base ABI changes,
initializes explicitly owned material slots from the authenticated
WIR2 record, and validates exact texture bindings before deriving
sampler fields. The experimental authored archive path accepts
an optional owned-state argument; rejects conflicting raw/owned
arguments and missing/mutated authored IDs. External texture
identity, actual resolver, dynamic producers and Draw ownership
remain independent requirements. No live game hook calls this
new path; previously used paths are unchanged.

Portable actual corpus GCC/Clang -O2 strict warnings UBSan:
3976 typed fields and corrupt type mutations rejected;
42357 authored texture IDs resolved through simulated distinct
tokens (not real D3D9 allocation), 2597 source plans, 2333 simple
plans, 4419 preset override routes, 1181 representative authored
binding plans. Generic owner/direct writes and invalid type/
preset mutations tested. Public CTest without arguments runs
small setter regression; actual bank tests require five private
files MAT1, TSL1, WIR2, SSP1, SFP1. Harness uses exact prior
MaterialRuns parser and CRC helper, not full Windows headers.
No full Win32 compile, game execution, new destruction closure,
shader replacement, ZIP, workflow or resource generation change.
336/818 remains 482 missing records and 814 missing models.
Parallel native animation allocator work preserved.
