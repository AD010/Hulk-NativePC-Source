#!/usr/bin/env python3
"""Prove retail player audio aliases without altering original PC slot IDs.

The same numeric slot can denote different characters on the two platforms.
Only exact FEV and FSB payload witnesses authorize an offline alias. This is
not a live player-selection hook or an installation-ready dataset rewrite.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib

import audit_pc_world_witnesses as evidence
from pc_dataset_codec import decode, need

PINS = {
    'pc_index': '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'xb_index': 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'pc_fev': '808024cd0a6953dae8f9ec797a3cd18d7f13b570cef0dc2b9d16a8ceecbb0901',
    'xb_fev': '133a9d3e19664b8ddc9174c5fa869d0b7f01da6611490d18502d28101b320956',
    'pc_wave': '11ab3f9598fbba98f5bc5bb97ccfef7f4d5140ea4d4e2768f4aa928970a019d8',
    'xb_wave': 'f4cd0127cd51472813eb800b5b9bedddf09a98d4509606b17be664c62a930f8c',
    'pc_datasets': 'c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3',
    'pc_models': '7823900ab4c24a0155726bd28137f6137f227edc212bac8bdbc75d2887a7a94d',
    'xb_models': 'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
}
STEM = b'playerlist_playerslist_vplayers__'
PAIRS = ((5, 4, 20, b'joefixit_model'), (6, 5, 24, b'professor_model'),
         (7, 6, 21, b'maestro_model'))


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def label(slot):
    return STEM + str(slot).encode('ascii') + b'__dataset'


def crc(name):
    return zlib.crc32(name.upper())


def fev_alias(raw, src, dst):
    """Convert only the outer resource ID and length-preserving project names."""
    need(len(src) == len(dst) and src != dst, 'project alias name extent')
    head = b'\x01' + src + b'\0'
    need(raw.startswith(head + struct.pack('>I', crc(src)) + b'FEV1\0\0,\0'),
         'original Xbox FEV envelope')
    at = len(head)
    # Every occurrence of the source label must be a whole project name or
    # a qualified bank name. The inner FEV is already little-endian.
    count = raw.count(src)
    need(count >= 6 and dst not in raw, 'FEV alias name occurrences')
    result = raw[:at] + struct.pack('<I', crc(dst)) + raw[at+4:]
    result = result.replace(src, dst)
    back = result.replace(dst, src)
    back = back[:at] + struct.pack('>I', crc(src)) + back[at+4:]
    need(back == raw and result.count(dst) == count, 'FEV alias roundtrip')
    return result


def wave_alias(raw, src, dst, samples):
    need(len(src) == len(dst) and src != dst, 'bank alias name extent')
    head = src + b'.fsb\0'; at = len(head)
    need(raw.startswith(head + struct.pack('>II', crc(src), 1) + b'FSB3'),
         'original Xbox FSB envelope')
    fsb = raw[at+8:]
    n, h, size, version, flags = struct.unpack_from('<5I', fsb, 4)
    need(n == samples and h == 80*n+8 and 24+h+size == len(fsb)
         and (version, flags) == (0x30001, 0), 'FSB sample inventory')
    return dst + b'.fsb\0' + struct.pack('<II', crc(dst), 1) + fsb


def prove(raw):
    need(set(raw) == set(PINS) and all(sha(raw[k]) == v for k,v in PINS.items()),
         'original retail generation identity')
    p = evidence.groups(raw['pc_index'], '<')
    x = evidence.groups(raw['xb_index'], '>')
    for group, name in (('FmodProjects','fev'), ('WaveBanks','wave'), ('Models','models')):
        evidence.checked_arc(raw['pc_'+name], p[group])
        evidence.checked_arc(raw['xb_'+name], x[group])
    evidence.checked_arc(raw['pc_datasets'], p['Datasets'])
    result = []
    for xb_slot, pc_slot, samples, model in PAIRS:
        src, dst = label(xb_slot), label(pc_slot)
        xb_key, pc_key = crc(src), crc(dst)
        xb_fev = evidence.record(raw['xb_fev'], x['FmodProjects'], xb_key)
        pc_fev = evidence.record(raw['pc_fev'], p['FmodProjects'], pc_key)
        need(fev_alias(xb_fev, src, dst) == pc_fev, 'FEV byte identity')
        sb, db = src+b'_preloadsamples_1', dst+b'_preloadsamples_1'
        sk, dk = crc(sb), crc(db)
        xb_bank = evidence.record(raw['xb_wave'], x['WaveBanks'], sk)
        pc_bank = evidence.record(raw['pc_wave'], p['WaveBanks'], dk)
        need(wave_alias(xb_bank, sb, db, samples) == pc_bank, 'FSB byte identity')
        ds = evidence.record(raw['pc_datasets'], p['Datasets'], pc_key)
        name, groups = decode(ds, '<', p, pc_key)
        embedded = {g:dict(rows) for _,g,rows in groups}
        need(name == dst and embedded['FmodProjects'] == {pc_key:pc_fev}
             and embedded['WaveBanks'] == {dk:pc_bank}, 'native dataset audio identity')
        mid = crc(model)
        pm = evidence.record(raw['pc_models'], p['Models'], mid)
        xm = evidence.record(raw['xb_models'], x['Models'], mid)
        need(embedded['Models'] == {mid:pm} and
             pm.startswith(b'\x01\0\0\0\0\0'+model+b'\0') and
             xm.startswith(b'\0\x01\0\0\0\0'+model+b'\0'), 'player model identity')
        # Do not authorize replacement of the existing, differently owned slot.
        same_slot = evidence.record(raw['pc_fev'], p['FmodProjects'], xb_key)
        need(same_slot != pc_fev, 'same-slot alias ambiguity')
        result.append({'xbox_slot':xb_slot,'pc_slot':pc_slot,'samples':samples,
                       'xbox_project':xb_key,'pc_project':pc_key,
                       'xbox_bank':sk,'pc_bank':dk,'pc_dataset':pc_key,
                       'model_id':mid,'model_name':model.decode('ascii'),
                       'pc_model_sha256':sha(pm),'xbox_model_sha256':sha(xm),
                       'pc_quickdatas':sorted(embedded['QuickDatas']),
                       'xbox_fev_sha256':sha(xb_fev),'pc_fev_sha256':sha(pc_fev),
                       'xbox_bank_sha256':sha(xb_bank),'pc_bank_sha256':sha(pc_bank)})
    need(sum(row['samples'] for row in result) == 65, 'alias sample census')
    return {'format':'HulkPC-player-audio-crosswalk-v1','source_pins':PINS,
            'records':result,'exact_alias_projects':len(result),'exact_alias_samples':65,
            'pc_dataset_payloads_verified':True,'automatic_runtime_redirect_approved':False,
            'installation_approved':False}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in PINS:
        parser.add_argument('--'+key.replace('_','-'), type=Path, required=True)
    args = parser.parse_args()
    report = prove({k:getattr(args,k).read_bytes() for k in PINS})
    print(json.dumps(report, indent=2))
