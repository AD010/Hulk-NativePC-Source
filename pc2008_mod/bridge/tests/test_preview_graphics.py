import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import preview_graphics as p

BASE = '''[Graphics]
; preserve comment
ProtectOriginalHUD=1
ForceFullscreenWidth=0
ForceFullscreenHeight=0
EnableExperimentalViewProj16x10=0
ExperimentalCenterShaderRects=0
ExperimentalHDTextureSourceInfo=0
ExperimentalCityLodDistanceScale=1.0
EnableXboxTextureCache=1
EnableXboxArchiveTextures=1
EnableXboxPersistentTextureCache=1
EnableXboxSameResolutionTextures=0
EnableExperimentalPixelShaderCache=0
EnableExperimentalHlslCompile=0
CaptureOriginalPixelShaders=0
[ResourceBridge]
EnableResourceBridge=0
Category=3
'''
PROFILE = '''[Graphics]
ProtectOriginalHUD=0
ForceFullscreenWidth=2560
ForceFullscreenHeight=1600
EnableExperimentalViewProj16x10=1
ExperimentalCenterShaderRects=1
ExperimentalHDTextureSourceInfo=1
ExperimentalCityLodDistanceScale=1.5
EnableXboxArchiveTextures=1
EnableXboxPersistentTextureCache=1
EnableXboxTextureCache=1
'''


class PreviewGraphics(unittest.TestCase):
    def compose(self, profile=None, **kw):
        options = dict(has_world=True, texture_count=4,
                       include_same_resolution=False, has_shaders=True)
        options.update(kw)
        return p.compose(BASE, profile, **options)

    def test_safe_default(self):
        result = self.compose()
        self.assertIn('; preserve comment', result)
        cfg = p._parse(result)
        self.assertEqual(cfg['Graphics']['ProtectOriginalHUD'], '1')
        self.assertEqual(cfg['Graphics']['ForceFullscreenWidth'], '0')
        self.assertEqual(cfg['Graphics']['EnableExperimentalViewProj16x10'], '0')
        self.assertEqual(cfg['ResourceBridge']['EnableResourceBridge'], '1')
        self.assertEqual(cfg['Graphics']['EnableExperimentalPixelShaderCache'], '1')

    def test_horplus_and_resources(self):
        cfg = p._parse(self.compose(PROFILE))
        g = cfg['Graphics']
        for key, value in [('ProtectOriginalHUD', '0'), ('ForceFullscreenWidth', '2560'),
                           ('ForceFullscreenHeight', '1600'), ('EnableExperimentalViewProj16x10', '1'),
                           ('ExperimentalCenterShaderRects', '1'), ('ExperimentalHDTextureSourceInfo', '1'),
                           ('ExperimentalCityLodDistanceScale', '1.5'), ('EnableXboxTextureCache', '1'),
                           ('EnableXboxArchiveTextures', '0'), ('EnableXboxPersistentTextureCache', '0')]:
            self.assertEqual(g[key], value)
        self.assertEqual(cfg['ResourceBridge']['Category'], '3')

    def test_resource_absence_overrides_profile(self):
        cfg = p._parse(self.compose(PROFILE, has_world=False, texture_count=0, has_shaders=False))
        self.assertEqual(cfg['ResourceBridge']['EnableResourceBridge'], '0')
        self.assertEqual(cfg['Graphics']['EnableXboxTextureCache'], '0')
        self.assertEqual(cfg['Graphics']['EnableExperimentalPixelShaderCache'], '0')
        self.assertEqual(cfg['Graphics']['ForceFullscreenWidth'], '2560')

    def test_no_fov(self):
        cfg = p._parse(self.compose(PROFILE.replace('EnableExperimentalViewProj16x10=1',
                                                     'EnableExperimentalViewProj16x10=0')))
        self.assertEqual(cfg['Graphics']['EnableExperimentalViewProj16x10'], '0')
        self.assertEqual(cfg['Graphics']['ForceFullscreenWidth'], '2560')

    def test_reject_wrong_section_key_or_value(self):
        for bad in ('[ResourceBridge]\nCategory=1', '[Graphics]\nUnknown=1',
                    '[Graphics]\nForceFullscreenWidth=arbitrary'):
            with self.assertRaises(ValueError):
                self.compose(bad)


if __name__ == '__main__':
    unittest.main()
