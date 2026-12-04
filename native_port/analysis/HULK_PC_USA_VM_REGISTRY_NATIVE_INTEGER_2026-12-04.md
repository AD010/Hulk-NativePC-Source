# PC/USA EoR VM class registry continuation — 2026-12-04

Continues 2f3d10ba86452f721718530878b24da01905111f.
Both authenticated original binaries were examined; the restored USA
mapped image was recovered byte-for-byte (21,594,112 bytes, SHA-256
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29).
The restoration tool checks input/output digests, format and block
bounds; a modified original is rejected. Research only, not a runtime
dependency, and no original game payload is published.

## Independently reconstructed USA class registration

PPC registry insertion at 825b8aa8 takes metadata in r3, node in r4
and descriptor table in r5; it stores table at node+4, metadata at
node+0, links old head at node+0x1c, updates head at 82e67b54, and
returns node. Compare PC 005843dd and head 0087777c.

PPC factory initializer 826c35c0 receives metadata in r3, factory,
placement construction and destruction in r4/r5/r6, flags in r7, class
name in r8 and base metadata in r9. Its writes establish the actual
class-name witness; +0/+4/+8 contain function pointers, +0xc name,
+0x10 derived name value, +0x14 and +0x16 halfwords, +0x18 base (self
becomes null), +0x28 zero. PC and USA factory layouts are not assumed
to be host layouts. Callsite extraction follows contiguous immediate
setup only, with sign-correct PPC address construction and verified BL
target. It does not propagate registers across branches or calls.

- USA: 715/715 direct factory calls resolved to 715 metadata addresses;
  146/146 registry calls resolved (144 nonempty, two empty tables).
  The last factory was EStorable, using an exact PPC mr r3,r9 after
  immediate setup at 82c12538. The scanner now accepts only the exact
  register-move alias in addition to immediate setup.
- PC: 128/128 direct registry calls resolved (126 nonempty, two empty).
  339 factory metadata addresses in the recognized callsite forms.
  The two empty PC tables occupy the zero-filled virtual .data tail
  (raw end 0086d600, virtual end 00c08c80); PE section headers verify
  these bounds. The matching USA tables contain zero terminators.
- EIMissionMarkerRibbon: PC registration 007b5210, table 00871100;
  USA registration call 82be0edc, table 82e529ec.
- EIMissionMarkerSwirl: PC registration 007b52a0, table 00871178;
  USA registration call 82be102c, table 82e52a7c.
  These tables are empty initially; no claim about dynamic population.
- The previously excluded EInstance table is at 0085b488 (PC) and
  82e2dca0 (USA). The last descriptor field is raw bytes 01 00 00 00
  in 356 entries on each side, zero in Destroy_z; 357 entries per
  platform, terminated, matching registered owner and signatures.
  The flag's complete runtime meaning remains unverified.
- No duplicate (owner, method, input signature, output signature,
  normalized flag) keys in either reconstructed set.

| Static registered descriptor measure | Count |
|---|---:|
| PC | 1262 |
| USA | 1302 |
| Matching class, method, both signatures and flag | 1246 |
| PC only | 16 |
| USA only | 56 |
| Previous unique-signature pairs independently owner-matched | 712/712 |
| Previous ambiguous sequence candidates independently owner-matched | 71/71 |
| EInstance matching entries | 357/357 |

The earlier 783-row crosswalk is preserved and all rows now have
independent owner matches. This is registration identity, not semantic
equivalence or percent of total functions in the executable.

## Native integer value semantics

The new header native_port/src/eor_vm_integer_ops.h implements portable
C++ value-level operations using 32-bit bit patterns, explicit signed
comparison ordering and checked signed division. No PPC registers,
guest pointers, emulator APIs or assumed Win64 object layout.

| EInstance method | PC body | USA body |
|---|---|---|
| OperatorAdd_ii | 005cad79 | 82645e08 |
| OperatorSub_ii | 005cad96 | 82645e38 |
| OperatorSub_i | 005cadb3 | 82645e68 |
| OperatorMult_ii | 005cadcc | 82645e90 |
| OperatorDiv_ii | 005cadea | 82645ec0 |
| OperatorMod_ii | 005cae1b | 82645f10 |
| OperatorLessThan_ii | 005cae4c | 82645f68 |
| OperatorGreaterThan_ii | 005cae6c | 82645fa0 |
| OperatorLessThanEqual_ii | 005cae8c | 82645fd8 |
| OperatorGreaterThanEqual_ii | 005caeac | 82646010 |
| OperatorEqual_ii | 005cb729 | 82646048 |
| OperatorNotEqual_ii | 005cb749 | 82646080 |

Both architectures were directly disassembled. Arithmetic wraps to
the low 32 bits; comparisons are signed for ordering, with one-byte
boolean results in the original return cell. Division and remainder
truncate toward zero, and exceptional inputs must follow the VM error
or trap path. The new helper returns explicit status without altering
outputs on exceptions; the original error dispatch is NOT yet ported.
Assign variants are deliberately not hooked: PPC registers a modified
lvalue when its +8 field is nonzero, through context+0x30 and the
indexed list at context+0x2034. PC calls 005cc5f0 before the mutation.
This behavior must not be discarded in the native implementation.

Local regression compiled and ran under GCC C++23 (-Wall -Wextra
-Werror -pedantic -O2) and Clang C++23 with ASan/UBSan. 169 input
pairs test arithmetic, comparisons, quotient/remainder, boundary
overflow and division by zero. The regression is registered in the
existing HULK_NATIVE_CORE_ONLY CMake test list.
These value functions are not yet connected to the game VM dispatcher.
No gameplay behavior change or Windows Release success is claimed.

## Preserved evidence

Private AD010/hulk-cloud, research/2026-12-04/pc_usa_vm:
- 22c1fe44f9cfd9249a4fb03a0dbafce4a1c735f4 — PC mixed flag scanner.
- 2dd4b52d67cf24c92fda39cca7b50545026496da — USA registration scanner.
- fe5ed614f1ab772f9a53c50ba6a90067acb1917d — prior 783 rows, both owners.
- dbb6b28ec228e51e5ea6509bcd48d64331074d23 — full crosswalk join script.
- 0d820d21c78be9529130005c0412b8b0bfbf9e6a — verified USA image restoration.

NativePC main:
- 7ec3f8db60b4606c298528d5fc60ec143241d81c — native integer header.
- 269e2b773605c5ad683aa64db39c2360804ea547 — regression.
- 032841e5addfa52b61969e68060d943a32fe2871 — existing CMake registration.

Follow-up private commits d0395daad23e4de1929435aa25ec29040ee51636
and 893763eec632917b96e0fdf2ff2f074a57c157d6 retain the empty
registrations and complete the direct factory scan. The owner status
column was clarified in a971d81b96459368e33121f0d29b46a73897ca61.

Remaining: dynamic registrations, class base graph and virtual call
ownership, full VM frame and writeback behavior, native dispatch and
exception routing, all remaining game systems and full Windows
integration. The registry reconstruction removes an ambiguity, not
the whole PPC dependency. No Release workflow file was changed.
