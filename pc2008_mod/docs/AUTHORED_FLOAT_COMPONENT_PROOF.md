# Authored SM3 float component proof

The existing HSM3WIR2 source reader preserves scalar, vec2 and vec3
material fields, but the material executor previously required a complete
live four-lane value even when the actual shader could not read an absent
lane. This change carries the witnessed authored prefix width separately
from full-register validity. It checks the physical constant swizzles in
the selected authenticated native shader (including a selected gamma
variant), and admits partial constants only if every selected component
belongs to that prefix. Unknown instructions/modifiers are conservative;
matrix/relative addressing and vertex-bank texture fetches cannot establish
this proof. No unknown dynamic parameter or light is filled in. Existing
full-register and texture paths remain unchanged.

All 256 possible swizzles and failure/alias/extent cases of the new portable
helper passed GCC and Clang C++20 with -Wall -Wextra -Werror, ASan and UBSan.
The native adapter and parser regression extensions are included in the
existing test suite; full Windows build and real FXC bank coverage have not
been run. This is a correction to execution eligibility, not a claim of
world rendering or material equivalence. No game files, Release workflow
or Category 10 generation changed.
