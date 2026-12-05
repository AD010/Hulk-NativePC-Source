# SM3 actual draw state transaction

The existing ExecuteBoundPass was noexcept but invoked an unconstrained
Draw callback. NativeGeometry::Draw, for example, allocates while checking
the bound shader. An allocation exception could terminate the process
before the original D3D9 state was restored. The original failure path
also did not release a nonnull state-block pointer on creation failure.
The new shared transaction implementation executes the existing prepare
and draw operations and always invokes both restoration operations in order,
including on an exception. It keeps attempted=true once a callback has
begun, so the original Draw cannot be replayed after possible GPU submission.
Restoration failures take priority and preserve the caller's disable gate.
No mutation of shaders, geometry or original game assets is made merely by
this change. The existing opt-in flags remain unchanged.

Microsoft documents that D3DSBT_ALL captures vertex declarations and
streams, index buffer, textures and other device state on creation:
https://learn.microsoft.com/en-us/windows/win32/direct3d9/saving-all-device-states-with-a-stateblock
and https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9-createstateblock.
A state block is not a rollback of submitted GPU commands or RT contents.

Actual local test: 81 combinations (3 outcomes for each of four phases),
GCC and Clang C++20 -O2 -Wall -Wextra -Werror, both plain and UBSan runs
exit zero. ASan compilation succeeded but execution failed in this
environment (GCC runtime load order, Clang shadow allocation). Do not
report ASan success. New test registered in existing CMake list. No full
Windows build or D3D9 gameplay test of this commit.

Independent actual bank check: SHA256 of saved HSM3WIR2, HSM3OWN3, HSM3GIX1
matches prior pins. All 657 owner rows correspond to nine source effect IDs:
3ac3b028=191, dfd34f61=273, b1c44cc9=10, 37363679=162, 68e4509a=3,
e602a4cf=9, 322830df=2, 3fae7418=5, 6e9ae357=2. None is one of the two
currently admitted screen-space shared effects 37aa3dd0 or 4fd7b844.
The original PC effects use distinct Low variants; equal technique names
alone do not establish render target, depth, alpha or input equivalence.
No new world substitution is enabled by this change. No new destruction
closure, no new archives, no Release workflow edits.
