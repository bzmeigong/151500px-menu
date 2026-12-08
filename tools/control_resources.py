"""Generate the existing WinForms fallback resources without executing JavaScript."""
import argparse
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
STRING = r"""(?:"(?:[^"\\\x00-\x1f]|\\.)*"|'[^'\\\x00-\x1f]*')"""
COLOR = r"'#[0-9a-fA-F]{6}'"
COLORS = rf"\[\s*{COLOR}(?:\s*,\s*{COLOR})*\s*,?\s*\]"
LOCALE_ENTRY = re.compile(rf"\s*({STRING})\s*:\s*({STRING})\s*(?:,|\Z)")
THEME_ENTRY = re.compile(rf"\s*([a-z]+|'[a-z-]+')\s*:\s*({COLORS})\s*(?:,|\Z)")
THEMES = {'light', 'light-gray', 'dark-gray', 'dark'}


def properties(body, syntax, resource):
    end = 0
    for entry in syntax.finditer(body):
        if body[end:entry.start()].strip():
            raise ValueError(f'{resource} must contain only supported literal properties')
        yield entry.groups()
        end = entry.end()
    if body[end:].strip():
        raise ValueError(f'{resource} must contain only supported literal properties')


def literal_string(token):
    return json.loads(token) if token.startswith('"') else token[1:-1]


def translations(module):
    exported = re.fullmatch(r'\s*export\s+default\s*\{(.*)\}\s*;\s*', module, re.DOTALL)
    if not exported:
        raise ValueError('English management translations must export a literal object')
    entries = {}
    for name, value in properties(exported[1], LOCALE_ENTRY, 'English management translations'):
        key = literal_string(name)
        if key == '__proto__' or (key.isascii() and key.isdecimal()):
            raise ValueError(f'Unsupported management translation key: {key!r}')
        # Match object literal semantics: the last translation wins while the
        # key keeps its original position in JSON.stringify's property order.
        entries[key] = literal_string(value)
    if not entries:
        raise ValueError('English management translations are empty')
    return entries


def palettes(module):
    exported = re.search(r'^export const menuThemes\s*=\s*Object\.freeze\(\s*\{(.*?)\}\s*\);',
                         module, re.MULTILINE | re.DOTALL)
    if not exported:
        raise ValueError('Management themes must export a frozen literal palette')
    entries = {}
    for name, colors in properties(exported[1], THEME_ENTRY, 'Management themes'):
        key = name.strip("'")
        entries[key] = [token[1:-1] for token in re.findall(COLOR, colors)]
    if set(entries) != THEMES or any(len(values) != 10 for values in entries.values()):
        raise ValueError('Management themes must supply four palettes of ten color tokens')
    return entries


def resource_bytes(root=ROOT):
    source = root / 'frontend/src'
    resources = (
        translations((source / 'locales/en.mjs').read_text(encoding='utf-8-sig')),
        palettes((source / 'theme.mjs').read_text(encoding='utf-8-sig')),
    )
    return tuple(json.dumps(value, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
                 for value in resources)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('locale', type=Path)
    parser.add_argument('palette', type=Path)
    args = parser.parse_args()
    try:
        locale, palette = resource_bytes()
        args.locale.write_bytes(locale)
        args.palette.write_bytes(palette)
    except (OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
