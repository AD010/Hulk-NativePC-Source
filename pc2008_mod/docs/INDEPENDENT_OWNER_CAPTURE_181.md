# Independent original owner capture for the private 181-record candidate

The original Draw hook previously refused to install ownership capture
unless the compiled shader ABI/program bank was present and the shared
SM3 replacement flag was enabled. That prevented observing the 836-row
candidate separately from the incomplete shader executor. Split the
two admissions; the existing six instruction-byte gates and actual
D3D9 geometry verification remain. Capture-only observes the original
draw context and falls through to the original Draw. It does not bind
a new shader, mutate render state, or submit an additional draw.

Explicit DirectDataGeneration=11 with EnableResourceBridge=0 selects
only the private 181/818 candidate. Authenticate the exact index,
MODELS, QUICKDAT and HAVOKS sizes and SHA256 values, plus original
executable and live code/working-directory checks. Require exactly
HSM3WIR2 and HSM3OWN4, with their independent digest pins. Never
fallback to old ownership banks for generation 11. Category 8/9/10
rules unchanged; generation 11 is not admitted to redirect mode.
ExperimentalWorldOwnerCapture=1 is required. Shared SM3 replacement
is prohibited for generation 11 even when its flag is set. The
original runtime capture still requires the existing device-hook
readiness checks. This is an experimental observation-only mode,
not an approved copy-in install, and not proof of full resource parity.
No new accepted Category 10 generation or workflow change.

Actual local verification: downloaded the five existing private
index/MODELS/QUICKDAT/HAVOKS/OWN4 files and confirmed all five SHA256
and sizes against the independent saved pins. GCC and Clang
C++20 -O2 -Wall -Wextra -Werror -fsanitize=undefined both passed
64 generation-selection and 256 independent mode-selection cases,
plus auxiliary/mixed-generation/forged-generation rejection checks.
Tested header/test Git blobs b41364f91565dcd7700681456c6dcd19658f4155
and 2d736df6499c7a12abc0214c787d83c5c9b7dab8. Windows-specific
hook integration has not been compiled or exercised. No gameplay
proof, new models or new destruction closures. Remains 181/818.
Run 347 failed at independent Vulkan Windows compilation; PC ASI
job skipped. Latest parallel animation track initialization/cleanup
checkpoint 08 and subsequent weight/link-control source retained.
