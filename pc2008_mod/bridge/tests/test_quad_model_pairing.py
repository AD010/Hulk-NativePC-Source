import sys
import unittest
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import stage_pc_quad_models as q


class QuadPairing(unittest.TestCase):
    def setUp(self):
        self.payload = b'synthetic native PC model'
        self.rows = [
            {'resource_hash': 1, 'pc_payload_path': '00000001.bin',
             'sha256': q.digest(self.payload),
             'dependencies': [{'group': 'Textures', 'resource_hash': 10}]},
            {'resource_hash': 2, 'pc_payload_path': '00000002.bin',
             'sha256': q.digest(b'second'),
             'dependencies': [{'group': 'Textures', 'resource_hash': 20}]}]
        self.manifest = {'groups': {'Textures': [
            {'resource_hash': 10, 'runtime_dds_sha256': 'a'*64,
             'runtime_dds_path':'source.dds', 'resident_changed':True},
            {'resource_hash': '00000014', 'resident_changed':True}]}}
        self.report = {'replacements': [
            {'resource_hash': '0000000a', 'source_mips': 'stream_and_resident', 'xbox_dds_sha256': 'a'*64},
            {'resource_hash': '00000014', 'source_mips': 'resident_only', 'xbox_dds_sha256': 'b'*64'}]}

    def test_exact_texture_whitelist_and_pairing(self):
        self.assertEqual(q.texture_keys(self.rows), {10,20})
        accepted, skipped = q.select_paired(self.rows,self.manifest,self.report)
        self.assertEqual(accepted, self.rows[:1])
        self.assertEqual(skipped,[2])
        self.report['replacements'][1]['source_mips']='standalone'
        self.assertEqual(q.select_paired(self.rows,self.manifest,self.report),(self.rows,[]))

    def test_missing_or_wrong_artwork_never_authorizes_geometry(self):
        self.manifest['groups']['Textures'][0]['runtime_dds_sha256']='0'*64
        self.assertEqual(q.select_paired(self.rows,self.manifest,self.report),([], [1,2]))
        self.manifest['groups']['Textures'].clear()
        self.assertEqual(q.select_paired(self.rows,self.manifest,self.report),([], [1,2]))

    def test_runtime_only_texture_never_authorizes_geometry(self):
        self.manifest['groups']['Textures'][0]['resident_changed']=False
        self.assertEqual(q.select_paired(self.rows,self.manifest,self.report),([], [1,2]))

    def test_paired_artwork_alias_policy(self):
        accepted,_=q.select_paired(self.rows,self.manifest,self.report)
        self.assertEqual(q.isolate_paired_artwork(accepted,self.manifest),{10})
        self.assertIs(self.manifest['groups']['Textures'][0]['runtime_dds_restored_only'],True)
        self.assertNotIn('runtime_dds_restored_only',self.manifest['groups']['Textures'][1])

    def test_duplicate_source_or_manifest_rejected(self):
        self.report['replacements'].append(self.report['replacements'][0])
        with self.assertRaisesRegex(ValueError,'duplicate decoded'):
            q.select_paired(self.rows,self.manifest,self.report)
        self.report['replacements'].pop()
        self.manifest['groups']['Textures'].append(self.manifest['groups']['Textures'][0])
        with self.assertRaisesRegex(ValueError,'duplicate staged'):
            q.select_paired(self.rows,self.manifest,self.report)

    def test_unpaired_artwork_removed_from_both_staging_paths(self):
        accepted, _ = q.select_paired(self.rows,self.manifest,self.report)
        self.manifest['groups']['Textures'].append({'resource_hash': 30})
        self.report['replacements'].append({'resource_hash':'0000001e'})
        self.assertEqual(q.remove_unpaired_artwork(self.rows,accepted,self.manifest,self.report),{20})
        self.assertEqual([r['resource_hash'] for r in self.manifest['groups']['Textures']],[10,30])
        self.assertEqual([r['resource_hash'] for r in self.report['replacements']],['0000000a','0000001e'])

    def test_publish_only_paired_records(self):
        accepted, _ = q.select_paired(self.rows,self.manifest,self.report)
        with tempfile.TemporaryDirectory() as td:
            out=Path(td)/'candidate'
            manifest=q.publish(accepted,{'00000001.bin':self.payload,'00000002.bin':b'second'},out)
            self.assertTrue(manifest.is_file())
            self.assertEqual((out/'00000001.bin').read_bytes(),self.payload)
            self.assertFalse((out/'00000002.bin').exists())


if __name__ == '__main__':
    unittest.main()
