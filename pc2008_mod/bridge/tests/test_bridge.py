import copy,hashlib,json,struct,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import build_hulk_pc_bridge as bridge
from map_pc_d3d9_shaders import fnv32,crc32

GROUPS=['Objects','QuickDatas','QDMetadatas','PclEffects','Actions','Skeletons',
        'Models','Havoks','HavokMopps','NavMeshes','Animations','Fonts','Shaders',
        'ShaderEffects','Textures','Sounds','PS2Sounds','Samples','AudioStreams',
        'Binaries','TexStreams','SurfaceDatas','ToneMapCurves','Datasets',
        'FmodProjects','WaveBanks']

def sample_model(name):
    raw=b'\x01\0\0\0\0\0'+name.encode()+b'\0'+b'\0'+struct.pack('<I',1)
    return raw+b'first_surface\0'+(b'\0'*64)

def sample_shader(version):
    return struct.pack('<14I',version,0x0008fffe,0x42415443,28,0,version,0,28,0,0,
                       0x02000001,0x800f0000,0xa0e40000,0xffff)

class BridgeTests(unittest.TestCase):
    def test_arc_name_boundary(self):
        entries={1:(4,1,0)}
        directory=5
        prefix=struct.pack('<I',directory)+b'X'
        stamp=bytes(range(1,9))
        for length in (1,239,240):
            with self.subTest(length=length):
                names={1:(b'A'*length,stamp)}
                footer=bridge.pack_arc_footer(entries,names,directory)
                self.assertEqual(bridge.parse_arc_footer(prefix+footer,entries),(directory,names))
        for length in (0,241):
            with self.subTest(length=length):
                name=b'A'*length
                with self.assertRaises(ValueError):
                    bridge.pack_arc_footer(entries,{1:(name,stamp)},directory)
                raw=prefix+struct.pack('<IIII',1,1,4,1)+name+b'\0'+stamp
                raw+=b'\0'*(-len(raw)%32)
                with self.assertRaisesRegex(ValueError,'Malformed original ARC resource name'):
                    bridge.parse_arc_footer(raw,entries)
    def test_pc_index_group_roundtrip(self):
        entries=[(name,{}) for name in GROUPS]
        sample=bridge.pack_index(entries)
        self.assertEqual(bridge.parse_index(sample),entries)
        self.assertEqual(bridge.pack_index(bridge.parse_index(sample)),sample)
        self.assertRaises(ValueError,bridge.parse_index,sample[:-2])
    def test_internal_arc_index_and_new_pc_models(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            name='test_eor_bridge_model'
            original=sample_model(name)
            key=bridge.crc_hash(name)
            data=bytearray(b'\0'*4+original)
            originals={key:(4,len(original),0)}
            names={key:(name.encode(),b'\x01'*8)}
            pos=len(data)
            data+=bridge.pack_arc_footer(originals,names,pos)
            struct.pack_into('<I',data,0,pos)
            old_arc=root/'models.arc';old_arc.write_bytes(data)
            original_index=bridge.pack_index([(n,originals if n=='Models' else {}) for n in GROUPS])
            index=root/'index.ind';index.write_bytes(original_index)
            previous_expected=bridge.SHA256_PC_INDEX
            try:
                bridge.SHA256_PC_INDEX=bridge.hash256(original_index)
                newname='test_eor_bridge_extra'
                payload=sample_model(newname)
                payload_file=root/'converted.bin';payload_file.write_bytes(payload)
                record={'resource_hash':f'0x{bridge.crc_hash(newname):08x}',
                        'pc_payload_path':str(payload_file),'sha256':bridge.hash256(payload)}
                manifest=root/'manifest.json';manifest.write_text(json.dumps({
                    'format':'HulkBridgePC-v1','platform':'PC_D3D9',
                    'category':'Models','records':[record]}))
                destination=root/'HulkBridge'
                report=bridge.build(index,old_arc,manifest,destination)
                self.assertEqual(report['virtual_index_entries'],2)
                self.assertEqual(report['records'][0]['kind'],'extra')
                valid=bridge.parse_index((destination/'index.ind').read_bytes())
                modeldict=dict(valid)['Models']
                new_arc=(destination/'data'/'MODELS.ARC').read_bytes()
                offset,names=bridge.parse_arc_footer(new_arc,modeldict)
                self.assertEqual(len(names),2)
                self.assertEqual(names[bridge.crc_hash(newname)][0],newname.encode())
                self.assertEqual(new_arc[4:pos],data[4:pos])
                self.assertEqual((destination/'HulkBridge.map').read_bytes(),
                                 bridge.HEADER+b'index.ind\nMODELS.ARC\n')
                self.assertEqual(new_arc[int.from_bytes(new_arc[:4],'little'):],
                                 bridge.pack_arc_footer(modeldict,names,offset))
                # Refuse raw Xbox endian model records even if checksum matches.
                bad=bytearray(payload);bad[0],bad[1]=0,1
                payload_file.write_bytes(bad)
                record['sha256']=bridge.hash256(bad)
                manifest.write_text(json.dumps({'format':'HulkBridgePC-v1',
                    'platform':'PC_D3D9','category':'Models','records':[record]}))
                with self.assertRaises(ValueError):
                    bridge.build(index,old_arc,manifest,root/'Rejected')
                self.assertFalse((root/'Rejected').exists())
            finally:
                bridge.SHA256_PC_INDEX=previous_expected
    def test_world_archive_transaction_and_dependency_closure(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);data=root/'original';data.mkdir()
            model=sample_model('world_model');mkey=bridge.crc_hash('world_model')
            shader=b'Ribbon\0'+sample_shader(0xfffe0200)+sample_shader(0xffff0200)+b'\0'*160
            skey=bridge.crc_hash('Ribbon')
            tables={}
            for group,name,key,payload in [('Models','world_model',mkey,model),('ShaderEffects','Ribbon',skey,shader)]:
                rows={key:(4,len(payload),0)};tables[group]=rows
                arc=bytearray(struct.pack('<I',4+len(payload))+payload)
                arc+=bridge.pack_arc_footer(rows,{key:(name.encode(),b'\0'*8)},len(arc))
                (data/bridge.CATEGORIES[group]).write_bytes(arc)
                (root/(group+'.bin')).write_bytes(payload)
            idx=bridge.pack_index([(g,tables.get(g,{})) for g in GROUPS])
            index=root/'index.ind';index.write_bytes(idx)
            previous=bridge.SHA256_PC_INDEX
            try:
                bridge.SHA256_PC_INDEX=bridge.hash256(idx)
                config={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9','groups':{
                    'Models':[{'resource_hash':mkey,'pc_payload_path':'Models.bin','sha256':bridge.hash256(model),
                        'dependencies':[{'group':'ShaderEffects','resource_hash':skey}]}],
                    'ShaderEffects':[{'resource_hash':skey,'pc_payload_path':'ShaderEffects.bin','sha256':bridge.hash256(shader),'dependencies':[]}]}}
                manifest=root/'world.json';manifest.write_text(json.dumps(config))
                out=root/'package'
                report=bridge.build_world_package(index,data,manifest,out)
                self.assertEqual(report['declared_dependency_edges'],1)
                self.assertFalse(report['installation_approved'])
                self.assertEqual((out/'HulkBridge.map').read_bytes(),
                    b'HULKBRIDGE-PC-world-v1\nindex.ind\nMODELS.ARC\nSHADEREF.ARC\n')
                final=dict(bridge.parse_index((out/'Data'/'index.ind').read_bytes()))
                for group in tables:
                    self.assertGreater(final[group][next(iter(tables[group]))][0],4)
                    bridge.parse_arc_footer((out/'Data'/bridge.CATEGORIES[group]).read_bytes(),final[group])
                config['groups']['Models'][0]['dependencies'][0]['resource_hash']=1
                manifest.write_text(json.dumps(config))
                with self.assertRaises(ValueError):bridge.build_world_package(index,data,manifest,root/'rejected')
                self.assertFalse((root/'rejected').exists())
            finally:bridge.SHA256_PC_INDEX=previous
    def test_large_texture_world_preserves_offsets_and_archive_size(self):
        import xbox_texture_to_dds as x
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);data=root/'original';data.mkdir()
            rows={};names={};records=[];arc=bytearray(b'\0'*4)
            # Above the former artificial 1000-record limit.
            for i in range(1002):
                name=f'wall_{i:04d}';key=bridge.crc_hash(name)
                prefix=b'TXFL'+name.encode()+b'\0'+b'\x11'*40
                old=prefix+x.make_dds(4,4,19,[b'\x01'*16])
                new=prefix+x.make_dds(4,4,19,[b'\x02'*16])
                rows[key]=(len(arc),len(old),0)
                names[key]=(name.encode(),b'\0'*8)
                arc.extend(old)
                if i<1001:
                    path=root/f'{key:08x}.txfl';path.write_bytes(new)
                    records.append({'resource_hash':key,'pc_payload_path':path.name,
                                    'sha256':bridge.hash256(new),'dependencies':[]})
            end=len(arc);struct.pack_into('<I',arc,0,end)
            arc.extend(bridge.pack_arc_footer(rows,names,end))
            src=data/'TEXTURES.ARC';src.write_bytes(arc)
            idx=bridge.pack_index([(g,rows if g=='Textures' else {}) for g in GROUPS])
            index=root/'index.ind';index.write_bytes(idx)
            manifest=root/'world.json';manifest.write_text(json.dumps({
                'format':'HulkBridgePC-world-v1','platform':'PC_D3D9',
                'groups':{'Textures':records}}))
            previous=bridge.SHA256_PC_INDEX
            try:
                bridge.SHA256_PC_INDEX=bridge.hash256(idx)
                output=root/'package';report=bridge.build_world_package(index,data,manifest,output)
                final=(output/'Data'/'TEXTURES.ARC').read_bytes()
                self.assertEqual(len(final),len(arc))
                self.assertEqual((output/'Data'/'index.ind').read_bytes(),idx)
                self.assertEqual(src.read_bytes(),bytes(arc))
                self.assertEqual(final[end:],arc[end:])
                self.assertEqual(len(report['groups']['Textures']['records']),1001)
                for row in records:
                    off,size,_=rows[row['resource_hash']]
                    self.assertEqual(final[off:off+size],(root/row['pc_payload_path']).read_bytes())
                untouched=bridge.crc_hash('wall_1001')
                off,size,_=rows[untouched]
                self.assertEqual(final[off:off+size],arc[off:off+size])
                # Aliased extents must not be overwritten.
                bad=dict(rows);keys=list(bad)
                bad[keys[1]]=bad[keys[0]]
                with self.assertRaises(ValueError):bridge.parse_arc_footer(arc,bad)
            finally:bridge.SHA256_PC_INDEX=previous
    def test_authenticated_extra_cube_with_original_texture_archive(self):
        from unittest.mock import patch
        import stage_pc_cube_maps as cubes
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);data=root/'original';data.mkdir()
            name=b'irridiance_sunset_e'
            hdr=struct.pack('<B2If2IBI',0,64,64,64.,1,4096,0,24704)
            dds=b'DDS '+struct.pack('<31I',124,0x81007,64,64,0,0,1,
                *([0]*11),32,4,0x35545844,0,0,0,0,0,0x1008,0xfe00,0,0,0)
            template=b'TXFL'+name+b'\0'+hdr+dds+b'\x01'*(6*4096)
            key=cubes.TEMPLATE_KEY
            newkey=bridge.crc_hash('new_cube')
            rows={key:(4,len(template),0)}
            raw=bytearray(struct.pack('<I',4+len(template))+template)
            raw.extend(bridge.pack_arc_footer(rows,{key:(name,b'\0'*8)},len(raw)))
            original=data/'TEXTURES.ARC';original.write_bytes(raw)
            idx=bridge.pack_index([(g,rows if g=='Textures' else {}) for g in GROUPS])
            index=root/'index.ind';index.write_bytes(idx)
            with patch.object(cubes,'TEMPLATE_SHA',cubes.sha(template)), \
                 patch.object(bridge,'SHA256_PC_INDEX',bridge.hash256(idx)):
                payload=cubes.encode_pc(template,b'new_cube',32,[bytes([i])*1024 for i in range(6)])
                with patch.object(cubes,'SOURCE',{newkey:('new_cube',32,'unused')}), \
                     patch.object(cubes,'OUTPUT',{newkey:cubes.sha(payload)}):
                    (root/'cube.txfl').write_bytes(payload)
                    manifest=root/'world.json'
                    row={'resource_hash':newkey,'pc_payload_path':'cube.txfl',
                         'sha256':bridge.hash256(payload),'dependencies':[]}
                    config={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9',
                            'groups':{'Textures':[row]}}
                    manifest.write_text(json.dumps(config))
                    out=root/'world'
                    report=bridge.build_world_package(index,data,manifest,out)
                    final=dict(bridge.parse_index((out/'Data'/'index.ind').read_bytes()))['Textures']
                    arc=(out/'Data'/'TEXTURES.ARC').read_bytes()
                    self.assertEqual(final[key],rows[key])
                    self.assertEqual(arc[4:4+len(template)],template)
                    off,n,_=final[newkey]
                    self.assertEqual(arc[off:off+n],payload)
                    self.assertEqual(bridge.parse_arc_footer(arc,final)[1][newkey][0],b'new_cube')
                    self.assertEqual(report['groups']['Textures']['records'][0]['kind'],'extra')
                    self.assertEqual(original.read_bytes(),raw)
                    bad=payload[:-1]+b'\xff'
                    (root/'cube.txfl').write_bytes(bad)
                    row['sha256']=bridge.hash256(bad)
                    manifest.write_text(json.dumps(config))
                    with self.assertRaises(ValueError):
                        bridge.build_world_package(index,data,manifest,root/'bad')
                    self.assertFalse((root/'bad').exists())

    def test_extra_standalone_texture_is_rederived_from_pinned_source(self):
        from unittest.mock import patch
        import stage_pc_standalone_textures as extra
        import xbox_texture_to_dds as x
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);data=root/'original';data.mkdir()
            name=b'wall';key=x.resource_hash(name)
            payload=b'TXFL'+name+b'\0'+b'\x11'*40+x.make_dds(4,4,18,[b'\x01'*8])
            rows={key:(4,len(payload),0)}
            raw=bytearray(struct.pack('<I',4+len(payload))+payload)
            raw.extend(bridge.pack_arc_footer(rows,{key:(name,b'\0'*8)},len(raw)))
            (data/'TEXTURES.ARC').write_bytes(raw)
            idx=bridge.pack_index([(g,rows if g=='Textures' else {}) for g in GROUPS])
            index=root/'index.ind';index.write_bytes(idx)
            newname=b'wall_normal';newkey=x.resource_hash(newname)
            converted=b'TXFL'+newname+b'\0'+b'\x11'*40+x.make_dds(4,4,18,[b'\x02'*8])
            (root/'new.txfl').write_bytes(converted)
            row={'resource_hash':newkey,'pc_payload_path':'new.txfl','sha256':bridge.hash256(converted),
                 'dependencies':[],'source_kind':extra.SOURCE_KIND,
                 'source_xbox_index_path':'source.ind','source_xbox_arc_path':'source.arc'}
            config={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9','groups':{'Textures':[row]}}
            manifest=root/'world.json';manifest.write_text(json.dumps(config))
            with patch.object(bridge,'SHA256_PC_INDEX',bridge.hash256(idx)), \
                 patch.object(extra,'verify_batch',return_value={newkey:bridge.hash256(converted)}) as verify:
                out=root/'complete'
                bridge.build_world_package(index,data,manifest,out)
                verify.assert_called_once()
                record=verify.call_args.args[2][0]
                # Manifest merging resolves source paths. On Windows TEMP can
                # contain an 8.3 alias (RUNNER~1), while resolve() expands it.
                # Compare canonical paths, not the temporary directory spelling.
                self.assertEqual(record['source_xbox_index_path'],str((root/'source.ind').resolve()))
                self.assertEqual(record['source_xbox_arc_path'],str((root/'source.arc').resolve()))
                final=dict(bridge.parse_index((out/'Data'/'index.ind').read_bytes()))['Textures']
                arc=(out/'Data'/'TEXTURES.ARC').read_bytes()
                self.assertEqual(final[key],rows[key])
                off,size,_=final[newkey]
                self.assertEqual(arc[off:off+size],converted)
                changed=converted[:-1]+b'\xff'
                (root/'new.txfl').write_bytes(changed)
                row['sha256']=bridge.hash256(changed)
                manifest.write_text(json.dumps(config))
                with self.assertRaises(ValueError):
                    bridge.build_world_package(index,data,manifest,root/'bad')
                self.assertFalse((root/'bad').exists())

    def test_texture_override_preserves_pc_envelope(self):
        import xbox_texture_to_dds as x
        key=bridge.crc_hash('wall')
        old=x.make_dds(8,8,18,[b'\x01'*32,b'\x02'*8])
        new=x.make_dds(8,8,18,[b'\x03'*32,b'\x04'*8])
        prefix=b'TXFLwall\0'+b'\x11'*40
        original=prefix+old
        result=bridge.texture_override(original,key,new)
        self.assertEqual(result,prefix+old[:128]+new[128:])
        bridge.validate_texture_override(original,result,key)
        bad=bytearray(result);bad[20]^=1
        with self.assertRaises(ValueError):bridge.validate_texture_override(original,bad,key)
        for invalid in (old,x.make_dds(16,16,18,[b'\0'*128,b'\0'*32]),
                        x.make_dds(8,8,20,[b'\0'*64,b'\0'*16])):
            with self.assertRaises(ValueError):bridge.texture_override(original,key,invalid)
    def test_texture_override_exact_source_mip_subset(self):
        import xbox_texture_to_dds as x
        key=bridge.crc_hash('wall')
        prefix=b'TXFLwall\0'+b'\x11'*40
        for fmt,bpb in ((18,8),(19,16),(20,16)):
            def mips(w,h,n):
                return [bytes([i+1])*(((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*bpb)
                        for i in range(n)]
            src=mips(32,16,6)
            old=x.make_dds(8,4,fmt,[b'\xff'*len(m) for m in mips(8,4,3)])
            result=bridge.texture_override(prefix+old,key,x.make_dds(32,16,fmt,src))
            self.assertEqual(result,prefix+old[:128]+b''.join(src[2:5]))
            bridge.validate_texture_override(prefix+old,result,key)
            same=x.make_dds(8,4,fmt,mips(8,4,4))
            self.assertEqual(bridge.texture_override(prefix+old,key,same),
                             prefix+old[:128]+b''.join(mips(8,4,3)))
            for w,h,n in ((32,16,4),(12,6,4),(16,16,4),(4,2,3)):
                with self.assertRaises(ValueError):
                    bridge.texture_override(prefix+old,key,x.make_dds(w,h,fmt,mips(w,h,n)))
    def test_world_texture_runtime_alias_and_collision(self):
        import xbox_texture_to_dds as x
        for collision in (None,'original','restored','identical'):
            with self.subTest(collision=collision), tempfile.TemporaryDirectory() as folder:
                root=Path(folder);data=root/'original';data.mkdir()
                key=bridge.crc_hash('wall')
                old=x.make_dds(4,4,18,[b'\xff'*8])
                hd=x.make_dds(8,8,18,[b'\x01'*32,b'\xff'*8 if collision=='identical' else b'\x02'*8])
                prefix=b'TXFLwall\0'+b'\x11'*40
                payload=prefix+old
                restored=payload if collision=='identical' else bridge.texture_override(payload,key,hd)
                _,embedded=__import__('build_texture_cache').pc_dds(restored,key)
                rows={key:(4,len(payload),0)};names={key:(b'wall',b'\0'*8)}
                arc=bytearray(b'\0'*4+payload)
                if collision in ('original','restored'):
                    other=bridge.crc_hash('other')
                    alias=b'TXFLother\0'+b'\x11'*40+(old if collision=='original' else embedded)
                    rows[other]=(len(arc),len(alias),0);names[other]=(b'other',b'\0'*8)
                    arc.extend(alias)
                end=len(arc)
                struct.pack_into('<I',arc,0,end)
                arc.extend(bridge.pack_arc_footer(rows,names,end))
                (data/'TEXTURES.ARC').write_bytes(arc)
                idx=bridge.pack_index([(g,rows if g=='Textures' else {}) for g in GROUPS])
                index=root/'index.ind';index.write_bytes(idx)
                (root/'converted.txfl').write_bytes(restored)
                (root/'source.dds').write_bytes(hd)
                entry={'resource_hash':key,'pc_payload_path':'converted.txfl',
                       'sha256':bridge.hash256(restored),'dependencies':[],
                       'runtime_dds_path':'source.dds','runtime_dds_sha256':bridge.hash256(hd)}
                manifest=root/'world.json'
                config={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9',
                        'groups':{'Textures':[entry]}}
                manifest.write_text(json.dumps(config))
                previous=bridge.SHA256_PC_INDEX
                try:
                    bridge.SHA256_PC_INDEX=bridge.hash256(idx)
                    out=root/'package'
                    report=bridge.build_world_package(index,data,manifest,out)
                    alias=out/'textures'/(bridge.hash256(embedded)+'.dds')
                    original_alias=out/'textures'/(bridge.hash256(old)+'.dds')
                    self.assertEqual(report['runtime_texture_aliases']['written'],int(collision!='restored'))
                    self.assertEqual(report['runtime_texture_aliases']['original_written'],int(collision!='original'))
                    for kind,path in (('restored',alias),('original',original_alias)):
                        if collision==kind:
                            self.assertFalse(path.exists())
                        else:
                            self.assertEqual(path.read_bytes(),hd)
                    # Paired geometry may only see HD artwork through a DDS
                    # identity exclusive to the restored archive generation.
                    entry['runtime_dds_restored_only']=True
                    manifest.write_text(json.dumps(config))
                    isolated=root/'isolated'
                    isolated_report=bridge.build_world_package(index,data,manifest,isolated)
                    self.assertFalse((isolated/'textures'/(bridge.hash256(old)+'.dds')).exists())
                    restored_alias=isolated/'textures'/(bridge.hash256(embedded)+'.dds')
                    self.assertEqual(restored_alias.exists(),collision not in ('restored','identical'))
                    self.assertEqual(isolated_report['runtime_texture_aliases']['original_written'],0)
                    del entry['runtime_dds_restored_only']
                    manifest.write_text(json.dumps(config))
                    if collision=='identical':
                        self.assertEqual((out/'Data'/'TEXTURES.ARC').read_bytes(),bytes(arc))
                        self.assertEqual((out/'Data'/'index.ind').read_bytes(),idx)
                        self.assertEqual(report['groups']['Textures']['records'][0]['kind'],'runtime_only')
                    if collision in ('original','restored'):
                        self.assertEqual(len(report['runtime_texture_aliases']['skipped']),1)
                        self.assertEqual(report['runtime_texture_aliases']['skipped'][0]['identity'],collision)
                    else:
                        # A different full-resolution DDS may have compatible
                        # dimensions but not the restored artwork. Reject it.
                        wrong=x.make_dds(8,8,18,[b'\x01'*32,b'\x03'*8])
                        (root/'source.dds').write_bytes(wrong)
                        entry['runtime_dds_sha256']=bridge.hash256(wrong)
                        manifest.write_text(json.dumps(config))
                        with self.assertRaises(ValueError):
                            bridge.build_world_package(index,data,manifest,root/'rejected')
                        self.assertFalse((root/'rejected').exists())
                finally:
                    bridge.SHA256_PC_INDEX=previous
    def test_shader_format_refuses_xenos_without_d3d9_tokens(self):
        name=b'Ribbon\0'
        key=bridge.crc_hash('Ribbon')
        vs=sample_shader(0xfffe0200)
        ps=sample_shader(0xffff0200)
        pc=name+vs+ps+b'\0'*160
        bridge.validate_effect(pc,key)
        with self.assertRaises(ValueError):bridge.validate_effect(name+vs+ps[:-4]+b'\0'*160,key)
        with self.assertRaises(ValueError):bridge.validate_effect(b'Xbox'+b'\0'*180,key)
        with self.assertRaises(ValueError):bridge.validate_effect(pc.replace(struct.pack('<I',0xfffe0200),b'\x10\x2a\x11\0'),key)
        self.assertEqual(bridge.crc_hash('Ribbon'),0x01e1c422)
    def test_pc_shader_override_fnv_crc(self):
        known=b'original shader contents\xff\xff\0\0'
        self.assertEqual(fnv32(known),fnv32(known))
        self.assertNotEqual(fnv32(known),fnv32(known+b'1'))
        self.assertNotEqual(crc32(known),crc32(known+b'1'))

if __name__=='__main__':unittest.main()
