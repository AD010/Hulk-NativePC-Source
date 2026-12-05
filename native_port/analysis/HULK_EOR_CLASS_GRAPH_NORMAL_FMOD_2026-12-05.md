# EoR original class hierarchy, normal vertex ABI and FMOD trace continuation

## Scope and evidence

Continues the earlier dual-platform VM registry work and the tested
Windows Release #338 (ba69ee1f0621ea863ecee9d7bd4237c1e7238b2d).
No workflow or previously delivered ZIP was changed.

The two original executables were obtained again and SHA-256 verified.
The USA mapped image was restored byte-for-byte to the prior authenticated
digest aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
All numbers below describe the reviewed factory callsite forms, NOT
coverage of all code or every possible runtime class.

## Original EoR class factory hierarchy

The confirmed PC initializer is 006055a0. It stores the last stack argument (base metadata) at +0x18,
with self normalized to null. USA initializer 826c35c0 receives base
metadata in r9. Extract the arguments from the previously witnessed
contiguous setup, independently on each architecture. Resolve parents
against metadata addresses, never by guessing from class names.

| Metric | PC | USA |
|---|---:|---:|
| Named factory descriptors | 339 | 715 |
| Resolved nonroot base pointers | 338 | 714 |
| Root descriptors | 1 | 1 |
| Unresolved base pointers in examined set | 0 | 0 |
| Cycles | 0 | 0 |

337 shared names have matching registered base class (including the root);
2 PC-only and 378 USA-only names are present in these examined sets.
The sole root is EStorable on both platforms. PC-only entries in this
scan: EAutoShaderData2Low and ETextureRenderData. This does not prove
their absence from every USA runtime registration path.

Examples of actual matched parents:
- EIBruce -> EIKaiju -> EInstance -> EInstanceInterfaces -> EObserver.
- EIUIManager, EIUIWidget, EIMissionControl and EBombObject -> EInstance.
- ERShaderEffect and ERObject -> EResource -> EStorable.

Reproducible private scanner:
AD010/hulk-cloud efdfab48a432a0f03f2bfc0b6d5033ce17b5b0c1,
research/2026-12-04/pc_usa_vm/class_inheritance_audit.py.
The exact committed blob c19d7e459332a3514ccf5cd261baeff2c32c561a was
executed locally against the authenticated PC and USA images. It produced
717 metadata-only CSV rows and matched the independent first scan.
The graph does NOT recover vtable slot ownership, multiple inheritance
adjustments, object sizes, native layouts or all method bodies.

## First rejected complex original frame

Private run-338-ba69ee1f0621-attempt-1.json: the first rejected complex
16:10 frame sequence 94 contains 489 Draw calls and 624 commands; no
dropped draws or commands. Reason: Unverified transient normal/tangent
bit representation. The archived report lacks the exact offending
vertex element, so it cannot prove which particular type was rejected.

Independent original USA image evidence: static declaration at
8206af98 has six elements and a terminator at 8206afe0. NORMAL0 at
offset 16 is packed type 002a23b9 (FLOAT3). Next color is at offset 28.
The complete declaration extends through two FLOAT2 UVs ending at 48.
The original code at 8263aed8..8263aee4 and 8263b040..8263b04c passes
this declaration address in r3 to 828746f8 and stores its return value
in object+0x4d8. This is evidence of real source usage, not a guessed
normal encoding from another game's renderer.

The authenticated 5194-program SPIR-V bank was scanned. Of its VS
modules, 977 have NORMAL0 (location 1) uint4 input with a direct
load-to-float4 OpBitcast witness; 666 have the analogous location 2.
The existing scalar producer wrongly restricts the former input to
SNORM8 even when the original declaration is FLOAT3. Permit only
the verified NORMAL0 FLOAT3 addition; retain the existing x,y,z,1
expansion, bounds checks, finite checks and bit-preserving float4
upload. Unverified tangent FLOAT3 and other packed formats are
still rejected. Log exact location, type, component count and
stream metadata for any remaining normal/tangent rejection.

Runtime change 74a555195d45b24431be315f2d4e16ecb67a4e95.
Exact committed runtime compaction header, host layout header and
regression were reconstructed locally and git blob hashes matched.
GCC C++20 strict warnings and Clang C++20 ASan/UBSan both passed;
includes 10,000 compaction trials and positive/negative format cases.
A separate native attribute decoder regression was added for the
48-byte declaration, but its full Windows test was not run locally.
No claim of complete game frame or NVIDIA hardware validation.

## Original FMOD trace codegen

Release #338 also reported Duplicate function prologue while retaining
original playback. The parser formerly failed to recognize other
DEFINE_REX_FUNC symbols as boundaries and recorded unrelated prologues.
It now scopes analysis to the two verified FMOD addresses and recognizes
all macro function boundaries. Genuine duplicate target prologues and
cross-function translated operands remain rejected. This addresses a
demonstrable parser defect, not proof that the actual old codegen
contained a particular alias.

Change ba78c88757d4d99344589d7be64bf6c1337e755f.
The exact two committed Python files were locally verified by git blob
hash and all five unittest cases passed. The actual regenerated PPC
translation, trace installation, audio playback and mixer remain to
be verified on Windows.

## Remaining acceptance

A new Windows Release is required to validate the changed renderer
against the original complex frame. No new Release was started and
no claim is made that saves, menu, Havok, audio, full native C++ or
removal of ReXGlue/PPC are complete. Preserve the existing #338 ZIP.
