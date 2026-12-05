# EoR original class vtables and native pointer-list recovery — 2026-12-05

Continuation of the original factory and allocation audit. Both original
executables and the existing mapped USA image were re-hashed:
PC 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233;
XEX 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0;
mapped USA aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.

## Verified reflection vtable prefixes

Scan original read-only data in aligned words. Require executable targets
for slots 0..5, size getter equal to the independently recovered factory
allocation request, exact registered metadata address from slot 2,
and original loads at metadata+12, +16 and +20 from slots 3..5.
Resolve USA four-instruction branch veneers to their code bodies.
PC size getters include mov eax, immediate and push immediate/pop eax
forms. A size alone is not an identity witness.

| Census | PC | USA |
|---|---:|---:|
| Verified clusters of six slots | 344 | 722 |
| Allocating classes represented | 338 | 714 |
| Unique getter clusters | 335 | 710 |
| Ambiguous clusters resolved by direct constructor stores | 3 | 4 |
| Other matching clusters retained | 6 | 8 |

The one known null-producing factory EFCurve on each platform is outside
this allocating-class census. 336 shared allocating classes are represented.

The seven duplicated class cases are resolved by authentic primary
vptr stores, not by choosing the first table in read-only data:
PC EObserver 006086F8 -> 00805584;
PC EInstance 00584D4B -> 007FAB10;
PC EResource 0058D451 -> 007FAE80;
USA EObserver 826C9298 -> 82072AD0;
USA EInstance 825B91B0 -> 82063538;
USA EResource 825CC30C -> 820638F8;
USA EAutoShaderData2 8264206C -> 8206B514.

Other clusters may belong to other construction states or subobjects;
ownership is not assigned without a witness. Unique getter clusters
are not individually proven by constructor stores. Six verified
slots are a prefix, NOT proof of full vtable length, all virtual method
bodies, every secondary vptr or the native host class layout.

Reproduction: private AD010/hulk-cloud f77ad821d4b8a74b70e627faf3bb61eaa2456024,
research/2026-12-04/pc_usa_vm/class_vtable_audit.py.
Consumes the previously recovered class_factory.csv and
class_allocation.csv. Outputs 1066 rows of metadata only. The committed
script's Git blob d423a58360160aaa427a332efd74cf43df28786c matches the
executed local version.

## Recovered shared pointer-list algorithms

Original node layout: value +0, previous +4, next +8. For the head,
previous is the tail, not a circular forward list; tail.next is null.
Reconstructed source names are not original debug symbols.

| Native method | PC witness | USA allocating/owning routine |
|---|---|---|
| PushFront | 605660 | 826C37B0 |
| PushBack | 6056A0 | 826C3828 |
| InsertBefore | 605740 | 826C3968 |
| InsertAfter | not independently matched | 826C39D0 |
| Erase | 605610 | 826C3760 |
| Clear | 605780 | 826C3A30 |
| ClearAndRelease | 6057C0 | 826C3AB8 |
| Count | 6057F0 | 826C3B30 |
| Find | 605810 | 826C3B50 |

Native host allocation, typed pointers and ownership of nodes replace
the original 32-bit node allocator; payload ownership is explicit.
The native methods require valid member nodes, as do the original.
Clear releases nodes tail-to-head; ClearAndRelease first releases
all payloads tail-to-head, then releases nodes. Original copy/assignment
wrappers and caller-specific allocation contracts are not claimed ported.

Implemented in eor_pointer_list.h; commits
162ee51a89149f286cb5928b61593d14dbd19988 and
94cbf71510524fe30bcc5df8fdbc64c3e414883e.
The existing SDK-independent core regression now calls the list tests.
The final two header blobs c82e91c6ee3ab389dd785585596390d1da6f9abc
and 2b585775d68d800949eb1c96e436cbe16da58f8a match the locally tested
files. Both GCC C++20 strict-warning and Clang ASan/UBSan tests passed
50,000 list transitions each.

Direct differential test executes the original mapped USA link leaf
instructions at 826C3660, 826C3690, 826C36C8, 826C36F8, 826C3720,
using a deliberately bounded test-only PPC interpreter. It compares
the head and every live node's value/previous/next with native C++.
30,000 transitions passed: 3714 prepend, 3798 append, 3779 insert-before,
3741 insert-after and 14968 detach/erase. This tests the link operations
directly, not the original allocator internals, and is not a PPC
dependency of the native list.

During initial disassembly InsertAfter appeared to miss the successor
backlink. Execution demonstrated that the branch at 826C370C reaches
the shared store at 826C3714 with r11 still holding the successor,
or with the head when inserting after the tail. The final native
implementation reflects that corrected interpretation.

Private reproducible differential fixture:
AD010/hulk-cloud 4eee4a60e08d174d4f6901b969ab0873ade90485,
research/2026-12-04/pc_usa_vm/pointer_list_differential.cpp and .py.

## Acceptance boundary

This is a continuation of semantic reconstruction, not complete game
decompilation. Native lists are not yet substituted at every original
EoR caller. No complete Windows/gameplay test, new Release or workflow
change in this pass. The original game object fields, full constructors,
destructors, virtual bodies and external SDK-dependent subsystems still
need reconstruction. No overall percentage is inferred from this
narrow, independently verified census.
