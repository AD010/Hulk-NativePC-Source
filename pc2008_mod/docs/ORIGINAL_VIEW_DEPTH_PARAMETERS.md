# Original view depth producer: NearFar and ProjDepth

Pinned USA mapped image aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29
and PC executable 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
Original USA arithmetic 82634ae0..82634b40 SHA256
7b07d9f54dd049aa370bc211882d6695dfb5829fa0df6cd3e79c2e7cb701eeee.
Source reads view+110/+114 for NearFar and +98/+a8 for ProjDepth.
NearFar = (near,far,round32(far-near),round32(1/delta)).
ProjDepth = (a,b,round32(1/b),round32(reciprocal*a)).
The original PC x87 producer at 005c30dc..005c316b uses direct
division for the final projection lane, not reciprocal multiplication.
PC original parameter cache lookup at 005c37d3..005c3804 assigns
NearFar/ProjDepth and source common descriptor slots 15/16.
Recover actual arithmetic; never substitute invented camera values.

Actual local test: independent Python interpreter of the original PPC
arithmetic words (decoded operands, rational arithmetic rounded to
binary32) and independent mathematical PC higher-precision model.
10000 positive near/far and signed projection coefficient cases; 4103
differ between the PC model and USA output in one or more bits.
GCC and Clang C++20 -O2 -ffp-contract=off strict warnings, UBSan:
10000 exact eight-lane comparisons and 120000 rejection tests each.
Fixture 640004 bytes SHA256 e39e4eaec53ed5115e9cd8232c11171569c4c75d94dfb712313889834ad7986d.
Portable header/test Git blobs 32b5c1b9f4fe508851c3e96db702ea8d084923bf
and da8e1d3cb0285bef5c58562e62083dbb3dcb0aff.

Existing original global adapter requests translated depth only when
source pass consumes slots 15/16. Original PC producer, setter and
lookup code pins; stable original CPU snapshots, validate PC vector
algebra, translate using source arithmetic. Does not overwrite an
already witnessed conflicting slot. This does not independently
identify the live view object or establish original render target
semantics. No actual x87 instruction execution was tested: PC model
uses rational arithmetic, with the reader accepting the two bounded
subtraction precision variants. Other x87 rounding cases may reject.
No Windows build, new live Draw route, or gameplay validation.
Static HSM3MAT1 shortfall after the prior view-screen recovery:
156 -> 129 passes with group0 float requirements outside the
candidate producer union; 27 fewer, NOT executable pass coverage.
No new model or archive conversion; 181/818 destruction closure
unchanged. No workflow or profile changes.
