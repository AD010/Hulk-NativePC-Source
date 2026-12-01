import json,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_hulk_pc_bridge import merge_world_manifests

class WorldManifestMerge(unittest.TestCase):
    def test_paths_identity_and_conflicts(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            def write(folder,group,key,**fields):
                path=root/folder/'world.json'
                path.parent.mkdir(exist_ok=True)
                row=dict(resource_hash=key,pc_payload_path='payload.bin',dependencies=[],**fields)
                path.write_text(json.dumps(dict(format='HulkBridgePC-world-v1',
                    platform='PC_D3D9',groups={group:[row]})),encoding='utf-8')
                return path
            a=write('models','Models',123)
            b=write('textures','Textures',123,runtime_dds_path='texture.dds')
            c=write('models2','Models',456)
            merged=merge_world_manifests([a,b,c])
            self.assertEqual(len(merged['Models']),2)
            self.assertEqual(merged['Models'][0]['pc_payload_path'],str((a.parent/'payload.bin').resolve()))
            self.assertEqual(merged['Models'][1]['pc_payload_path'],str((c.parent/'payload.bin').resolve()))
            self.assertEqual(merged['Textures'][0]['runtime_dds_path'],str((b.parent/'texture.dds').resolve()))
            with self.assertRaises(ValueError):merge_world_manifests([a,a])
            with self.assertRaises(ValueError):merge_world_manifests([])
            d=write('unsupported','Objects',123)
            with self.assertRaises(ValueError):merge_world_manifests([a,d])

if __name__=='__main__':unittest.main()
