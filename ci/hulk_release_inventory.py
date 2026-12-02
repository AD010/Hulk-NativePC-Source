"""Explicit runtime inventory for the two Windows EoR build modes."""
BASE_FILES = frozenset({'incredible_hulk.exe', 'incredible_hulk.toml', 'rexruntime.dll'})
LEGACY_GPU = 'rexgpu-xenos.dll'


def runtime_files(embedded_guest_sync=False):
    return set(BASE_FILES) if embedded_guest_sync else set(BASE_FILES | {LEGACY_GPU})


def check_inventory(names, required, optional=()):
    names = list(names)
    required, optional = set(required), set(optional)
    actual = set(names)
    missing = required - actual
    extra = actual - required - optional
    if len({name.casefold() for name in names}) != len(names):
        raise ValueError('Duplicate archive entries (case-insensitive)')
    if missing or extra:
        raise ValueError(f'Missing: {sorted(missing)}; unexpected: {sorted(extra)}')
    return actual
