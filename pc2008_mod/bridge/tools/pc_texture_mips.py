"""Select authentic BC mip levels without resampling or changing PC metadata."""

def select_pc_mip_blocks(old, source, dds_info):
    w, h, count, fmt = dds_info(old)
    W, H, levels, source_fmt = dds_info(source)
    if fmt != source_fmt:
        raise ValueError('PC and Xbox BC formats differ')
    if W < w or H < h or W*h != H*w:
        raise ValueError('Source texture aspect or extent differs')
    block = 8 if fmt == 0x31545844 else 16
    offset = 128
    for level in range(levels):
        sw, sh = max(1, W >> level), max(1, H >> level)
        size = ((sw+3)//4)*((sh+3)//4)*block
        if (sw, sh) == (w, h):
            if levels-level < count:
                raise ValueError('Source lacks required original PC mip levels')
            # Dimensions and format match; each subsequent mip has the same
            # block extent as the PC chain. Preserve the original DDS header.
            result = source[offset:offset+len(old)-128]
            if len(result) != len(old)-128:
                raise ValueError('Source mip block extent mismatch')
            return result
        offset += size
    raise ValueError('No exact original PC mip extent in Xbox source')
