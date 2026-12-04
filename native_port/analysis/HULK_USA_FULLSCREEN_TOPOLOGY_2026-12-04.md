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
