# Owned external texture identity: prevent unrelated resource reuse

Continues original typed texture slot work. No source extraction or
new resource generation. Previously VerifyOwnedSourceTextureBindings
required a nonempty group0/group2 reference but did not associate it
with the actual native TextureInput subsequently passed to D3D9.
Source token, sampler parameters and matching layout alone do not
authenticate the native texture or its source sign.

New Sm3OwnedExternalTextures.h checks an explicitly caller-owned
association (group, slot, original encoded field, kind, opaque token,
native resource identity and PWL flag) for every required external
texture slot. The independently authenticated HSM3MAT1/HSM3TSL1
routes and typed blocks select the exact references. The native
input reader is separate from the witness. Extra/duplicate/missing
witnesses, zero or changed native input, wrong typed reference,
conflicting repeat token mappings and source sign mask discrepancies
reject. Signed external sources and VS PWL remain unsupported.
Repeated uses of one slot are checked against every register route;
a repeated token of the same reference kind must map consistently.
Tokens are never cast to native pointers.

ExecuteAuthoredMaterialFromArchive now requires these associations
when using its optional owned-source argument and the pass has
external textures. Reject an association supplied without owned
state. Verify the actual native input pointer, check GetDevice
against the executing device and retain the validated COM references
through the call. The caller must retain input resources until the
adapter has acquired its references. No provenance is inferred:
a real authenticated resolver still has to provide the association
and the correct original sign. Raw/legacy execution paths unchanged.
No live original game hook calls this experimental path yet.

Portable GCC and Clang C++20 strict warnings UBSan tests used exact
existing HSM3MAT1 (SHA d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92)
and HSM3TSL1 (SHA 5ea8691580e4530d8cf833408fe3d974a669caa043a24935a3593c9f320b01ac).
All 2597 passes, 417 external-textured passes, 425 external source
routes/slot identities validated with synthetic native tokens.
11622 rejected mutations per compiler plus 31 synthetic rejection
cases. Consistent repeat-token identity and exact PWL route masks
accepted; incompatible repeated token rejected. CTest registers
the synthetic regression. Full corpus needs explicit MAT1/TSL1 args.
Test harness uses prior verbatim MaterialRuns parser prefix, not
Windows headers. Actual COM checks and complete Win32 build not
executed here. No new game Draw or destruction validation; 336/818,
482 records and 814 models remain, generation16/OWN9 unchanged.
