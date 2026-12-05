# Original PC material factory and tagged wrapper recovery

Original HULK.EXE SHA256
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
Actual x86 disassembly and vtable reads, not a guessed pointer layout.
005C6B82 reads the serialized class and invokes factory vtable +18.
007FBA68+18 = 005C5FDF, which calls +14 = 005979FD, then instance
+1C. 005979FD allocates 0x80 bytes, calls 00597982, and stores factory
at instance +2C. 00597982 sets instance vtable 007FC2C0 and secondary
007FC2B0. Factory base 005C6CD8 stores type +0C, mode +10 and
case-sensitive class CRC +18 (005FF000). The six actual OWN4 native
classes are registered through 005C5EAE with the following exact tuples
(class, type, mode, count): bb1a407d/81/7/623, 80b5ae7b/8a/7/16,
54893704/201/3/3, 1e91b48a/202/3/3, 61d217b2/81/7/26,
a9d2b907/201/3/165. All use 007FBA68 factory vtable. Original
surface loader 005B3833..005B3844 stores the returned instance at
surface +0C. Draw call 005C6412 uses shader +30 and item virtual +30.

The actual virtual getter at 007FC2C0+30 is 0058D52B, bytes
8b4134a801740483e0fec38b00c3. It returns item+34 masked by ~1 when
tagged, otherwise dereferences the pointer at +34. The previous
OriginalDrawMaterial handled only simple MOV/RET getters and therefore
rejected this exact getter. Add explicit code/vtable verification,
double-read consistency, and bounded read of the two original pointer
forms. Preserve the old simple getter path. In the existing live owner
observer, verify the native material's factory identity and exact
registered class/type/mode before recording a mesh owner. A substituted
factory or a fallback cannot silently become an Xbox owner. No claim
that all live calls will satisfy this stricter identity check.

Original code digests:
- 005979FD (37 bytes) 984ecc2833ceb4c7f59ebf111f6f51bcb849a952b1dc20ed5a459b09d5c06bd1
- 00597982 (36 bytes) aad21d7249f63dfdbe05d6fcedf02d5798fd71652287b115b93f6e893c533ed0
- 005C6CD8 (98 bytes) 7e543079817a515472b425dde7d4864146c90135d0bb26e21920535ea345ca24
- 0058D52B (14 bytes) efa632fdce0a7d58329b8c0294786303300056dd578bbe2641bc559730a56613

Actual local test compiled and run with GCC and Clang C++20 -O2
-Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all.
Each passed 378 corrupt/changing fixture cases, both tagged and
indirect success paths for six classes, and all 836 actual OWN4
catalog class IDs exercised using synthetic object memory. OWN4
SHA256 checked. Tested helper/test Git blobs
cc5a35ddc57903a0304cdb27d94212442753f3d9 and
0d2d6224d8d8b9c3f4f439688027f65894bba555. No real process memory
trace, full Windows integration build, shader replacement, or gameplay
proof. No new direct closure (181/818), changes to data archives,
default activation, or Release workflow. Parallel animation checkpoint
09 and later cleanup changes retained. The new reader supplies the
original PC wrapper only, not dynamic Xbox light or bone values.
