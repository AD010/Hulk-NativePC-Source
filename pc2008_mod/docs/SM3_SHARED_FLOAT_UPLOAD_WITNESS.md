# Live shared material float upload witness

Continuation from 3bbc7fb2c14da7c27be75722a897f3fc6f961d30.
The existing indexed and ScreenRect replacement paths authenticated the
shared material descriptor and CPU slot contents but did not prove that
the group-1 float slots belonged to the actual D3D9 draw. The native bank
now compares the active retail PC physical constant uploads against the
exact shared slot bits. Each source-required group-1 float slot must have
a PC upload witness; missing, overlapping, changed or invalid routes are
rejected. Texture/boolean routes are not interpreted as floats.
Material contents and route tables are captured again after the reads.
This is a render-thread witness, not an atomic cross-thread snapshot.
The existing subsequent global path still authenticates the complete
original run consumer and setter code before submitting a replacement.
The existing pre-submission fallback remains unchanged.

Standalone portable helper and regression compiled and executed on GCC
and Clang with C++20 -O2 -Wall -Wextra -Werror -fsanitize=undefined
-fno-sanitize-recover=all. Each passed 10000 synthetic fixtures with
rejection sets. Verified test blobs:
81ae31c4144d7f4529104aa2e43c4f51759712dd
3e7d1133b6df6b4e3d0e64ba9283979a7eb1fc5c.
The full Win32 integration and real D3D9 game execution are not tested.
This narrows replacement admission; no newly admitted shader, no
in-game visual or performance claim. No archive or workflow change.
Checkpoint 14 animation decoder is preserved but not bound to the PC
bone palette. Xbox dynamic lighting, clouds and complete postprocessing
remain unresolved; destruction closure not remeasured.
