#!/usr/bin/env python3
"""Map the original Hulk PC 2008 D3D9 shaders to exact runtime HLSL override IDs.

No copyrighted bytecode is exported: only names, hashes, sizes, offsets.
Raw Xbox Xenos programs are NEVER accepted as D3D9 shader replacements.
"""
from pathlib import Path
import argparse, hashlib, json, struct
from build_hulk_pc_bridge import hash256,parse_index,SHA256_PC_INDEX,parse_arc_footer
from d3d9_programs import scan_programs,VERSIONS

def fnv32(b:bytes):
    value=2166136261
    for x in b:value=((value^x)*16777619)&0xffffffff
    return value

def crc32(b:bytes):
    import zlib
    return zlib.crc32(b)&0xffffffff

def pc_shader_programs(index:bytes,archive:bytes):
    if hash256(index)!=SHA256_PC_INDEX:raise ValueError('Not the validated original PC 2008 index')
    records=dict(parse_index(index))['ShaderEffects']
    directory,_=parse_arc_footer(archive,records) # Require original verified ARC directory too.
    result=[]
    for key,(at,length,reserved) in sorted(records.items()):
        if reserved or at<4 or length<=0 or at+length>directory:raise ValueError('Corrupt original D3D9 effect extent')
        chunk=archive[at:at+length]
        terminator=chunk.find(b'\0',0,128)
        if terminator<1:raise ValueError('Missing original effect name')
        name=chunk[:terminator].decode('ascii')
        vcounts={'VS':0,'PS':0}
        found=[]
        for start,end,version in scan_programs(chunk):
            stage=VERSIONS[version]
            binary=chunk[start:end]
            ordinal=vcounts[stage]
            vcounts[stage]+=1
            found.append({'effect_hash':f'{key:08X}','effect_name':name,
                          'stage':stage,'stage_ordinal':ordinal,
                          'pc_shader_model':'2_0' if version&0xffff==0x200 else '3_0',
                          'original_shader_bytes':len(binary),
                          'original_archive_offset':at+start,
                          'original_bytecode_sha256':hash256(binary),
                          # Legacy split HulkShader ASI lookup retained for old tooling.
                          'override_hlsl_filename':f'{stage}_{fnv32(binary):08X}_{crc32(binary):08X}_{len(binary):08X}.hlsl',
                          # Unified HulkPC.asi currently supports PS only.
                          'runtime_override_hlsl_filename':('PS_'+hash256(binary)+'.hlsl') if stage=='PS' else None,
                          'runtime_override_binary_filename':('PS_'+hash256(binary)+'.bin') if stage=='PS' else None})
        if found and vcounts['VS']!=vcounts['PS']:
            raise ValueError('Original PC ShaderEffect missing VS or PS')
        result.extend(found)
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pc-index',required=True,type=Path)
    p.add_argument('--pc-shaderef',required=True,type=Path)
    p.add_argument('--output',required=True,type=Path)
    a=p.parse_args()
    payload=pc_shader_programs(a.pc_index.read_bytes(),a.pc_shaderef.read_bytes())
    result={'platform':'Original Hulk PC 2008 D3D9','shader_count':len(payload),
            'shader_stages':{'VS':sum(p['stage']=='VS' for p in payload),
                             'PS':sum(p['stage']=='PS' for p in payload)},
            'runtime_hlsl_validated':False,'shaders':payload}
    a.output.write_text(json.dumps(result,indent=2)+'\n')
    print(f'Mapped {len(payload)} original PC shader programs; no original bytes exported')
if __name__=='__main__':main()
