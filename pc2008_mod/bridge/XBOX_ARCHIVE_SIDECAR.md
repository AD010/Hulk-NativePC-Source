# Original Xbox archive sidecar (experimental)

Keep original PC data and HULK.EXE. Place original Xbox INDEX.IND,
TEXTURES.ARC and TEXSTREA.ARC under HulkBridge/Xbox360 alongside the
existing HulkPC.asi and its loader at game root. No Python or FXC is
needed for the new BC1/BC3 on-demand texture path. An existing prepared
DDS cache takes precedence. The ASI checks the original PC/Xbox index
SHA256, ARC directory end, original resource name CRC and exact original
DDS identity, then reads and untile-converts only a needed compatible
texture. Unsupported entries fall back to the original PC load.
Same-resolution artwork remains a separate opt-in. PC interface prefixes
are excluded. Movies remain untouched; user reports cross-version movies
are compatible. No independent movie playback test.

On-demand conversion uses a bounded 32 MiB in-process LRU cache and checks
case-insensitive PC/Xbox resource names in addition to CRC. It also persists DDS in HulkBridge/cache/textures-v1 by default. Each
entry is keyed by exact PC DDS SHA256, resident and stream SHA256 and
codec version, with payload digest and shape validation. Atomic writes
avoid exposing partially written entries. Original archives are still
read and hashed to verify the cache; disk space is not yet quota-managed.
Cache can be deleted with the game closed. Previous offline cache remains supported. This is not an automatic loader of all
Xbox assets: shaders, models, physics, datasets and new scene passes
remain unconverted. C++ regression added for original-layout synthetic
BC1 input; Windows compilation, tests, real game execution not verified.

Persistent cache source changes are not yet compiled or executed. Local
container returns ClientError, including for simple shell commands.

## Shared all-group source catalog

The runtime now decodes all groups in the pinned original index, associates
each nonempty group with its bounded original ARC, and provides category/hash
reads to consumers. Objects, Havoks, HavokMopps, WaveBanks, Sounds,
FmodProjects, Models, ShaderEffects, Datasets and other groups are no longer
excluded at index parsing. The path accepts HulkBridge/Xbox360 or its Data
subdirectory without mixing source families. The texture converter uses
this shared catalog rather than its previous two-group parser. All other
categories still need their format-specific PC conversion and live loader
integration. The name convention and matching indexed end are structural
checks, not cryptographic authentication of every ARC payload. No raw
Xbox record is redirected to a PC loader. Portable multi-category regression
added; compile and runtime remain unverified.
