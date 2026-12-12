# XEX hkThreadMemory and page-provider reverse-engineering evidence

Status: recorded from the USA XEX PPC disassembly and the single-page
allocate/return/reallocate trace supplied for this project. These
observations describe the Xbox 360 implementation, not the PC runtime ABI.

## Main subsystem arena

The caller at 0x822C2038 prepares arguments immediately before calling
0x82603B28:

| PPC register | Value | Meaning |
|---|---:|---|
| r3 | 0x00100000 | subsystem budget |
| r4 | 0x01A00000 | main arena size (26 MiB) |

The callee obtains the arena through 0x826B4320, creates a 0x18-byte
page-provider object through 0x828ECB70, and passes it to the backend
constructor at 0x828EC520. The separate later allocation is 0x000FA000;
it is not 0x00F0A000.

## Per-thread page lifecycle

1. Construct hkThreadMemory and bind it to TLS.
2. Configure the original local buffer through 0x824CF400.
3. Enter the overflow path through 0x828ECBB0.
4. Obtain an 8192-byte-class page through 0x824CFB28 and 0x824CFA08.
5. Return it through 0x828ECBF8, 0x824CFC08 and 0x824CFA88.
6. Allocate again and receive the same address, 0x10010010.
7. Release the cache through 0x824CF7C8.

The observed free-list membership after return and the identical address
on the second allocation establish the tested single-page reuse path.
The final cache release returns the block to the lower-level backend.

## Boundary with the PC bridge

The PC bridge is a 32-bit x86 ASI loaded into the original PC HULK.EXE.
Its resource path redirects PC-format index.ind and ARC files; it does
not execute PPC code or instantiate the Xbox page-provider. The addresses
above, the 26-MiB arena and the 8192-byte page class must therefore not
be copied into the PC process as constants.

To port allocator semantics correctly, the PC executable needs its own
x86 call-site and object-lifetime trace: allocator entry points, TLS
ownership, page size/class selection, free-list structure, backend
release, alignment, and error behavior. The Xbox trace is evidence for
the original console backend contract only. It does not prove that the
PC port uses the same allocator, page size, or thread-memory ABI.
