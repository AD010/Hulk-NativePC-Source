# USA fullscreen geometry topology — 2026-12-04
Private original XEX SHA-256 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0.
Run #320 ac5ba0bb67c4: all four cases reject command 530, color not
initialized. Earlier exact run #318 proves its preceding Draw 466:
0x8288df30, LR 0x8268bfe4, r4=6, r5=0, r6=4, effect 0x5924d8a1.
Original function 0x8268bf98 binds owner+3120 declaration and owner+3152
stream; calls 0x826762c0 with topology 6 and two primitives. The original
XDK entry 0x8288df30 places r4-derived low six bits in the draw packet
(0x8288e1b8..0x8288e224). This is the GPU topology enumeration, not
desktop D3D9 D3DPRIMITIVETYPE.
Original initialization 0x8268b908 allocates 80 bytes at 0x8268bbec,
writes four 20-byte position/UV records at 0x8268bc0c..0x8268bcb4,
and initializes declaration owner+3120 at 0x8268bcfc.
Constants read from original mapped image 0x820005d0=-1,
0x82000428=1, 0x820005a0=0. Position order:
top left, top right, bottom left, bottom right. XYZ, two UV components.
Source also initializes the second quad storage at owner+3196.
The runtime previously expanded raw primitive 6 as a triangle fan,
giving (0,1,2),(0,2,3). Those triangles share an exterior edge;
they do not cover the rectangle. Correct Xenos strip expansion
(0,1,2),(2,1,3) shares the diagonal. Xenos primitive 5 is fan.
Reference: https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/xenos.h
This agrees independently with the original PPC writer and packet.
Correct transient, archived nonindexed geometry verification and
buffered EFont expansion. Do not change Xbox archive-model topology
decoders, PC D3D9 enums, inline quad-list 13, shader or Resolve admission.
Retain all actual Draw identity and source bounds checks. Existing
source regressions previously encoded the erroneous fan assumption;
they now assert strip winding and reject the prior wrong sequence.
This is a confirmed topology defect, not a guarantee that the complete
frame or later material pipeline will be accepted. Windows game QA
still required; no workflow or game assets changed.

## Follow-up: native topology count/position ownership

Original EoR wrappers 0x826762c0..0x826762e4 and
0x82676400..0x82676440 independently load the same BE table
at 0x820252d8, with eight bytes per primitive. Both compute
scale * primitive_count + bias before transferring to 0x8288df30.
The table entries for 4,5,6,13 are (3,0),(1,2),(1,2),(4,0).
Entry 8 is (3,0); it is NOT evidence that a RECTLIST is an ordinary
triangle. Retain the existing rejection until its fourth-vertex
and interpolation semantics are recovered. The native implementation
checks zero, divisibility and arithmetic overflow; it does not reproduce
PPC wraparound on malformed counts. All three native geometry producers
now use one source-index mapping. Quad-list ordering remains the prior
existing verified path, not a new inference from the count table.

Independent source review found the generic transient decoder matched
buffer snapshots to the recorded binding but did not recheck the active
owner for every shader-required vertex stream. The coarse frame gate
only promises one valid declared stream (other declaration elements
may be unused). Preserve that coarse gate and require current ownership
for each actually consumed stream, and for the indexed draw's IB.
Do not allow a stale secondary stream to pass merely because slot zero
is valid. This is a source consistency defect; no claim that #320
contained a stale secondary stream.

## Follow-up: physical target and source ABI audit

The same pinned mapped USA image (SHA-256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29)
was inspected again. A third table-based wrapper, 0x82676288..0x826762b8,
computes the same count from r4/r6 and tail-calls indexed Draw 0x8288e318.
Its observed direct branches are 0x826676a4 and 0x8266fa5c (primitive 4).
The nonindexed tail wrapper has three direct branches at 0x82667714
(primitive 1), 0x8267071c (primitive 6), and 0x8268bfe0 (primitive 6).
The latter two use the original strip topology, consistent with the
previous fix. The immediate wrapper 0x826762e8 stores the actual r4, r5,
r6 at +28,+32,+36; 0x82676328 resets primitive to 9 and count to zero after
EndVertices. Fourteen direct branches to the immediate wrapper were
located; indirect/vtable dispatch is not exhausted. No new evidence
supports treating RECTLIST (8) as ordinary triangle-list geometry.

Resolve 0x828897f8 at 0x82889818 masks the low three flag bits. At
0x82889844..0x82889860 it reads device+12456 for selector 4, otherwise
(device + 4*(3110+selector)). This corroborates the existing color/depth
owner capture. The surface sample field is the low two bits of BE16
at object+24. The source auto-selects flags 0x10,0x50,0x70 for encodings
0,1,2 at 0x82889864..0x82889888 when no sample-selection flags are supplied.
This is evidence about the original ABI, not a new implementation of
unsupported explicit Resolve variants.

The host offscreen size check formerly rejected an authenticated half-screen
4x sample relayout at native resolutions even though image allocation
already used half the physical output. The allocation, Draw preflight and
partial Clear proofs now share the same physical sample lattice. Independent
postprocess/shadow surfaces remain original-sized. The shader-based depth
and stencil relayout also no longer mistakes the source/destination native
packed depth formats for a required bitwise-copy match. D24S8 and D32S8
expose the same float/uint aspect ABI; each view uses its source format,
each PSO its destination format. This keeps the preexisting D32 precision
fallback, not exact D24 bit equivalence. Ordinary image-copy/Resolve rules
are unchanged. CPU grid regressions passed; mixed-format GPU execution and
Windows gameplay still require the sole Release workflow.

## Original fullscreen color proof with FragDepth

Private exact #318 writer trace: draw 465, command 521, effect
0x4eb3ed3c, original fragment module has an SV_Target0 float4 output
and FragDepth, with a conditional alpha discard. Original fixed state
RB_DEPTHCONTROL=0x00700776: stencil disabled, depth enabled, write
enabled, compare ALWAYS. RB_COLOR_MASK=0x0000000f; original blend
control=0x00010001; source color extent 1280x720. Subsequent draw 466
uses depth control 0x00700770 (depth disabled), and the shared original
clip-preserving VS. The initial #320 rejection is later, at Resolve 530;
this additional proof is not claimed to be the cause of that failure.

The existing coverage analyzer categorically rejected fragment builtins,
including FragDepth. Add an explicit caller opt-in only after the existing
OriginalFullColorOverwriteState proof of nonrejecting depth/stencil,
full mask, no destination-dependent blending, no raster discard and
single-sample coverage. Permit exactly one float32 Output FragDepth
with DepthReplacing on the actual entry. Continue to reject SampleMask,
other builtins, possible discard/demote and unproved color stores.
No shader bytecode modification, no depth initialization inference,
no change to target owner or actual Draw checks. Add positive/negative
synthetic proof regressions. This covers an observed source program
interface, but actual AOT SPIR-V and integrated Windows/GPU tests are
still required before claiming a rendered frame.
