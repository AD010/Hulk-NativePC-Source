# PC ↔ Xbox 360 asset compatibility matrix
**Evidence snapshot: 2026-12-26.** These are measured findings from prior archive/index analyses, not a ready-made conversion patch.

## Index-level inventory

| Resource class | PC | Xbox 360 | Shared IDs | Xbox-only |
|---|---:|---:|---:|---:|
| Models | 1,823 | 4,174 | 1,197 | 2,977 |
| Animations | 1,994 | 2,015 | 1,991 | 24 |
| QDMetadatas | 594 | 614 | 592 | 22 |
| QuickDatas | 2,338 | 3,364 | 2,245 | 1,119 |
| Sounds | 1,439 | 1,507 | 1,433 | 74 |
| WaveBanks | 385 | 387 | 333 | 54 |
| Textures | 1,365 | 6,669 | 729 | 5,940 |
| TexStreams | 0 | 5,836 | 0 | 5,836 |
| ShaderEffects | 36 | 233 | 7 | 226 |
| Havoks | 465 | 1,582 | 321 | 1,261 |
| Objects | 2,444 | 3,938 | 1,866 | 2,072 |

Shared ID means matching resource name/hash key, not byte compatibility.

## Concrete archive-pair measurements

| Pair | PC bytes | Xbox 360 bytes | What was established |
|---|---:|---:|---|
| MODELS | 34,301,152 | 157,919,776 | Index-compatible source pair, different payload structure |
| QDMETADA | 325,472 | 336,864 | 589/592 common entries have equal sizes but different bytes |
| SOUNDS | 17,850,016 | 19,292,000 | 0/1,433 common entries are byte-identical |
| WAVEBANK | 91,481,472 | 69,570,528 | PC archive is larger; archive size cannot identify platform |

Animations and QuickDatas pairs examined in an earlier sample were not confirmed as valid PC/index matches; do not insert Xbox versions under the PC index without proving the pair.

For every confirmed archive/index pair, the first little-endian 32-bit archive field equalled the maximum end offset of indexed entries in that archive.

## Model compatibility

- 1,197 shared model IDs have matching names.
- 0/1,197 shared model payloads are byte-for-byte identical.
- All 1,197 examined model headers begin with a differing endian representation: PC 01 00, Xbox 00 01.
- In those 1,197 shared models, 63 have equal packed sizes, 487 Xbox payloads are larger and 647 PC payloads are larger.
- Across the full index comparison, Xbox has 2,977 model IDs not present in the PC index.

Conclusion: a hash/name match is only a locator. Every resource class needs a parser and explicit conversion/validation.

## Dataset and shader metadata

The measured _app_, _engine_ and _shader_effects_ entries also differ in packed size and format:
- PC uses little-endian record fields; Xbox uses big-endian fields in the examined records.
- Texture identifier prefixes differ: PC TXFL, Xbox LFXT.
- PC metadata exposes shader model 2.0; Xbox shader metadata references shader model 3.0.
- The compared catalogs show 36 distinct PC effects and 233 Xbox 360 effects; seven IDs are shared.
- The Xbox _app_ decoder successfully processed 320 compressed blocks but left a 6,012-byte tail unresolved in that earlier analysis. Do not claim this particular resource was fully decoded based on that report.
- Some Xbox records are consecutive 64-KiB DEFLATE blocks with ZIP local-file headers, not a conventional single ZIP archive.

## Recommended conversion architecture

1. Keep the original PC ARC/IND file organization and resource-addressing contract.
2. Parse source PC and source Xbox indexes independently; normalize resource records into a typed intermediate representation with explicit source-platform/endian fields.
3. Use stable resource IDs only as cross-reference candidates; pair each ID with source format, payload digest, lengths and parser validation.
4. Implement class-specific conversion: model headers/mesh streams/indices/skin/bone declarations; animation graph and event records; QD metadata/quickdata; Havok and MOPP; texture metadata/mips/TexStreams; shader effect/pass/parameters/samplers.
5. Preserve unknown fields byte-for-byte where possible; reject unrecognized or ambiguous structures instead of guessing.
6. Rebuild ARC files with checked offsets/alignment and update one matching IND only after every entry resolves.
7. Validate round-trip extraction, parser invariants and resource reference closure. Then exercise actual PC EXE loaders and render complete scenes.

## Known PC2008 bridge state (Advance499)

- Advance499 is an experimental research checkpoint; not installable.
- Active retail ARC/ASI pins remain at Advance485.
- 2,574/2,597 VS candidates and 1,800/2,597 PS candidates accepted; 1,788 interface-screened pairs.
- Experimental SHADEREF generation contains 60 effects with original x86 loader roundtrip tests; some render-state mapping hypotheses and group2 remain open.
- 458/818 destruction graphs resolve dependencies; 360 remain blocked. 577 HD model IDs remain unresolved.
- No final single coherent ARC/IND package, no complete ASI update and no in-game test from Advance499.

## What not to do

- Do not copy MODELS.ARC from Xbox and point the PC index at it.
- Do not infer platform by archive size.
- Do not globally byte-swap an archive; endian treatment is field- and format-specific.
- Do not translate TXFL/LFXT by simple string replacement without proving owning metadata references.
- Do not call shader-count coverage or synthetic tests proof of correct GPU rendering.
- Do not promote experimental SHADEREF/ARC/IND or binary patches to the active PC retail package without a complete reference closure and game test.
