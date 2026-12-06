# Authenticated original destruction stages: source-only geometry selection

Continue exact generation17, 338/818 direct dependency closures, no
new original extraction or speculative legacy material mappings.
All 818 typed source QDs contain 1709 ordered stages and 1564 unique
nonzero model IDs; 54 stages have no model, 88 no Havok ID, and four
source model IDs have no rendered geometry. Every source stage's
model/Havok references agree with the typed QD dependency traversal.
All 812 missing models have exact original GIX1 geometry ranges:
4275 unique meshes, 29 with bone palettes. This is geometry coverage,
not a count of newly converted native PC models.

Important distinction: only 228 of the 338 direct-closed records in
generation17 are byte-identical to the original source converted to
little endian. The remaining 110 retain existing PC QDs. Direct ID
closure is not source behavior equivalence. None of the 480 blocked
source records are byte-identical in the generation17 QD archive.

HSM3BST1 is a private SHA-pinned directory of original QD identities,
canonical pre-relocation record identities, ordered stage fields
(model, Havok, instance, main/disabled submodel) and exact original
model SHA/geometry ranges. It never substitutes PC material IDs.
The source generator uses the existing typed codec/roundtrip and
authenticated index/archive/schema/GIX1 pins. Actual pure build
was run twice on the retained verified source corpus, byte-identical
catalog and canonical fixture. The standalone CLI's full invocation
was not run in this environment; no new data extraction.

SourceBreakableStageCatalog validates the complete range structure
and matches every stage's source model digest and exact GIX1 range.
Resolve requires the actual canonical serialized QD bytes, verifies
stage extent/fields and digest, then returns the original geometry
range. Unknown ordinal, modified fields, truncated records and
incorrect digests fail closed; parse is transactional. A model-less
stage returns an empty range, not an inferred model. It does not
infer active groups from main/disabled submodel, live stage ownership
or physics behavior.

GeometryArchive exposes explicit OpenBreakableStages, ResolveSourceStage,
UploadSourceRigid. The latter selects a SHA-authenticated source
mesh without requiring a PC/USA mesh pair, checks material surface,
class/key/effect and actual geometry payload, rejects palette meshes,
and delegates to the existing D3D9 geometry upload. No default
activation or live Draw hook added. Caller still must prove actual
stage/group selection, material/pass/shader/render state. No
skinned producer or physics runtime integration added.

Portable C++20 actual corpus regression: GCC 14.2 and Clang 17,
-O2 -Wall -Wextra -Werror -fsanitize=undefined, OpenSSL SHA256.
818 records, 1709 stages, 7913 mesh references including repeated
stages, 106 skinned references, 5872 rejected mutations per compiler.
Includes all corrupt geometry counts, altered source stage model
fields, invalid stage ordinal, altered QD digest and truncation.
Public no-argument regression also covers synthetic canonical record
structure. Existing GIX1 parser byte-identical to repository; the
local saved GeometryView header has different formatting/implementation
revision than current repo, only its unchanged endian helpers are
used by the stage test. Complete Win32 adapter not compiled or run.

Private HSM3BST1.bin 174840 bytes SHA256
8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538.
Canonical original-derived fixture 505220 bytes SHA256
9a82e669a4735bc5b7696d05e592c8b888b3f8b1ac2ebeb80f564b7c53fa8015.
Both are private, not published in git. No new model ARC conversion,
resource generation, installation, release/workflow or ZIP change.
Still 338/818 direct dependencies, 480 blocked records, 812 models.
