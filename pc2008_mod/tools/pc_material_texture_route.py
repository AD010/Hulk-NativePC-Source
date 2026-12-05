"""Texture-slot correspondence for the witnessed retail PC material wire.

The final texture ID is loaded by HULK.EXE 0x5d7843, not padding.
A route is only valid when every nonzero native ID identifies a unique
source slot. This does not establish shader or sampler equivalence.
"""
from dataclasses import dataclass
import struct


@dataclass(frozen=True)
class TextureRoute:
    counted: tuple
    extra: int | None
    tail: bytes
    source_count: int

    def apply(self, source_ids, texture_exists):
        if len(source_ids) != self.source_count:
            raise ValueError('source texture count changed')
        if any(not isinstance(t, int) or not 0 < t <= 0xffffffff for t in source_ids):
            raise ValueError('invalid source texture ID')
        counted = tuple(source_ids[i] for i in self.counted)
        extra = 0 if self.extra is None else source_ids[self.extra]
        if not all(texture_exists(t) for t in (*counted, extra) if t):
            raise ValueError('unindexed native texture dependency')
        return counted, struct.pack('<I', extra) + self.tail


def make_texture_route(source_ids, native_ids, native_tail):
    if len(source_ids) > 7 or len(native_ids) > 2 or len(native_tail) != 53:
        raise ValueError('material texture route shape')
    if any(not isinstance(t, int) or not 0 < t <= 0xffffffff for t in (*source_ids, *native_ids)):
        raise ValueError('invalid texture ID')
    def index(t):
        if source_ids.count(t) != 1:
            raise ValueError('native texture has no unique source slot')
        return source_ids.index(t)
    extra, = struct.unpack_from('<I', native_tail)
    return TextureRoute(tuple(index(t) for t in native_ids),
                        index(extra) if extra else None,
                        bytes(native_tail[4:]), len(source_ids))
