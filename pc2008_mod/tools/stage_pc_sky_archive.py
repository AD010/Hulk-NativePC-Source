#!/usr/bin/env python3
"""Private native animation ARC candidate; Xbox skeleton parity is unverified."""
import argparse
import json
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import sky_animation_codec as sky

ARC_PINS=(
    'ff2b0c3423e99602d9301f07657d25ea7064ae6f65d713afd2cd9d347ee06bd4',
    '4b2c6d1c4989744cce4eff39f63343f982a38718e71b7d2dec9b4e4136e24a02',
    '9f82204eff7d0842434db1880c81efd89944712acaeb065e9a72d4d72ab38c0f',
)
CLIP_PIN='4fa55a2db01d047735d65be8548c59c553a518586165dbd743ca4d0cc864adca'


def pack(index,arc,payload):
    sky.need(sky.sha(index)==sky.PC_INDEX_SHA and sky.sha(arc)==ARC_PINS[0] and
             sky.sha(payload)==CLIP_PIN,'wrong sky input generation')
    original=world.parse_index(index);rows=dict(dict(original)['Animations'])
    off,size,_=rows[sky.KEY]
    sky.need(sky.sha(arc[off:off+size])==sky.PC_SHA,'original sky identity')
    end,names=world.parse_arc_footer(arc,rows)
    sky.need(world.pack_arc_footer(rows,names,end)==arc[end:],'original animation footer')
    result=bytearray(arc[:end]);rows[sky.KEY]=(len(result),len(payload),0)
    result.extend(payload);directory=len(result)
    result.extend(world.pack_arc_footer(rows,names,directory))
    struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    sky.need(result[4:end]==arc[4:end] and len(result)<=world.ARC_LIMIT,
             'original animation payload region changed')
    final=[(n,rows if n=='Animations' else r) for n,r in original]
    packed=world.pack_index(final)
    sky.need(world.parse_index(packed)==final,'animation index roundtrip')
    return bytes(result),packed


def prepare(pc_index,pc_animation_arc,pc_skeleton_arc,xbox_index,xbox_animation_arc,out):
    sky.need(tuple(sky.sha(p.read_bytes()) for p in
             (pc_animation_arc,pc_skeleton_arc,xbox_animation_arc))==ARC_PINS,
             'wrong original animation archive generation')
    payload,report=sky.convert(*sky.source_records(pc_index,pc_animation_arc,
                  pc_skeleton_arc,xbox_index,xbox_animation_arc))
    arc,index=pack(pc_index.read_bytes(),pc_animation_arc.read_bytes(),payload)
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    sky.need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    report.update(format='HulkPC-sky-archive-candidate-v1',
                  files={'ANIMATIO.ARC':sky.sha(arc),'index.ind':sky.sha(index)},
                  original_other_animations_preserved=True,installation_approved=False)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'ANIMATIO.ARC').write_bytes(arc);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pc-index','pc-animation-arc','pc-skeleton-arc','xbox-index','xbox-animation-arc','out'):
        p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    print(json.dumps(prepare(a.pc_index,a.pc_animation_arc,a.pc_skeleton_arc,
                             a.xbox_index,a.xbox_animation_arc,a.out),indent=2))
