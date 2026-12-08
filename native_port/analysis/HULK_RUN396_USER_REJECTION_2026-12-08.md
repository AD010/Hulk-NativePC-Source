# Run 396 user evidence: projection and presentation (2026-12-08)

Source revision 2b8fa0755e6d2c7fa0217bef9a31aa99b90e6ca6, owner's log
incredible_hulk_045(1).log. Native 2560x1600 swapchain succeeded. Logged
rejections: 122 projection, 15 sampled target not ready, 2 uninitialized
color resolve, 1 no draw/clear. These are rate-limited messages, not a
complete frame census. Queue high-water reported 49 entries; 25 enter
and 27 exit pause audio events. The engine was still generating frames.
Do not interpret stale presented pause pixels as proof of a stuck VM.

Reopened the private HEORMAT2, HEORREF1 and HEORSPV1 banks. 53DE807E/1
uses c7..c10 World, c11..c14 clip. The X/Y dot outputs (IDs 110/114)
form Position via 121,122,131,132,133; neither reaches varying stores
124,126,123. c14 is shared with a varying and must NOT be scaled.
B222765B/4 lacks all four reflected matrix spans. Its position dot
outputs 143/147 from c21/c22 feed 156,206,218,219,220; c24 is used
separately by the varying at 208 and must remain unchanged. Both
modules apply the existing zero native half-pixel correction. Exact
source digest, translated word count and FNV-1a64 are pinned in the
new helper. No original binary bytes committed.

Local C++20 GCC/Clang, ASan/UBSan, no AVX: 2624 admission/mutation
cases per compiler with the two actual private SPIR-V modules.
Header git blob f7a77eebdc5253cb317ba76348dfcd99f25df8b9.
The private CI projection fixture now checks these actual bank pairs
and native constant adaptation. Full fixture and Windows GPU replay
not executed here; real live matrices may still fail shape/finite
checks. No claim of fixing 01E1C422 sampled target ownership, full
gameplay, input routing, exit confirmation or frame backlog.
