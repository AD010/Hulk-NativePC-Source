# Rigid UV2 layout: five additional destruction models (326 direct closures unchanged)

Continue from the pinned 326-model-dependency candidate, whose 1643
mesh owner bank is admitted as direct generation 14. Do not substitute
the new private archive for generation 14; its exact pins differ.

Remaining model census at start: 833 missing model IDs. Ten models
had all material routes but failed the layout gate. The previous
48-byte native layout selector only allowed a single extra TEXCOORD1
with four ones and rejected any additional absent field. Inspection
of original matching source class 9c0bdd6e / native class bb1a407d
revealed a distinct 64-byte native declaration. Ten independent
original model IDs, one exact topology and same-name pair per ID,
all have this identical declaration and vertex values:
- source declaration 0200000c10060010100300142e05001c00050100,
  source stride 32, no palette;
- PC declaration 0200000c040300100305002003050130030502,
  PC stride 64, no palette;
- ordered position and index identity; native normal exactly source
  packed normal reversed byte order; UV0 within prior half-float
  quantization witness, finite; TEXCOORD1 four 0x3f800000 words;
  TEXCOORD2 four 0x00000000 words per vertex.
Other classes sharing this source declaration have both 48-byte
and 64-byte layouts and some differing original authored UV0 values.
No cross-class relaxation. The new rule is scoped to the exact
source/native class and declaration, requires independent original
same-name, exact-topology witnesses, and rejects any incompatible
observation in that family. An absent field in any other layout
remains rejected. This is a legacy PC compatibility candidate only.

Original PC registration 00596d4b..00596d5f associates ELastGenRigidShader
with LowOpaque (strings at 007fc248/007fc25c); vertex declaration loader
005d9f87..005da0a0 reads the packed offset, type, usage, usage-index
fields into D3D9 elements. Original SHADEREF LowOpaque has three
vertex programs: two identical depth programs (POSITION only), and
MainVS (POSITION, COLOR0, NORMAL0, TEXCOORD0). No TEXCOORD1/2 input
declaration in those exact three programs. This is a scoped shader
observation, not proof about every possible runtime consumer.
The original class-specific PC paired vertices, not invented defaults
or that observation alone, justify the new 64-byte serialized layout.

Two actual full replay invocations produced identical outputs and report.
Five added models, 101 meshes, 4021 vertices, 9150 ordered indices,
5 collision blocks, 322 primitives, 990 collision vertices, 596
offsets, 33 branches, 104 leaves, 46 ranges. Every new record reparsed,
material headers, original geometry, exact converted vertex bytes and
reversible physical footers checked. All earlier model/QuickData
entries, offsets, payload bytes and unrelated index groups unchanged.
All 25 breakable unit tests passed, five new, including negative-zero,
wrong lane, wrong layout, class, palette and independent pair checks.

Five records now each lack only their corresponding intact model:
0367dbe3 -> e158a30e; 349f61a8 -> 94cfbf50;
7957c0a3 -> 7ac1de7c; 92fd542b -> 8fb44080;
b20b1306 -> 0dc6eeea. All five intact models have Metal material
body with authored RGB (1,1,1), gloss 11, specular 12, texture IDs
1476824187,2172646230,2224953880,1339321748. Exact source body
occurs 50 times, including 16 surfaces in original common model IDs.
The PC surfaces in those models often have different names and
different texture IDs (e.g. 964858110). Do not silently substitute
that PC texture, assume alias, or infer a general Metal route.
Four of the intact models additionally need the collision header
family with words 327957/3, not admitted by the earlier rule.
No newly closed record; 326/818, 492 remaining, missing model IDs
833 -> 828. Five other layout-only models remain rejected.

Private outputs:
- MODELS.ARC 42655776 bytes SHA256 0b0fe9610b0b91524db8385cd5c3a55767853945ba5b2db9fa8a90599c62cb9f
- index.ind 389664 bytes SHA256 70ed403646d4ff213d9c6f5800af0712f59607791ae93ccada9723caed4b7160
- QUICKDAT.ARC identical to generation14, no new records
- report.json SHA256 a1a7abfa9bca42c3909bb8189da9e10a162b8aa0a80ca0c161537f118d3633ad
- reproduce_326_uv2.py SHA256 65821214832bd7723fb9a2811596573486d17d4470a59e03a15c1f668ed47340
Tested helper/test blobs 2a2190d3e213b42e9c910c12d98899e0566a59f4 and
d256ca9e78d262f215b6ecfc1caf0a1b03b26d12. Canonical old model staging
CLI not changed; private replay saved separately. No new bank for five
additional models, no Win32 build, actual Draw or game physics proof,
workflow or ZIP. Generation14 stays pinned to exact 326/OWN7.
