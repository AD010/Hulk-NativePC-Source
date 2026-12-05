# Original view producer: ScreenUVTransform and MSAABlendTrickOffset

Previous 16-slot PC consumer union is not the producer census. Both
the original PC and USA executables write the two source global vectors
even when PC shaders do not consume them. PC 005c30ab..005c33e1
(822 bytes SHA256 0c2f9437f6aa530ca18bf4afd6cb8a214047ef9f006b77a31af1736589663c90)
reads view target +20 or +24, target width+4 and height+8, renderer+464
configuration pointer and byte+20. PC initialization 005c3765..005c379b
assigns ScreenUVTransform and MSAABlendTrickOffset lookup results at
888da0/888da4; PC calls 005c329f and 005c32b5 invoke the exact four-float
setter 005a33ed..005a3419. USA 82634ac0 selects target+20/+24 and
renderer+45c byte+20; 82634b4c..82634c5c (276 bytes SHA256
d69ca2cc0b6133b32543a833a71567e62cd1648d4129c0a3f54defc87ce34d95)
calculates both vectors. USA cache offsets +32/+36 correspond to those
names via original 82634f90..82635214 initializer, using lookup
825f8ba0, and original shared descriptor encodes slots 18/19.
Original USA constants: 82000428=1, 820005a0=0, 82000a44=0.5,
82000d24=-0.5, 82001228=2. For positive dimensions nonzero mode
doubles the UV scale and selects signed half-texel MSAA offsets.
Other source view parameters intentionally not admitted here.

Actual independent PPC instruction interpreter on the pinned original
mapped image (SHA aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29),
LLVM disassembly and binary32 rounding: 10000 cases, dimensions
1..8192, mode 0/1/2/255, boundary and real aspect ratios. Both GCC and
Clang strict C++20 -O2 -ffp-contract=off UBSan passed all 10000 exact
eight-lane comparisons and 100000 corrupt/invalid snapshot rejections.
Local source/test blobs 146358692dc2a924afab87601ffbbdcac3454607 and
daf964d29bf8a717c2d0de0efa6b00ade82fd421.
Fixture SHA256 3051f0491f7f39f477d5e0e3252daf3789e9a4bd5f16f8d473fe2851ba1fb2b2.

The existing ExecuteFromOriginalGlobal adapter requests these witnesses
only if the source pass needs them. Verify original PC producer, setter,
lookup code pins, exact stable bound RT0 COM identity, dimensions,
renderer/config pointers and mode, and both original CPU snapshots
against recovered values. No unconditional global-valid bit expansion;
mismatch leaves prior validity untouched, coverage rejects absent slots.
The D3D9 capture integration is not compiled on Windows or live-tested.
No new source pass admitted to the Draw hook. 434 USA passes reference
slots 18 or 19. Actual HSM3MAT1 union census: adding these two slots
to the 16 PC consumer slots reduces the number of passes with at least
one global float outside that union from 528 to 156 (372 fewer).
This is a static upper bound, not executable-pass coverage. Material,
light, skin, RT and other witnesses remain necessary. No resource
conversion or new destruction closure (181/818). No workflow change.
