# Category 10 expanded mesh ownership and recovered private banks

The existing pinned Category 8 base and previously converted rigid models
were reused. A missing local result was reproduced from the original saved
PC/USA MODELS, indexes and QuickData metadata, without extracting the game
archives or XEX again. The exact historical outputs matched all three prior
SHA-256 pins in RIGID_BREAKABLE_162.md. This is restoration of prior work,
not another 104 models or an increase in the 162/818 closure.

Two missing private native SM3 banks were reproduced using existing
saved source records and the mapped USA image in the parallel decompilation
checkpoint: HSM3WIR2 (3320488 bytes, exact prior SHA), HSM3OWN2 (13624 bytes,
exact prior SHA). Both and the three rigid outputs were persisted in the
owner Library. See the private PC2008_RESUME.md for locators.

New work: HSM3OWN3 binds the exact 2221-model rigid generation to original
USA topology, using the prior conservative mesh identity rule. 973 unique
topology hits, 948 matching surface names, 657 matching texture routes,
314 models / 333 surfaces / 9 classes. All 243 existing OWN2 rows are
byte-identical in the new bank. The 414 additional rows cover the
previously converted 104 rigid destruction models. 633 rigid meshes and
24 nonempty bone palettes total. HSM3OWN3 is 36808 bytes, SHA256
a7099b37c11f6a31d85129a9ab8e8adc1849ebf564ad00c64474106113a572f3.
The existing stage_original_mesh_crosswalk.py gains --expanded with exact
target and output pins; the actual generation was reproduced using the
saved independent sequential model parser, not a fresh full checkout.

Sm3OriginalModelOwnerHook now loads the expanded table only for the exact
authenticated Category 10 generation (redirected or direct). Category 8/9
and the prior 243-row fallback are preserved. This is live owner candidate
capture, not proof of shader equivalence or a replacement Draw.

Actual tests: the new portable decoder and full-corpus test were compiled
and run with GCC and Clang C++20 -Wall -Wextra -Werror ASan/UBSan, reading
both owner banks, all 11622 authored material records and all 17143
geometry directory rows. Every one of the 657 owner rows matched exact
source material/class/key and geometry counts/ordinals. Mixed generation,
altered key and truncation rejected without replacing previous output.
The modified integration header and expanded Python builder were not
run as part of a full Windows build. No new Windows or gameplay proof.

References for the next actual Draw integration: Microsoft D3D9 vertex
declaration semantics and D3DSBT_ALL state capture
(https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dcl-usage-input-register---vs,
https://learn.microsoft.com/en-us/windows/win32/direct3d9/saving-all-device-states-with-a-stateblock).
These API contracts do not supply the original EoR shader technique, texture
sign or skeleton producer. Parallel checkpoint 02 contains the exact scoped
matching ledger of 2015/2399 bodies examined, not full source recovery.
No changes to the manual Release workflow or game installation.
