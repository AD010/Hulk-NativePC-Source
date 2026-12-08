"""Full-game QA rejects a mixed revision, even if graphics tables agree."""
import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import verify_hulk_cloud_archive_ranges as verify


def digest(data):
    return hashlib.sha256(data).hexdigest()


class UsaGameplayFamilyTest(unittest.TestCase):
    def test_exact_family_not_length(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            data=root/'DATA'/'XENON'
            locale=data/'USENGLISH'
            locale.mkdir(parents=True)
            index=locale/'INDEX.IND'
            index.write_bytes(b'usa')
            files={'DATASETS.ARC':b'datasets', 'ANIMATIO.ARC':b'animations',
                   'QUICKDAT.ARC':b'quickdata'}
            for name,raw in files.items():
                (locale if name=='QUICKDAT.ARC' else data).joinpath(name).write_bytes(raw)
            pins={k:digest(v) for k,v in files.items()}
            with patch.object(verify,'USA_INDEX',digest(b'usa')), \
                 patch.object(verify,'USA_GAMEPLAY_ARCHIVES',pins):
                self.assertTrue(verify.verify_usa_gameplay_archives(index,data,{}))
                index.write_bytes(b'eur')
                self.assertFalse(verify.verify_usa_gameplay_archives(index,data,{}))
                index.write_bytes(b'usa')
                for name,raw in files.items():
                    path=(locale if name=='QUICKDAT.ARC' else data)/name
                    path.write_bytes(bytes(len(raw)))
                    self.assertFalse(verify.verify_usa_gameplay_archives(index,data,{}))
                    path.write_bytes(raw)
                # A correct second copy must not hide a wrong first one.
                (data/'QUICKDAT.ARC').write_bytes(b'wrongdata')
                self.assertFalse(verify.verify_usa_gameplay_archives(index,data,{}))
                (data/'QUICKDAT.ARC').unlink()
                other=root/'other';other.mkdir()
                (other/'QUICKDAT.ARC').write_bytes(files['QUICKDAT.ARC'])
                (locale/'QUICKDAT.ARC').unlink()
                self.assertFalse(verify.verify_usa_gameplay_archives(index,data,{}))
                (data/'QUICKDAT.ARC').write_bytes(files['QUICKDAT.ARC'])
                self.assertTrue(verify.verify_usa_gameplay_archives(index,data,{}))


if __name__=='__main__':
    unittest.main()
