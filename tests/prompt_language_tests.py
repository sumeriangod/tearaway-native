#!/usr/bin/env python3
"""Input selection and add-on discovery are independent of text language."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent.parent
failures = []


def check(condition, text):
    if not condition:
        failures.append(text)


def check_install_ignores_language():
    prompts = (ROOT / 'src/tearaway_pad_prompts.c').read_text(encoding='utf-8')
    check('runtime_pad_auto_prompts()' in prompts, 'Auto must follow the current input device')
    check('runtime_language' not in prompts and 'setlocale' not in prompts, 'prompts must not depend on locale')


def check_dlc_language_parity():
    """DLC identity, discovery, sorting and runtime mounting never depend on language; launcher strings use Tr fallback."""
    for rel in ('launcher/dlc_catalog.cpp', 'launcher/addon_install.cpp', 'launcher/dlc_view.cpp',
                'src/runtime_addons.cpp', 'src/runtime_content.c'):
        source = (ROOT / rel).read_text(encoding='utf-8')
        check('setlocale' not in source and 'std::locale' not in source,
              f'DLC language parity ({rel}): must use locale-independent behavior')
        check('language' not in source.lower(),
              f'DLC language parity ({rel}): DLC identity/runtime/sorting must not branch on language')

    ui_text = (ROOT / 'launcher' / 'localization' / 'ui_text.cpp').read_text(encoding='utf-8')
    check('return english;' in ui_text, 'DLC language parity (ui_text.cpp): English fallback must stay intact')

    dlc_ui_sources = '\n'.join(
        (ROOT / rel).read_text(encoding='utf-8')
        for rel in ('launcher/dlc_page.cpp', 'launcher/dlc_view.cpp', 'launcher/addon_install.cpp', 'launcher/launcher.cpp')
    )
    required_strings = (
        'DLC',
        'Install DLC...',
        'Install all from folder...',
        'Add-on packages',
        'Installed',
        'Not installed',
        'Inactive',
        'Remove',
        'Remove all',
        'Remove DLC',
        'Remove all DLC',
        'Cancel',
        'DLC not supported yet',
        'Close the game before removing DLC',
    )
    for text in required_strings:
        check(f'"{text}' in dlc_ui_sources,
              f'DLC language parity: expected launcher string {text!r} missing from DLC sources')


def main():
    check_install_ignores_language()
    check_dlc_language_parity()
    for text in failures:
        print(f'FAILED: {text}')
    if not failures:
        print('prompt language tests passed')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
