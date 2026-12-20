# Original PC physics command queue and handle callbacks

This is reverse-engineering evidence from the pinned original PC executable.
It describes the native x86 command transport and the frontend/backend handle
callbacks used by the original PC game. It does **not** claim that a command
handle is a Havok `hkpRigidBody`, nor that the current ASI observes every
command in a running level.

## Binary identity

- Original retail PC `HULK.EXE`, PE32/i386 + D3D9.
- SHA-256: `6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233`.
- Addresses in this note are image VAs for this exact executable.

## Producer and deferred segment dispatch

The global physics manager pointer is at `0x85B1A0`.

### Command record writer: 0x5974B0

The native writer uses the manager's write cursor at `this+0xB4` and end
boundary at `this+0xB8`. It reserves the requested byte count, then writes:

| Offset | Meaning |
|---:|---|
| `+0x00` | callback function VA |
| `+0x04` | total record size in bytes |
| `+0x08...` | callback-specific payload |

The record size includes its 8-byte header. The writer advances the cursor by
that size and returns the start of the record. It calls `0x596562` when the
requested record would cross the current buffer boundary.

### Segment close and queueing: 0x596562

The native segment closer writes an 8-byte terminator at the current cursor:
`callback=0`, followed by a flag that is zero for ordinary close and one for
buffer rollover. It advances the cursor beyond that terminator and schedules
a deferred dispatch node using `0x5C44A2`.

The observed argument order passes the segment start cursor and the cursor
after the terminator. `0x5C44A2` obtains a node from the manager's deferred
node pool (`0x5C3534)), stores the segment-start pointer in node `+0x04),
sets its callback to `0x5C35EA), and queues it on the manager's event list
at `+0x58) through `0x612390).

The deferred callback at `0x5C35EA` passes that start pointer to
`0x5C2EA2`. The latter reads the first dword of each record as a callback,
invokes the callback with the record pointer, advances by the second dword
(record byte size), and stops on a zero callback. When the terminator flag is
non-zero, it signals the manager event at `+0x4C` through `0x612C40`.
`0x5C2E97` waits on that same event through `0x612C20`. This is the
producer/consumer buffer-reuse synchronization associated with a segment
rollover; it must not be confused with the separate manager-maintenance
callback below.

### Separate manager-maintenance callback

`0x5C4B6F` queues callback `0x5C4677` on the manager event list. The latter
calls the manager vtable slot `+0x3C`, visits the object/list at
`manager+0x450` through `0x5C345D`, and then processes the manager list at
`manager+0x3BC` through `0x5C452F`. This is a separate deferred manager
maintenance path. The disassembly alone does not justify labeling it a
render fence or a Havok world step.

## Native handle format and backend pools

The manager lookup table begins at `0x8777CC); the low handle byte selects
one of its manager entries. The handle fields are consumed as follows:

- bits 0–7: manager id;
- bits 8–15: handle/pool type;
- bits 16–31: slot index.

The type-2 backend pool uses a `0x80` record stride. Type 3 uses
`0x110` or `0x1D0` depending on the manager mode. The pool/free-list
helpers are visible in `0x586DFE` (obtain a free slot) and `0x586E30`
(return a slot to the free list). The original backend records and list links
are not stable lifetime tokens after release or manager reset.

## Observed native command callbacks

The following callback addresses are the ones accepted by the current
read-only `Sm3PhysicsCommandQueue.h` decoder. Sizes below are total record
sizes, including the 8-byte header.

| Callback | Size | Type | Operation established by disassembly |
|---|---:|---:|---|
| `0x58774E` | `0x54` | 2 | obtain type-2 backend slot, copy 18 dwords to slot `+0x38`, derive/update spatial proxy |
| `0x5890C5` | `0xD0` | 3 | obtain type-3 backend slot, copy 48 dwords to slot `+0x40`, derive/update spatial proxy |
| `0x589059` | `0x54` | 2 | replace type-2 record payload and refresh its derived state |
| `0x58B9D0` | `0xD0` | 3 | replace type-3 record payload and refresh its derived state |
| `0x586F0D` | `0x0C` | 2 | release type-2 slot and remove its registered proxy |
| `0x589215` | `0x0C` | 3 | release type-3 slot and its associated proxy/child state |
| `0x58908F` | `0x4C` | 2 | update type-2 object matrix/state |
| `0x58BA03` | `0x4C` | 3 | update type-3 object matrix/state |
| `0x586FAD` | `0x10` | 3 | write the auxiliary resource word to slot `+0x9C` |
| `0x58BA36` | `0x18` | 3 | write an auxiliary pair to the type-3 slot's parameter object |
| `0x58BA7C` | `0x10` | 3 | write an auxiliary scalar to the type-3 slot's parameter object |

The create paths visibly call `0x5D0979` to construct/register their derived
spatial proxy. The update path uses `0x589190` and `0x5D0B8C` to refresh
its spatial registration; release paths remove registrations before returning
the pool slot. These callbacks prove that the decoded packets mutate the
original PC frontend/backend handle and spatial-proxy system.

They do not, by themselves, identify the proxy or handle with a specific
Havok packfile object. A spatial registration, manager slot, frontend handle,
and `hkpRigidBody` are separate concepts until their pointer/ownership chain
has been proven.

## What this establishes for the bridge

1. The original game has a concrete deferred command stream with a bounded
   buffer, size-prefixed callback records, a zero-callback terminator, and an
   explicit rollover event.
2. The 11 command families already decoded in
   `Sm3PhysicsCommandQueue.h` correspond to real original callback addresses
   and packet sizes, rather than arbitrary synthetic opcodes.
3. Type-2/type-3 handle reuse is governed by native front/backend free lists.
   A raw handle cannot be retained as a cross-thread lifetime token.
4. An eventual runtime observer must run at the native consumer under the
   correct synchronization, preserve unknown callbacks/order, and invalidate
   any reconstructed lifetime on dropped segments, pool reset, or missed
   callbacks.

## What remains unproven and must not be faked

- There is no current ASI hook that observes every call to
  `0x5C2EA2` and every callback's successful completion.
- The existing `PhysicsLifetimeLedger` is an offline policy model. Its
  `BeginKnownEmpty` precondition is not established by the live runtime.
- The existing `PhysicsHandleWitness` is a bounded diagnostic reader, not
  a token that survives queue processing or thread changes.
- The complete pointer chain from a type-2/type-3 backend slot to a concrete
  Havok packfile instance, `hkpWorld`, and `hkpRigidBody` has not been
  demonstrated.
- The original packfile registry/fixup/finish and class cleanup replay for
  3,425 PC Havok/MOPP packfiles is a separate offline initialization result;
  it does not prove live world creation, body insertion, collision response,
  destruction simulation, or correct original Windows TLS/heap ownership.
- The 818-graph `HPHYRES1/HQDPHY1` candidate remains a resource conversion
  bank with `runtime_verified=false` and `installation_approved=false`.
  It must not be installed as a finished gameplay physics port.

No command execution or callback invocation is added by this documentation.
The current decoder remains read-only and conservative.
