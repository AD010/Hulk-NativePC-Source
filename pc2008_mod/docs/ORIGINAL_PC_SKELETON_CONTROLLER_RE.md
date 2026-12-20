# Original PC skeleton-controller runtime mapping

This note records the x86 machine-code findings from the pinned retail PC
executable. It is intentionally separate from the Xbox-to-PC asset conversion
catalogs. It does not claim that a skinned replacement is ready.

## Binary identity

- Image: original retail PC `HULK.EXE`
- Format: PE32 / i386
- SHA-256: `6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233`
- Original runtime: x86 + D3D9

All addresses below are image virtual addresses from this exact executable.

## Actor-part descriptor path: 0x55CE20

The constructor path reads one actor-part descriptor:

| Descriptor field | Use established by code |
|---|---|
| `+0x1D0` | model resource key passed to the original model manager at `0x00877860` |
| `+0x1D4` | skeleton resource key passed to the skeleton manager at `0x008822E8` |
| `+0x1D8` | already-resolved submodel ordinal; used as an array index |

At `0x55CE67–0x55CE7B`, the code resolves the model's tagged submodel-ID
array at `ERModel+0x218`, selects `array[descriptor+0x1D8]`, and passes that
submodel key to `0x5AD369` on the skeleton resource. The selected skeleton
resource entry's virtual method at vtable offset `+0x18` returns the concrete
skeleton subobject.

The code then allocates a `0x2A0` component and calls `0x431C70`. The
component is initialized with the selected skeleton subobject, the descriptor
ordinal and the resource/actor context. In the constructor:

- `+0x1CD` receives the selected submodel ordinal as a signed byte;
- `+0x254` retains the parent actor/context pointer passed to the constructor;
- `+0x258` stores the skeleton resource key;
- the component's vtable is `0x007D2094`.

The descriptor's `+0x1D8` is therefore an ordinal in this path, not the
submodel key itself.

## Parameter-driven initialization path: 0x4335F0

A second constructor/update path starts with three hashed properties read by
`0x585172` / `0x5851CF`:

- model key: `0x832C860E`;
- skeleton key: `0x4D7EBB65`;
- submodel selector key: `0x11356B73`.

It resolves the model through manager `0x00877860`, then calls
`0x5B2A62` with the selector key. This routine scans the model's
`+0x218` submodel array and returns the matching ordinal (or a negative
failure result). The ordinal is stored in component byte `+0x1CD`.
The code then resolves the skeleton resource through `0x008822E8`, indexes
the model's submodel array with that ordinal, resolves the skeleton resource
entry by the resulting submodel key, and obtains the concrete skeleton
subobject through the entry's virtual `+0x18` method.

At `0x4336D1–0x4336F6`, the concrete object and retained resource context are
passed to `0x62B020`. That routine installs the concrete runtime skeleton
pointer at component `+0x160`. This is a live object pointer, not a catalog
ID or a serialized address.

## Runtime update

The component's virtual method at vtable offset `+0x130` resolves to
`0x62A9C0` for this class. The method reads the concrete object from
`this+0x160`, obtains its matrix/interface through the object's
`+0x10` member, and invokes the original matrix update path. This confirms
that `+0x160` is consumed by the original PC runtime after initialization.

The original class allocation size is `0x2A0`; the alternate constructor
path `0x4330E0` initializes the same vtable family. The destructor/lifetime
chain is not yet fully mapped, so a bridge must not keep raw component
pointers past the owning actor/resource lifetime.

## Actor render-preparation path: 0x55F980 / 0x55DA30

The actor preparation routine `0x55F980` enumerates actor-part state, performs
visibility/bounds checks, resolves model/skeleton resources for the selected
part and calls `0x55DA30`. That routine allocates a separate `0x1E0`
render-preparation object, constructs it with callback `0x55BB80`, updates it
through vtable offset `+0x130`, and inserts it into actor-owned lists at
`+0x5FC` and `+0x61C`.

The callback `0x55BB80` consumes part-context data (including fields at
`+0xA8` and `+0xAC` of its callback context) and queries the actor's
part-specific state. This provides a concrete route from actor-part state
into render preparation.

## What is still not proven

The D3D9 draw path is separately visible:

- `0x5D6E26` and its draw loop reach mesh draw through `0x5DA7A5`;
- the path at `0x5D6F8D–0x5D7179` performs material/effect setup via
  `0x5C6412`, then calls `0x5DA7A5` with the mesh at render-item `+0x14`.

However, the exact owning-pointer chain from the `0x2A0` skeleton component
(or the `0x1E0` render-preparation object) to the live mesh/render-item
captured by `Sm3OriginalDrawHook` has not yet been established. The fact that
both paths are actor-part related, or that indices happen to match, is not
sufficient evidence to join them.

Also not yet proven:

1. which component destruction/refcount event is the authoritative end of
   the `0x2A0` skeleton component lifetime;
2. the exact mapping from each model submodel ordinal to every
   `ERModel+0x200` geometry group and its mesh owners;
3. the render-item field or stable owner token that joins a live
   `OriginalDrawContext` to the actor-part controller and the selected
   skeleton subobject.

The existing `Sm3SourceBreakableSubmodels.h` parses the authenticated
breakable footer and checks source model submodel IDs against the live PC
model's `+0x218` list. It explicitly treats the returned ordinals as lookup
results, not as proof that a particular mesh Draw belongs to that controller.
Do not duplicate that parser or infer a group-to-submodel mapping from equal
counts.

## Integration rule

Until the missing owner/lifetime/draw-item bridge is demonstrated against
the original executable, keep skinned Xbox geometry replacement disabled.
Continue to use the original PC shaders/materials and original PC bone
matrices. Only the existing independently validated rigid path may be
considered, and its live PC empty-palette guard must remain required.

A successful unit test of the static parsing helpers does not prove the
runtime association, Windows x86 ASI compilation, or in-game skinning.
