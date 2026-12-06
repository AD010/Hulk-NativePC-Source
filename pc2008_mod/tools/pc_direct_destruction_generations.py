"""Pinned experimental direct-Data generations; never an installation approval."""
from dataclasses import dataclass
from types import MappingProxyType
from typing import Mapping


@dataclass(frozen=True)
class DestructionGeneration:
    models: int
    quickdatas: int
    closures: int
    files: Mapping[str, str]
    owner_banks: Mapping[str, str]


_HAVOK = '8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c'
_WIR = 'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5'


def _generation(models, quickdatas, closures, index, model, quick, owner, owner_hash):
    return DestructionGeneration(models, quickdatas, closures, MappingProxyType({
        'index.ind': index, 'MODELS.ARC': model, 'QUICKDAT.ARC': quick, 'HAVOKS.ARC': _HAVOK,
    }), MappingProxyType({'HSM3WIR2.bin': _WIR, owner: owner_hash}))


_GENERATIONS = {
    11: _generation(2279, 2400, 181,
        '4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f',
        '695591b897ff27df424d5259615a611ce2bee1b2e26cb8c388ff53b5642ea909',
        'dcc6223826ea19d4662b8dbd888214dd636ae95de77bbd0e0652aa652718cffe',
        'HSM3OWN4.bin', '593b5612c8d029a2c54bc3e55b176758f9a99dd9b79163120cb7c53d73c14ce0'),
    12: _generation(2415, 2468, 258,
        'd72216c431733360ad1c99a4095ef064f9d5733d3dc400eddfbd0b32130bfb4c',
        'e1c1191f4e4a220bda44fb61867a542348945771f88a3a665dec6902bb19e308',
        '3d55930d4857909e38cf96869d6272b828b4fb5c2d82868f16fb99284f022e47',
        'HSM3OWN5.bin', 'cdd250690d2a33e43e8f3e4198c0243e0cd66f9c3470df08a47638d3325fd9ee'),
    13: _generation(2442, 2483, 273,
        'b723badad204d89f083ac82e4255b1da8ee4f5555615047b79ad07d7c727bf8a',
        '1a8d1daebf66b8e2f3166d19ee3d7d5dc1e4b2992d9eb5983141e5c6346a0c6a',
        '3bfd2430ded38c4e7c4749d1f0c82326fa0971dbaa0cc9a7b8e8a7fe34ac40e4',
        'HSM3OWN6.bin', '47245061aeab6d1c675e3f0485dea1ba0505b25256e929227f01545aa359f2f1'),
    14: _generation(2542, 2535, 326,
        '88ec0a029e3b411dcc5309ea74ec2a91b8a4ced1bf82a39df9c0b1db980bb884',
        'fc98bc6381f3ac24a22b4c8d19aa72ae5021bebf6f24afe0ded4bdddf0f9e852',
        '61f5deffddc2feca2e30c0189bc5fde00b699721d983a7e48bc98db34f6dc0fe',
        'HSM3OWN7.bin', 'e5caf653c4177649e389ff09b9d40760d5b829b7170e1ad719fc82ece21c01c7'),
    15: _generation(2556, 2542, 334,
        'f652309de15f7c91b731f56443625a8d06e48cd536220406e6240d3e9ea56088',
        '2567ad93309f4e42b85ecb3c8d4092a1d56baa16f1fee0afe3831a5caf6d89d9',
        '10794981a53324b2ddea093f8c43d11c63eeedc372ce159351d34eedd73356b2',
        'HSM3OWN8.bin', '2a3b290d46bdd228d821c36aad766349eb90c8e27e3f3398b15900fca1f871ba'),
    16: _generation(2561, 2544, 336,
        'a6eb9467c92752b68c882b5ae2106b120cae45b9bf58b05a926e1b076d147bdb',
        '32d03f5f6aaa6da922eea1dd91c46d98016ddba582191756911c38e36e226c96',
        'de33a444b5bee5da88b866ad8d7a83aafdd96e832f222af0cb0b34ce96e2fab1',
        'HSM3OWN9.bin', 'fbd0156b0020c2ba9fa9eb76da5342c463c35503290bc247514e4b3ba2526dfa'),
    17: _generation(2563, 2546, 338,
        '236e6966b4976f92a6a0323a89f165bff6499dbfd2439292b4be2c95e2c57c3e',
        'aaa7c4111ec5b06c45163b990d011d5aa7b29a8c8cf1013bfe407af1ea96d0ca',
        'bffc0905955765f27ba79366cc874f82ee1f78b655d964f2635a7aa0a5bcb48c',
        'HSM3OW10.bin', 'be2e998a0b9e5005cfed64dc74ae3a453426ae8e87fd6994ee5455f372040455'),
}


def select_generation(overlay, requested=None):
    """Keep the legacy --stage-pair default at 11; reject mixed or unknown selections."""
    if overlay is None:
        if requested not in (None, 10):
            raise ValueError('destruction generation requires a private resource overlay')
        return 10, None
    generation = 11 if requested is None else requested
    if generation not in _GENERATIONS:
        raise ValueError('unsupported destruction overlay generation')
    return generation, _GENERATIONS[generation]
