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
case-insensitive PC/Xbox resource names in addition to CRC. It does not yet
persist generated DDS across restarts; previous offline cache remains supported. This is not an automatic loader of all
Xbox assets: shaders, models, physics, datasets and new scene passes
remain unconverted. C++ regression added for original-layout synthetic
BC1 input; Windows compilation, tests, real game execution not verified.
