"""Per-title facts for the games this port knows, keyed by TITLE_ID in sce_sys/param.sfo.

A version's layers are its packages, the base
first and then the updates applied over it; the last layer's param.sfo is the finished game's. launcher/game_profile.cpp
mirrors these values, and tests/game_profile_parity.py checks that the two agree.
"""
from pathlib import Path

from ps4_module import parse_sfo

ENTRY = 'eboot.bin'
# Linked after the eboot in this order: libc.prx needs libSceFios2.prx.
MODULES = ('libc.prx', 'libSceFios2.prx')
# What the loader needs; the game data is only unpacked with --scope full.
CORE_PATTERNS = ('eboot.bin', 'sce_module/*', 'sce_sys/*', '*.plt')
TEARAWAY_100_DATA_FILES = ('assets.psarc', 'cache.psarc', 'cache.1.psarc', 'custom.psarc',
                          'sce_module/libSceFace.prx', 'sce_module/libSceHand.prx')
TEARAWAY_DATA_FILES = ('assets.psarc', 'assets.2.psarc', 'cache.psarc', 'cache.1.psarc', 'cache.2.psarc',
                       'cache.1.2.psarc', 'custom.psarc', 'sce_module/libSceFace.prx', 'sce_module/libSceHand.prx')
TEARAWAY_MODULES = MODULES + ('libSceFace.prx', 'libSceHand.prx')

PROFILES = {
    'CUSA00562': {
        'name': 'Tearaway Unfolded',
        'region': 'EUR',
        'content_id': 'EP9000-CUSA00562_00-TEARAWAYUNFOLDED',
        'versions': {
            '1.04': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.04', 'update': False},),
                'eboot_sha256': '2c47c3cab8c6a8c390d0f1a5310e04b40ff7a6a7bd13bf42b32204bbdc7a299a',
                'folder': 'CUSA00562-1.04',
                'data_files': TEARAWAY_DATA_FILES,
            },
            '1.00': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.00', 'update': False},),
                'eboot_sha256': '08b5cf4fd330dcdf85c8f41c78dd3143cf6d94eb42a164cd4f4cf1328bf94ccc',
                'folder': 'CUSA00562-1.00',
                'data_files': TEARAWAY_100_DATA_FILES,
            },
        },
        'entry': ENTRY,
        'extra_executables': (),
        'modules': TEARAWAY_MODULES,
        'core_patterns': CORE_PATTERNS,
    },
    'CUSA01607': {
        'name': 'Tearaway Unfolded',
        'region': 'USA',
        'content_id': 'UP9000-CUSA01607_00-TEARAWAYUNFOLDED',
        'versions': {
            '1.00': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.00', 'update': False},),
                'eboot_sha256': '08b5cf4fd330dcdf85c8f41c78dd3143cf6d94eb42a164cd4f4cf1328bf94ccc',
                'folder': 'CUSA01607-1.00',
                'data_files': TEARAWAY_100_DATA_FILES,
            },
            '1.04': {
                'layers': ({'app_ver': '01.04', 'sfo_version': '01.00', 'update': False},),
                'eboot_sha256': '295f9516cf039a6e97de7bcf28dbf79148e7019572ed8547108be548bd08a37e',
                'folder': 'CUSA01607-1.04',
                'data_files': TEARAWAY_DATA_FILES,
            },
        },
        'entry': ENTRY,
        'extra_executables': (),
        'modules': TEARAWAY_MODULES,
        'core_patterns': CORE_PATTERNS,
    },
    'CUSA00062': {
        'name': 'Alienation',
        'region': 'EUR',
        'content_id': 'EP9000-CUSA00062_00-ALIENATIONGAMEEU',
        'versions': {
            '1.00': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.00', 'update': False},),
                'eboot_sha256': 'f5f41f870db752add56920c5538441bc3750b1442f69c1de3895ee282887d855',
                'folder': 'CUSA00062-1.00',
                'data_files': ('audio.pck', 'stream.dat', 'video/intro.mp4', 'video/loading.mp4', 'video/splash.mp4',
                               'video/title.mp4'),
            },
            '1.06': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.00', 'update': False},
                           {'app_ver': '01.06', 'sfo_version': '01.00', 'update': True}),
                'eboot_sha256': 'c65c18865691d7288055cae70af983aa86898d59936976ef12f5eb033eda7243',
                'folder': 'CUSA00062-1.06',
                'data_files': ('audio.pck', 'stream.dat', 'video/intro.mp4', 'video/loading.mp4', 'video/splash.mp4',
                               'video/title.mp4'),
                # complete package: base and update in one package; accepted only with the eboot_sha256 above.
                'package_aliases': ({'name': 'complete package', 'category': 'gd', 'app_ver': '01.00',
                                     'sfo_version': '01.06', 'extract_folder': 'CUSA00062-1.06-complete'},),
            },
        },
        'entry': ENTRY,
        'extra_executables': (),
        'modules': MODULES,
        'core_patterns': CORE_PATTERNS,
    },
    'CUSA04430': {
        'name': 'Alienation',
        'region': 'ASIA/KR',
        'content_id': 'HP9000-CUSA04430_00-ALIENATIONGAMEKR',
        'versions': {
            '1.00': {
                'layers': ({'app_ver': '01.00', 'sfo_version': '01.00', 'update': False},),
                'eboot_sha256': '11928457792fdba30aee3ceb9f5fb300bac720d0f3c1774825a8380a2dc9b72e',
                'folder': 'CUSA04430-1.00',
                'data_files': ('audio.pck', 'stream.dat', 'video/intro.mp4', 'video/loading.mp4', 'video/splash.mp4',
                               'video/splash_SIE.mp4', 'video/title.mp4'),
            },
        },
        'entry': ENTRY,
        'extra_executables': (),
        'modules': MODULES,
        'core_patterns': CORE_PATTERNS,
    },
}


def builds():
    """(TITLE_ID, profile version, build) of every supported build, in launcher order."""
    return [(title, version, build) for title, found in PROFILES.items() for version, build in found['versions'].items()]


def title_id(game):
    """TITLE_ID of a game folder, or None."""
    try:
        return parse_sfo((Path(game) / 'sce_sys' / 'param.sfo').read_bytes()).get('TITLE_ID')
    except (OSError, ValueError, KeyError):
        return None


def profile(game_or_title):
    """The profile for a TITLE_ID or a game folder, or None for an unknown title."""
    key = str(game_or_title)
    if key not in PROFILES:
        key = title_id(game_or_title) or ''
    return PROFILES.get(key)


def finished_layer(build):
    """The layer whose param.sfo the installed game has."""
    return build['layers'][-1]


def layer_identity(title, layer):
    """(TITLE_ID, APP_VER, VERSION, is an update) of the package a layer is."""
    return title, layer['app_ver'], layer['sfo_version'], layer['update']


def package_identity(info):
    """The identity of a package, as layer_identity() names it, or None when it is not a package of a supported title."""
    sfo = info['param_sfo']
    found = PROFILES.get(sfo.get('TITLE_ID', ''))
    if not found or sfo.get('CONTENT_ID') != found['content_id']:
        return None
    return sfo['TITLE_ID'], sfo.get('APP_VER'), sfo.get('VERSION'), sfo.get('CATEGORY') == 'gp'


def alias_identity(title, alias):
    """The identity, as package_identity() names it, of a build's complete package."""
    return title, alias['app_ver'], alias['sfo_version'], alias['category'] == 'gp'


def alias_of(title, identity):
    """(profile version, alias) of the complete package with this identity, or None. Its eboot.bin still has to be checked."""
    for version, build in PROFILES[title]['versions'].items():
        for alias in build.get('package_aliases', ()):
            if alias_identity(title, alias) == identity:
                return version, alias
    return None


def finishing_version(title, identity):
    """The version of `title` whose finished game is the package with this identity, or None."""
    for version, build in PROFILES[title]['versions'].items():
        if layer_identity(title, finished_layer(build)) == identity:
            return version
    found = alias_of(title, identity)
    return found[0] if found else None


def version_of(game):
    """The profile version whose finished param.sfo (or a complete package's) matches the game folder, or None."""
    try:
        sfo = parse_sfo((Path(game) / 'sce_sys' / 'param.sfo').read_bytes())
    except (OSError, ValueError):
        return None
    title = sfo.get('TITLE_ID', '')
    if title not in PROFILES:
        return None
    for version, build in PROFILES[title]['versions'].items():
        if (finished_layer(build)['app_ver'], finished_layer(build)['sfo_version']) == (sfo.get('APP_VER'), sfo.get('VERSION')):
            return version
    found = alias_of(title, (title, sfo.get('APP_VER'), sfo.get('VERSION'), sfo.get('CATEGORY') == 'gp'))
    return found[0] if found and found[1]['category'] == sfo.get('CATEGORY') else None


def package_layer(info):
    """(TITLE_ID, profile version, layer index) of the package of a supported build's finished game, or None.

    `info` is what scripts/pkg_info.py reads. The index is the package's place in the build's layers; a complete package is a
    complete build by itself (index 0) whose executable is checked when it is prepared.
    """
    identity = package_identity(info)
    if identity is None:
        return None
    version = finishing_version(identity[0], identity)
    if version is None:
        return None
    if alias_of(identity[0], identity):
        return identity[0], version, 0
    return identity[0], version, len(PROFILES[identity[0]]['versions'][version]['layers']) - 1
