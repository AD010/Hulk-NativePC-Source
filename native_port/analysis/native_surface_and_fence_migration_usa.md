# USA native surface and GPU completion migration

Source input: USA default.xex SHA-256
`346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`.
Mapped PE image base 0x82000000. The addresses below refer to the
mapped image, not raw PE file offsets or historical recomp addresses.

## Original surface object

| Original PPC range (end exclusive) | SHA-256 of mapped instructions | Observed contract |
|---|---|---|
| 8287F228–8287F2C0 | 715508b73881b69ac87f24bd70d4169d4f4d6e8c32ef1a5ecf465e903b61e70d | object+24; sample selector bits 16..17; device+10368 |
| 8287F2C0–8287F624 | c7ef7ebb7814c1ef8c487fde65a5a7665fd636800973f045aa1c04699aebd842 | SetRenderTarget stores object at device+12440+4*slot; object+28 supplies color encoding |
| 8287F628–8287F79C | a6a9ad77526a00ca28d78ae4ace351225fc47d45c503a12e2566fd85512c9284 | SetDepthStencilSurface stores device+12456; object+28 supplies depth encoding |

`eor_original_surface_object.h` decodes logical size, sample count and
format from the object. The resulting description retains no physical
tile address. The production snapshot and native target planner now use
this evidence, cross-checked against the original device state. This
does not yet eliminate the historical backing-equivalence witness in
`PlanOriginalNativeTargets`. Distinct original objects can refer to the
same previous image contents. Replacing that witness requires proving the
engine-level ownership transition, not assuming identical dimensions
imply identical content.

## Original synchronization

| Original PPC range (end exclusive) | SHA-256 of mapped instructions | Observed contract |
|---|---|---|
| 82885BC0–82885C00 | 9bf019ba0ce2d89e5d23b342e43759a755c0f87c2a0a570419398bf67af65bd8 | compare requested 32-bit ticket against issued and writeback values; current ticket is pending |
| 82885C00–82885CC4 | 8c7682146c4d7626116da5c44705e7bf82d7a7f57aae047efd9f0ae63fdacac6 | blocking wait for nonzero ticket; may kick before polling/waiting |
| 82886530–82886590 | 97320e3bb15ea5374547a2c27710c740e748a119d1f888049d6ab2e71723a063 | kick if needed; test unsigned outstanding count greater than two |
| 82886590–828865C4 | 55c4bd651f053bad35b05a6e5095f6b84fe93119b13332690ca58cd6e555eb6d | copy issued to device+10928, kick, return old issued ticket |
| 828862A0–82886424 | d54ddfb47b563cc76dab21ce6ef6e77c7305a1d20b7e7814c7a6a6510cefb6eb | original segment commit/alignment and new segment allocation |
| 82886428–82886524 | b84fc4331563e192a0b7733d833fa594b1c79e5bbc400167eb673abc8b541da6 | original kick, including wait on issued-2 at 828864F8 |

At 82885C00, the source obtains the completion word through device+10896
and issued ticket through device+10908. The pending comparison uses
unsigned 32-bit differences relative to the current issued ticket.
The original direct BL callers of 82885C00 in mapped .text are:
82880C90, 8288613C, 828864F8, 82886830, 8288BB18, 8288BB64,
8288BB94, 8288BBC0, 8288BC24, 8288BCD4, 82890FBC, 828919B4.
Indirect/tail callers are not included in this count.

The production native frame executor now uses a fixed three-entry
`NativeGpuCompletionQueue` for host-owned transient resources.
Only native Diligent fence observations or a real idle barrier retire
submitted resources. Original Present sequence is metadata only.
The legacy GPU service still supplies ring writeback and interrupts.
A frame-level fence cannot replace all the above waits yet: some
occur during command segment allocation before Present, and waiting
for an unsubmitted frame would deadlock. The remaining native adapter
must establish a segment-level ownership and completion contract
before replacing those original call paths. No fake success/writeback
is authorized by this document.
