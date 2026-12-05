"""Exact original paired rigid 64-byte vertex layout, scoped to class 9c0bdd6e.

Original PC pairs have TEXCOORD1=(1,1,1,1), TEXCOORD2=(0,0,0,0).
No fabricated UVs for other classes or declarations. Same-topology witnesses
must all agree; caller validates the original archive identities.
"""
from collections import defaultdict
import numpy as np

SOURCE_CLASS = 0x9c0bdd6e
NATIVE_CLASS = 0xbb1a407d
SOURCE_DECL = bytes.fromhex('0200000c10060010100300142e05001c00050100')
NATIVE_DECL = bytes.fromhex('0200000c040300100305002003050130030502')
OPS = (('position', 0, 0, 12), ('reverse', 12, 16, 4),
       ('half', 16, 20, 16), ('ones', 32, 0, 16), ('zeros', 48, 0, 16))
LAYOUT = (NATIVE_DECL, 64, OPS)


def matches_source(source_class, mesh):
    return (source_class == SOURCE_CLASS and mesh[1] == SOURCE_DECL and
            mesh[2] == 32 and not mesh[7])


class RigidUV2Witness:
    def __init__(self):
        self.observations = defaultdict(list)

    def observe(self, model, source_class, native_class, source, native,
                source_raw, native_raw, topology, lanes):
        if not matches_source(source_class, source) or native_class != NATIVE_CLASS:
            return
        # All original same-topology pairs in this exact family participate,
        # including incompatible target declarations and lane values as vetoes.
        valid = native[1] == NATIVE_DECL and native[2] == 64 and not native[7]
        valid = valid and source[3:5] == native[3:5] and topology(source_raw, source, '>') == topology(native_raw, native, '<')
        if valid:
            normal = lanes(source_raw, source, '>', 'u1', 4, 16)[:, ::-1]
            actual = lanes(native_raw, native, '<', 'u1', 4, 12)
            uv = lanes(source_raw, source, '>', 'f2', 4, 20)
            pc_uv = lanes(native_raw, native, '<', 'f4', 4, 16)
            lower = np.nextafter(uv, np.float16(-np.inf)).astype(np.float32)
            upper = np.nextafter(uv, np.float16(np.inf)).astype(np.float32)
            valid = (np.array_equal(normal, actual) and np.isfinite(uv).all() and
                     np.isfinite(pc_uv).all() and np.all((pc_uv >= lower) & (pc_uv <= upper)) and
                     np.all(lanes(native_raw, native, '<', 'u4', 4, 32) == 0x3f800000) and
                     np.all(lanes(native_raw, native, '<', 'u4', 4, 48) == 0))
        self.observations[model].append(bool(valid))

    def select(self, source_class, native_class, mesh):
        if (not matches_source(source_class, mesh) or native_class != NATIVE_CLASS or
                len(self.observations) < 2 or not all(v for rows in self.observations.values() for v in rows)):
            return None
        return LAYOUT


def expand_rigid_uv2(raw, mesh, prefix_converter):
    """Emit the witnessed 64-byte layout using the existing exact prefix codec."""
    if mesh[1] != SOURCE_DECL or mesh[2] != 32 or mesh[7] or not 3 <= mesh[3] <= 65535:
        raise ValueError('not a witnessed rigid UV2 source layout')
    prefix = prefix_converter(raw, mesh, 48, OPS[:-1])
    if len(prefix) != mesh[3] * 48:
        raise ValueError('invalid UV2 vertex prefix extent')
    result = np.zeros((mesh[3], 64), dtype=np.uint8)
    result[:, :48] = np.frombuffer(prefix, dtype=np.uint8).reshape(mesh[3], 48)
    return result.tobytes()
