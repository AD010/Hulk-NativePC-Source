"""Restore original Xbox sign UVs inside the authenticated PC static mesh.

Only the paired Stark Tower source texture and exact original mesh are
supported. Never transfer Xenos declarations or change PC material/physics.
"""
import hashlib
import json
import math
import struct
from pathlib import Path

MODEL = 0x506a4427
TEXTURE = 0x091f19ea
PC_MODEL_SHA = '5cc1dbdac45962e5242381ea20b726f249795a32bc6165d4e88b38d7f8bdb674'
XB_MODEL_SHA = '64ee25fe0df87986dca5c40ead30757b84b89f9c25bbbf50a235ba3dd05c3a66'
NAME = b'p_city_marvel_stark_tower_sign'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def convert(pc, xbox):
    if sha(pc) != PC_MODEL_SHA or sha(xbox) != XB_MODEL_SHA:
        raise ValueError('unsupported original Stark Tower sign model')
    # EoR source mesh fields verified against both original records.
    # The 60-byte prefix contains the model and single material identity.
    p, x = pc[60:], xbox[60:]
    if (struct.unpack_from('<I', p, 48)[0] != TEXTURE or
        struct.unpack_from('>II', x, 56) != (TEXTURE, TEXTURE) or
        struct.unpack_from('<II', p, 176) != (48, 32) or
        x[152:155] != b'\x00\x00\x30' or
        struct.unpack_from('>I', x, 155)[0] != 32 or
        struct.unpack_from('<48H', p, 184) != struct.unpack_from('>48H', x, 159)):
        raise ValueError('sign material or topology mismatch')
    result = bytearray(pc)
    for i in range(32):
        po, xo = 280 + 52*i, 255 + 28*i
        if struct.unpack_from('<3f', p, po) != struct.unpack_from('>3f', x, xo):
            raise ValueError('sign position mismatch')
        uv = struct.unpack_from('>4e', x, xo+12)
        if not all(math.isfinite(v) and 0 <= v <= 1 for v in uv) or uv[2:] != (0, 0):
            raise ValueError('invalid sign UV')
        # Expand the source half UV values to the existing native float4.
        # Keep positions, packed normals, secondary UV, color and bounds.
        struct.pack_into('<4f', result, 60+po+16, *uv)
    return bytes(result)


def paired_texture_row(report, decoded_report):
    """Require a changed native resident texture for the restored sign UVs."""
    import build_hulk_pc_bridge as world
    rows=[r for r in report['groups']['Textures'] if world.resource_key(r['resource_hash'])==TEXTURE]
    source=[r for r in decoded_report['replacements'] if int(r['resource_hash'],16)==TEXTURE]
    if (len(rows)!=1 or len(source)!=1 or
            rows[0].get('resident_changed') is not True or
            source[0]['source_mips']!='stream_and_resident'):
        raise ValueError('full original sign texture stream and changed paired TXFL required')
    if ('runtime_dds_path' in rows[0] or 'runtime_dds_sha256' in rows[0]) and (
            'runtime_dds_path' not in rows[0] or
            rows[0].get('runtime_dds_sha256')!=source[0]['xbox_dds_sha256']):
        raise ValueError('sign texture source identity mismatch')
    return rows[0]


def stage(pc_index, pc_models, xb_index, xb_models, region, texture_manifest, decoded_report, out):
    import build_hulk_pc_bridge as world
    import xbox_texture_to_dds as codec
    if region != 'usa':
        raise ValueError('sign model codec requires the verified USA source')
    raw=pc_index.read_bytes()
    if sha(raw)!=world.SHA256_PC_INDEX:
        raise ValueError('wrong original PC index')
    p=dict(world.parse_index(raw)); x=codec.read_index(xb_index,region)
    report=json.loads(texture_manifest.read_text(encoding='utf-8'))
    # The unified converter generates this manifest from the actual source
    # texture. Do not move UVs unless that same texture has an exact PC TXFL
    # override, not just a loose DDS which a driver may reject.
    paired_texture_row(report, decoded_report)
    with codec.ArchiveReader(pc_models,p['Models']) as reader:
        original=reader.read(MODEL)
        needle=struct.pack('<I',TEXTURE)
        # The original texture is unique to this model in the model bank.
        # Fail closed if the source bank has another model using its ID.
        if any(needle in reader.read(k) for k in reader.keys_in_file_order() if k!=MODEL):
            raise ValueError('ambiguous original sign texture ownership')
    with codec.ArchiveReader(xb_models,x['Models']) as reader:
        converted=convert(original,reader.read(MODEL))
    out.mkdir(parents=True,exist_ok=False)
    (out/'sign.bin').write_bytes(converted)
    (out/'world.json').write_text(json.dumps({'format':'HulkBridgePC-world-v1','platform':'PC_D3D9',
        'groups':{'Models':[{'resource_hash':MODEL,'pc_payload_path':'sign.bin','sha256':sha(converted),
        'dependencies':[{'group':'Textures','resource_hash':TEXTURE}]}]},
        'candidate_only':True,'live_game_verified':False},indent=2)+'\n',encoding='utf-8')
    return out/'world.json'
