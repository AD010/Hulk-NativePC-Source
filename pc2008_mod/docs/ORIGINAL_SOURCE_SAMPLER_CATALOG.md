# Original USA pixel sampler defaults and per-slot overrides

Recovered from pinned original mapped USA image, original index,
SHADEREF and authenticated HSM3MAT1. No original archive extraction.
Original 825f7f28..825f8044 reads IHH5B into pass+4c..58.
825f84c0 and 825f8608 select original one-based pass, store zero-based
ordinal, reset cached sampler rows and read four-byte entries at
effect+0xc4, start pass+0x50 (u16), count pass+0x57 (u8).
Entry byte0 masks register with 0x7f, byte1 selects preset in
82675e00, bytes2/3 go to address setter 82675ea0, W argument 0.
Original preset table 82e30120: seven four-word rows; all seven exact
values verified from source. 825f6d20 writes word2 with bit31 set;
one direct call site 8266a75c passes preset6 (indirect calls not
excluded). 825f6d38/58 set texture owner or raw texture fallback
independently, preserving word2. 825f9d48 pixel texture upload selects
owner+0x14 or raw fallback at slot+4, then calls 82675e00 only if
slot+8 word bit31 is set, using low31 as preset. Unflagged nonzero
lower bits do not override. Vertex texture consumer 825f888c..825f88ec
does not apply this pixel preset override. No guest pointer is used
as a native pointer.

Independent full source archive parser consumes all 233 ShaderEffect
records, verifies effect IDs and complete extents and exact code pins.
Every one of 2597 source passes checked against HSM3MAT1 pixel sampler
routes: 4419 records, no duplicates or mismatches; 1292 passes empty.
3994 material group, 364 light group, 61 global group uses; one
separate VS texture route not included in pixel defaults. Default
presets observed 0/1/3; U/V raw enum values 0/1. Catalog keeps source
states, not D3D9 enum values. Do not copy raw Xbox address enums
to SetSamplerState. Xenos fetch instructions may override filtering.
The original PC filter preset table at 85d390 maps to D3D9 states,
but does not prove equivalence of every source filter or address mode.
No final native effective fetch-state translation claimed.

HSM3SSP1 59248 bytes SHA256
b369a622b617e155c74f32fba6ff7892db0fe8cfa33fe81c04f3a086a12faabf.
Two independent full replays identical. Native C++20 catalog
cross-checks every pass mask against authenticated MAT1. Resolver
requires typed, known draw-time source word2 for each used source
slot; rejects missing, invalid, out-of-range and overlapping routes
transactionally. Defaults and overrides kept in source enum space.
Do not mark initial zero memory as a live override witness.

GCC/Clang strict warnings UBSan tested actual original bank and
deterministic public synthetic corpus: 2597 passes, 4419 defaults,
30933 valid override cases, 4419 missing witnesses, 4419 invalid
preset cases, 4419 invalid register mutations per run.
Local harness used verbatim MaterialRuns parser/class from current
GitHub header (prefix checked exactly, remaining float helpers unused).
Public CMake test runs synthetic case without args; private actual
test accepts MAT1 and SSP1 paths. NativeShaderBank explicit
OpenSourceSamplerCatalog authenticates bank, ResolveSourcePixelSamplers
exposes recovered source plan, clears catalog on MAT1 or shader bank
replacement. Not yet called by live Draw, no D3D9 state synthesis,
Win32 compilation or gameplay verification. No new destruction
closure (336/818, 482 remaining, 814 missing models); no generation16,
workflow or ZIP changes. Parallel original decoder/pool work preserved.
