"""Optional regression against the owner's exact original PC/Xbox archives."""
import os
from pathlib import Path
import sys
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_effect_pass_catalog import catalog, header, xbox_effect


@unittest.skipUnless(all(os.environ.get(k) for k in (
    'HULK_SM3_SOURCE_BANK','HULK_PC_ORIGINAL_INDEX','HULK_PC_ORIGINAL_SHADEREF')),
    'private original EoR archives required')
class NamedPassCatalog(unittest.TestCase):
    def test_full_corpus(self):
        with zipfile.ZipFile(os.environ['HULK_SM3_SOURCE_BANK']) as bank:
            result=catalog(bank,Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes(),
                           Path(os.environ['HULK_PC_ORIGINAL_SHADEREF']).read_bytes())
        self.assertEqual((len(result['xbox']),len(result['pc'])),(233,36))
        self.assertEqual(sum(len(e['techniques']) for e in result['xbox'].values()),2597)
        self.assertEqual(sum(len(e['techniques']) for e in result['pc'].values()),98)
        self.assertEqual(len(result['same_name_techniques']),8)
        self.assertFalse(result['material_abi_verified'])
        self.assertFalse(result['runtime_verified'])

    def test_corruption(self):
        import json
        with zipfile.ZipFile(os.environ['HULK_SM3_SOURCE_BANK']) as bank:
            m=json.loads(bank.read('manifest.json'))
            row=next(r for r in m['records'] if r['hash']==1460231)
            data=bank.read(row['private_file'])
            rows=[r for r in m['shader_containers'] if r['effect']==row['hash']]
            layout=xbox_effect(data,row['hash'],rows)
            self.assertEqual(layout['name'],'Snow')
            with self.assertRaises(ValueError):header(data,row['hash']^1,'>')
            start=rows[0]['relative_offset']
            bad=bytearray(data);bad[start]^=1
            with self.assertRaises(ValueError):xbox_effect(bytes(bad),row['hash'],rows)
            bad=bytearray(data)
            tech_start=data.index(b'Main\0')+5
            bad[tech_start+8]^=1
            with self.assertRaises(ValueError):xbox_effect(bytes(bad),row['hash'],rows)


if __name__=='__main__':unittest.main()
