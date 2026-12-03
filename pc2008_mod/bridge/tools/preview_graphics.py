"""Combine a shipped PC graphics preset with a private converted resource set."""
from configparser import ConfigParser
import re

PROFILES = {'safe': None, 'horplus': 'HulkPC_2560x1600_HorPlus.ini',
            'no-fov': 'HulkPC_2560x1600_NoFov.ini'}


def _parse(text):
    parser = ConfigParser(interpolation=None, strict=True)
    parser.optionxform = str
    parser.read_string(text)
    if parser.defaults():
        raise ValueError('unexpected default INI section')
    return parser


def compose(default_ini, profile_ini=None, *, has_world, texture_count,
            include_same_resolution, has_shaders):
    """Use only shipped graphics settings; actual staged resources win."""
    base = _parse(default_ini)
    if set(base.sections()) != {'Graphics', 'ResourceBridge'}:
        raise ValueError('unexpected original PC INI sections')
    changes = {}
    if profile_ini is not None:
        profile = _parse(profile_ini)
        if profile.sections() != ['Graphics']:
            raise ValueError('graphics preset cannot override resource bridge section')
        for key, value in profile['Graphics'].items():
            if key not in base['Graphics'] or not re.fullmatch(r'\d+(?:\.\d+)?', value):
                raise ValueError('unknown or invalid graphics preset setting: ' + key)
            changes[key] = value
    changes.update({'EnableResourceBridge': int(bool(has_world)),
                    'EnableXboxTextureCache': int(texture_count > 0),
                    'EnableXboxArchiveTextures': 0,
                    'EnableXboxPersistentTextureCache': 0,
                    'EnableXboxSameResolutionTextures': int(bool(include_same_resolution)),
                    'EnableExperimentalPixelShaderCache': int(bool(has_shaders)),
                    'EnableExperimentalHlslCompile': 0,
                    'CaptureOriginalPixelShaders': 0,
                    'Category': 3})
    # Preserve the default INI comments, ordering and all unselected settings.
    for key, value in changes.items():
        default_ini, n = re.subn(r'(?m)^' + re.escape(key) + r'=[^\r\n]*$',
                                 lambda _: f'{key}={value}', default_ini)
        if n != 1:
            raise ValueError('candidate INI setting drift: ' + key)
    _parse(default_ini)
    return default_ini
