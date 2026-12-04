# Original USA RECTLIST and alternate pass setter — 2026-12-04

Reused the existing extracted mapped image and PC EXE. Verified SHA-256:
USA mapped aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29;
PC 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.

Original BE count table 0x820252d8, topology 8 at 0x82025318: (3,0).
Thus the original wrapper passes three input vertices per rectangle.
This alone does not establish the Xenos scan conversion rules.
The independent Xenia Vulkan implementation, commit
95a5c3ee250f80c3b9d139658649d9ffb6db3eec,
src/xenia/gpu/vulkan/vulkan_pipeline_cache.cc, rectangle geometry
stage at lines 1406–1670, selects a cyclic order from the longest
clip XY edge (not XY/W), emits the original three post-VS exports,
and computes the fourth by (v1-v0)+v2, including float interpolators
and clip distances. Reference:
https://github.com/xenia-project/xenia/blob/95a5c3ee250f80c3b9d139658649d9ffb6db3eec/src/xenia/gpu/vulkan/vulkan_pipeline_cache.cc
The original title does not yet have an authenticated captured RECTLIST
Draw. Do not infer one or enable it merely because the table contains 8.

The new clean C++ CPU reference covers position, smooth float4 exports,
and clip distances. Nonfinite inputs/results are rejected for the
reference contract. It is not GPU code, does not mutate vertex buffers,
and does not authorize an otherwise unsupported draw. Flat interpolation,
shader signature, clipping, winding/culling and hardware precision still
need the actual Vulkan geometry stage and an original title trace.
Local GCC C++20 -Werror and Clang C++20 ASan/UBSan both passed
98,304 rectangle corner permutations (64x64 sizes, four missing corners,
six orders), nonfinite input and tie cases. No workflow trigger change:
the test is also called from the existing XDK capture regression.

Additional original source audit: 0x825f8608 selects a pass with
r4-1 at 0x825f8614, writes context+232 at 0x825f8624, chooses
PS table context+136 using state*8 (0x825f8634), then applies the
same 92-byte pass record's render-state and sampler-state groups.
Unlike 0x825f84c0, this alternative does not select both VS/PS by
the bytes at record+84/+85. The mapped .text direct-branch scan
(0x821b2000..0x82d61520) found no relative/absolute branch to
0x825f8608. The one aligned address reference at 0x820df010 is
a .pdata function entry, not a vtable/call witness. No runtime hook
or source pass claim is added for this unobserved variant.
