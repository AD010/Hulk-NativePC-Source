# Cross-group source texture owner coherence

Recovered the exact saved generation 16 archives and OWN9/report from
the private library after local working directories were unavailable.
SHA256 verified all five files against the previous private checkpoint.
Previous external identity test rerun on actual MAT1/TSL1: 2597
passes, 417 external-textured passes, 425 routes, 11622 rejected
mutations. Source and private Git histories remain intact.

Prior typed source setter 825f6d38 stores a single source owner,
and original consumer 825f9d48 resolves owner+14h. One identical
owner token in a source block cannot denote two distinct authored
resource IDs. SetResolvedAuthoredOwner now rejects that conflict
before mutating the block, preserving previous valid state. Same
owner and same resource ID remain legal. No assertion that different
owners cannot resolve to the same ID. Original opaque owner tokens
are never dereferenced by this native implementation.

VerifyOwnedMaterialTextureCoherence checks each used authored slot's
original ID, descriptor and source reference against the actual
acquired material texture. Repeated owner references within a pass
must agree in ID, source sign and native object. A reference shared
with an external witness must agree in native object and source
sign; signed material cannot be equated with a linear/PWL external
witness. Existing VerifyOwnedExternalTextures remains responsible
for verifying exact external routes. New check runs after material
archive acquisition and before applying textures/executing shader,
only on the experimental owned-source path. No game Draw hook
added. No claim that a caller's opaque token has actual provenance.

Portable C++20 GCC and Clang -O2 -Wall -Wextra -Werror UBSan:
actual original MAT1, TSL1 and WIR2 (SHA-verified private corpus),
11622 records,42357 authored resolutions,8465 deliberately
contradictory owner-alias initializations rejected;209624 covered
material/pass combinations,270399 used material slots,
154290 synthetic cross-group pointer/sign mutations rejected per
compiler. Covered combinations exclude passes requiring a material
texture without an authored field. Test parses WIR2 independently,
uses simulated native identity/sign and hypothetical external reuse;
not D3D9 execution or external provenance. Public no-arg CTest
exercises small regression including transactional failed setter,
same ID alias, wrong native identity, sign and direct rebinding.
Actual Win32 adapter and game not compiled/tested here.

No new destruction closure: 336/818,482 records,814 missing models.
Generation16/OWN9 unchanged, no extraction, workflow or ZIP change.
Parallel native decomp preserved.
