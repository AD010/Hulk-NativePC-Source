# Original PC descriptor wire/runtime correction

The original 005a369c reader writes the initial 16 bytes of an effect
parameter group sequentially, then the next four wire bytes into runtime
+0x18..+0x1b, then the final eight into +0x10..+0x17. The name and encoded
parameter arrays remain in their serialized order. Existing source SHA pins
in Sm3SharedMaterial and Sm3OriginalPcMaterial identify the *serialized*
descriptor. They cannot authenticate a raw memory descriptor. 18 of 19
distinct original PC group-1 schemas differ between the two layouts.
The existing original PC group-2 lighting reader also compared wire bytes
directly with memory and therefore rejected the actual schema.

Normalize the authenticated native descriptor into the existing wire order
before checking these three routes. The group-0 reader already checks the
runtime hash and is unchanged. The parameter ID accessor at 005a34de masks
with 0x3ff, rather than 0x1ff; correct only the PC parameter word accessor,
not the separate packed shader run register mask (0x1ff).

The new read-only audit ran on the actual saved, pinned original PC EXE,
both original indexes and both ShaderEffects archives: 36 PC and 233 USA
effects, all source records consumed exactly. The 42-name/83-slot group-0
schema is byte-identical after endian normalization across all 269 effects.
The wire SHA is 62043eac7657ee1561fdb236129c07d8c45ebefbcf17452cb32b5cbd074f8db9;
its independently reconstructed PC runtime SHA is c338f01348e89dbceb569f47382e3442d98579043c730e3234455e185dc06b2d,
confirming the preexisting global pin. Generated private material fixtures
match the old fixture stream byte-for-byte. The new exact material capture
header and fixture test passed GCC and Clang C++20 with -Wall -Wextra -Werror
and ASan/UBSan on all 35 nonempty source effects, including rejection of
the incorrect wire layout in memory. Shared and light regression fixtures
are updated to reproduce the actual memory layout; these latter integrated
tests and the full Windows ASI have not run in this pass. Direct execution
of original x86 machine code was not possible in the local environment
(32-bit ELF execution is rejected); the original instructions were
disassembled and their operand bytes independently checked instead.

This fixes an actual admission blocker for the existing experimental Draw
and light capture. It does not reconstruct the different Xbox light
producer, complete the full shader or destruction runtime, or establish
gameplay parity. No new archive generation, no default enable, no workflow
change or release ZIP.
