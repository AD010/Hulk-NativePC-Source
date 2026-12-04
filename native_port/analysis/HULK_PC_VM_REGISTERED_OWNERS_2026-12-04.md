# Original PC VM registered owner reconstruction — 2026-12-04

Continuation of HULK_PC_USA_VM_RESOURCE_CROSSWALK_2026-12-04.md at
51ab94f8455b2c048ae9d29e7dd893bb067eab0f. Read-only investigation on
the owner's originals. Both original input SHA-256 values were verified
against that report. No binary payloads, original instruction dumps, or
generated game code are included. No runtime, ASI, build, or workflow
changes in this pass.

## Original PC owner registration, not address proximity

The PC helper at 005843dd inserts a registry node in a singly linked list
headed by 0087777c. In argument order it accepts the class metadata
pointer, node pointer, and descriptor-table pointer. It writes metadata
at node+0, table at node+4, old head at node+0x1c, then updates the
head and returns the node. This global initialization is part of VM
ownership and must not be dropped when removing the console runtime.

The factory metadata initializer at 006055a0 stores factory, placement
constructor and destructor pointers at +0/+4/+8, name pointer at +0xc,
derived name value at +0x10, flags at +0x14, and a base pointer at +0x18
(with self-reference replaced by zero). The original code contains at
least two static callsite forms: zero immediate flags and stack-provided
flags. Matching the metadata pointer shared by these initializers and
the VM registration identifies the PC owner without guessing a class
from a nearby RTTI string.

The authenticated executable was scanned with both forms. GNU objdump
independently exposes 128 direct calls to the registry insertion helper.
125 of these have complete, validated zero-flag descriptor sequences.
The other three are not silently included: two use tables in a region
not backed by the scanned file bytes; the remaining table starts with
nonzero fifth words and is outside the previous descriptor schema.
The meaning of that flag and runtime-generated tables remain open.

| Recovered static evidence | Count |
|---|---:|
| Distinct factory metadata addresses from the two recognized forms | 339 |
| Owner-qualified, terminated VM tables | 125 |
| Descriptors with a uniquely matched PC owner | 905 |
| Distinct owner + VM method names in those tables | 905 |
| Repeated VM names among those descriptors | 69 |
| Descriptor rows belonging to repeated names | 175 |
| Previous 712 unique-signature crosswalk rows with PC owner recovered | 711 |
| Previous 71 sequence-candidate rows with PC owner recovered | 71 |

The single unmatched unique-signature row is Destroy_z at PC descriptor
0085c5a4. These counts are not semantic decompilation coverage.
All 71 USA candidates retain their prior unverified status on the USA
side. No PC object offsets may be applied to USA or Win64 objects without
independent layout and call-chain evidence.

## NativePC priority owner groups

| PC owner | Methods in validated table |
|---|---:|
| EIUIManager | 154 |
| EIBruce | 70 |
| EIMissionControl | 48 |
| EIUIWidget | 47 |
| EISkyManager | 4 |
| EIUIWidget2DMenu | 10 |
| EIBreakable | 3 |

The original SetResolution, GetNextResolution, GetPrevResolution,
Options_GetMouseSensitivity and dead-zone operations belong to
EIUIManager, rather than a freestanding global API. Mission save-value
operations belong to EIMissionControl, whereas EIBruce has separate
GetSaveVar/SetSaveVar operations. These are separate registration owners
and must not be collapsed when replacing PPC wrappers.

## Verified repeated-method example

The first ambiguous group belongs to EBombObject, NOT EBomb (both names
exist as original RTTI). The constructor at 0040c4c0 installs primary
vtable 007cff74, whose complete-object locator at 00830470 references
type descriptor 0084c624 (EBombObject). Allocation at 0040cca0 requests
0xdc bytes. Its metadata is 0086d690, registered at 007afb30, and its
ten-method table starts at 0084c548 with registration at 007afc40.
Five prior ambiguous crosswalk entries now have a verified PC owner.

PC VM wrappers obtain the owner through the argument context and write
results to the return cell at +0xc. Owner fields include timer float
+0xa4, active byte +0xa8, and health 32-bit value +0xb4; constructor
initializes these to zero. IsActive_z, GetTime_z and GetHealth_z read
these fields. SetTime_f assigns the timer and AwardTime_f adds to it;
both then follow the same dependent update path through owner+0xd0,
virtual slot +0x58 and a conditional metadata lookup. The final helper
0040afd0 updates a secondary object's float at +0x140 and active byte
at +0x144. ResetTimer_z instead resolves owner+0xc8 through 005803e0
and copies a float from the resolved resource +0x28, with no secondary
update in that wrapper. A naive generic timer setter would lose these
behavior differences. The native class layout and USA body equivalence
are not yet established.

## Preserved evidence

- Private scanner: AD010/hulk-cloud commit
  3df68cc7af0b91706031fc0f64570b7f7bdebee1, research/2026-12-04/pc_usa_vm/pc_vm_owner_audit.py.
- Owner-enriched previous crosswalk: AD010/hulk-cloud commit
  18c9dccfb059164b934f1aa37d902b30534a86ee, research/2026-12-04/pc_usa_vm/vm_crosswalk_pc_registered_owners.csv.
  It adds PC owner and table information without modifying either source
  CSV or promoting USA sequence candidates. 782 of 783 prior rows are
  owner-qualified on the PC side.

The local scanner logic was exercised on the authentic PC binary, and
the registry callsites were checked against objdump. This pass did not
recover the restored USA mapped image into the current environment, so
no new USA instruction-level evidence or Win64 behavior verification
is claimed. The remaining work is USA registry reconstruction,
owner-qualified indirect-call resolution, native class implementations
and in-game verification. No new Windows Release was started.
