# PC / USA original executable and resource crosswalk continuation — 2026-12-04

Read-only work on the owner's exact original files. Continues
HULK_PC_USA_SETTINGS_CROSSWALK_2026-12-04.md, the save serializer witness,
and PC_EOR_WORLD_REVERSE_ENGINEERING_2026-12-03.md. No original binary,
instructions, proprietary payload or generated game code is published here.
No changes to runtime, compilation flags, hooks, or Release workflow.

## Authenticated inputs

- Original PC PE32/i386: 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
- USA XEX: 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0.
- Restored USA mapped image: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29 (21,594,112 bytes, identical to prior witness).
- The similarly named original default.xex in Library is PAL, not USA.
- Original PC and USA index SHA values remain those in audit_pc_world_witnesses.py.
- Latest PC bridge emissive index tested: c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2.
- USA .pdata: 34,183 records, 31,017 distinct aligned code starts. This is not a complete function count.
- PC: full linear x86 disassembly (GNU objdump). USA: targeted big-endian PPC disassembly via LLVM 19. Linear disassembly is not semantic decompilation.

## New VM crosswalk

The original 20-byte descriptor has name, code pointer, two signature
string pointers and a zero fifth word in this scan. Require all three
strings in the authenticated read-only data section; name must end
with underscore and input signature, and the resolved code address
must be in .text. USA .xidata entry veneers were recognized only by
the exact four-instruction r11/CTR branch pattern and sign-correct
address reconstruction. No guesses based on relative address proximity.

| Measure | Count |
|---|---:|
| PC descriptors / distinct names | 906 / 800 |
| USA descriptors / distinct names | 946 / 825 |
| Shared names | 784 |
| Single descriptor on each side, identical two signature strings | 712 |
| USA veneers resolved within those 712 | 566 |
| Pairs with independent code references on both sides | 81 |
| Shared names with multiplicity ambiguity | 72 |
| Additional candidate pairs bracketed by unique contiguous anchors | 71 (53 names) |
| PC-only / USA-only names in this scan | 16 / 41 |

PC references are immediate operands in decoded push/mov/lea;
USA references are adjacent lis/addi or lis/ori, allowing different
destination register. This is bounded static evidence, not execution.
The additional 71 pairs use an identical adjacent descriptor sequence
between two unique anchors, with no conflicting pairings; owner
registration and behavior must still be independently established.
The 712 name/signature pairs are also NOT 712 completed native functions.
Tests: known exact vibration and vertical-dead-zone descriptors matched;
pair descriptors unique; anchor candidates disjoint; mutation of a
descriptor's zero word rejected by the scanner.

Full private CSV files preserved in AD010/hulk-cloud commit
7c9290df9145f4eec2f30a846b569118a4f81e00 under
research/2026-12-04/pc_usa_vm/. Their Git blob IDs are
ebf5c1eee7c9ee89606d24702ff4dcba84cbe056 and
04d231a98816cb31675d8920775c714a93855413 respectively.
Keep ambiguous-owner candidates separate from the unique pairs.

## New original PC display settings reconstruction

| VM operation | Preferred PC VA |
|---|---|
| SetResolution_ii | 004d8ed0 |
| GetDefaultResolution_z | 004d8f50 |
| GetNextResolution_z | 004d8fe0 |
| GetPrevResolution_z | 004d9d70 |
| GetResolutionX_z / Y | 004d9030 / 004d9050 |
| Options_GetMouseSensitivity_z / SetMouseSensitivity_i | 004d8b00 / 004d8b20 |

The display mode predicate at 004d8e50 compares candidate and current
DEVMODE bits per pixel and frequency, requires unsigned width >= 640,
and tests width/height against exact stored double bounds
0.8888888955116272 and 1.7777777910232544. It is not a 4:3-only test;
16:10 is inside the original range. Candidate DEVMODE at 00872b18,
current at 00872a70, enumeration index at 00872be8. The actual IAT
slot 007cc220 is EnumDisplaySettingsA. GetNextResolution enumerates
forward, calls that predicate and restores the previous selection if
enumeration ends. GetPrevResolution has special handling of indices
0 and 1, with a forward fallback; do not replace with modular wrapping.

The SetResolution wrapper extracts two integers from VM arguments,
calls 00596b0d, which uses the real PC registry functions to store
ResX and ResY (DWORDs, HKCU Software\\The Incredible Hulk\\Video).
It does not call D3D9 Reset in this body. Persisting these values is
not evidence that the new video mode was applied live.

Mouse sensitivity wrappers call 00491d10 (getter) and tail-jump
00491cd0 (setter). Both traverse the owner at 00878160 virtual slot
+0xd4, resolve via global 00882f08 and property key 0x20000002,
then call the actual property getter/setter. Getter returns zero
if the lookup fails, setter does nothing in that case. Do not infer
a raw mouse sensitivity global or install a guessed memory hook.

## Original sky and tone-map operation crosswalk

| Operation | PC body | USA body |
|---|---|---|
| SetSkydomeEnabled_b | 004c3310 | 82303018 |
| ToneMap1SetLowResColor_fff | 004d7a70 | 8232c940 |
| ToneMap1Enable_b | 004df420 | 8232c970 |
| ToneMap1SetAlphaIntensity_f | 004d7ab0 | 8232c990 |
| ToneMap1GetAlphaIntensity_z | 004d7ae0 | 8232c9b0 |
| ToneMap2SetLowResColor_fff | 004d7b40 | 8232ca38 |
| ToneMap2Enable_b | 004d7b80 | 8232ca68 |
| ToneMap2SetAlphaIntensity_f | 004d7bb0 | 8232ca88 |
| ToneMap2GetAlphaIntensity_z | 004d7be0 | 8232caa8 |

SetSkydomeEnabled writes a single byte from VM argument +12 to
00871abc (PC) / 82e539e0 (USA). It does not create a sky manager.
ToneMap1 and ToneMap2 wrappers use owner-relative offsets +0x11c/+0x130
on PC, +0x130/+0x144 on USA. Both low-resolution color helpers write
three floats at +4/+8/+12: PC 004c12e0; USA 822fd218. PC alpha setter
004c1420 clamps to [0,1] and, if owner +0x10 exists, calls 004c0f40
with color and alpha (alpha is zero when disabled; otherwise positive
alpha is multiplied by stored double 0.4000000059604645). PC getter
004c14b0 reads owner+0xfc or zero. USA alpha helpers resolve to
822fd388 and 822fd400; they clamp using original float constants
0 and 1, and access the effect through property key 0xAD70A67D
when owner +0x10 exists. USA enable helper resolves to 822fd368
and passes key 0x6FBC459E. Do not assume PC alpha implementation is
byte-for-byte equivalent to USA, or mistake an original VM setter
for a complete shader/render pass. Runtime application unverified.

## Original resources and bridge index comparison

All 26 groups parsed with the existing index layout (52 alternating
name/record sections, 53 offsets), checked bounds, exact entry sizes
and unique IDs per group. The following is index evidence, NOT payload
conversion or game acceptance.

| Group | PC original | USA original | Latest PC bridge | USA IDs missing in that PC bridge group |
|---|---:|---:|---:|---:|
| Models | 1823 | 4174 | 2117 | 2683 |
| Objects | 2444 | 3938 | 2444 | 2072 |
| Datasets | 995 | 1114 | 995 | 191 |
| QuickDatas | 2338 | 3364 | 2353 | 1104 |
| Havoks | 465 | 1582 | 1726 | 0 |
| HavokMopps | 360 | 1018 | 1258 | 0 |
| Textures | 1365 | 6669 | 7305 | 0 |
| TexStreams | 0 | 5836 | 0 | 5836 |
| ShaderEffects | 36 | 233 | 36 | 226 |
| All groups | 15054 | 33347 | 23683 | 12155 |

Original PC/USA share 12,563 group+ID pairs, of which 7,547 differ in
payload size and only 32 have identical index triples. Latest bridge
retains all 15,054 original PC group+IDs and adds 8,629. It matches
21,192 USA group+IDs. Missing TexStreams IDs in the native PC index
are not automatically missing textures: the PC format may incorporate
them differently. All USA Havok/HavokMopp/Texture IDs present is not
proof of correct payloads. Alternative USA index generation
ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d
still differs in 1849 Animation, 32 Dataset and 2369 QuickData index
triples versus the pinned generation; never mix them.

## Next evidence boundaries

Resolve owners of repeated VM names, recover original function bodies and
call graphs, use the existing archive-specific typed codecs and prioritize
missing model/object/shader-effect payloads without assuming a shared ID
implies compatible layout. Preserve original global initialization and
indirect-call ownership. The original binaries are stripped; exact
developer source, types and names cannot be guaranteed recoverable.
No complete semantic decompilation, complete resource conversion,
Windows Release build or in-game verification is claimed in this pass.
