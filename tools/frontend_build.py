"""Preflight a local, already verified Web fallback bundle for a native build."""
import argparse
from html.parser import HTMLParser
from pathlib import Path, PurePosixPath
from urllib.parse import unquote, urlsplit


class BuildIndex(HTMLParser):
    def __init__(self):
        super().__init__()
        self.references = set()
        self.modules = set()

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'script' and attrs.get('src'):
            self.references.add(attrs['src'])
            if attrs.get('type') == 'module':
                self.modules.add(attrs['src'])
        if tag == 'link' and attrs.get('href'):
            kinds = set((attrs.get('rel') or '').lower().split())
            if kinds & {'stylesheet', 'icon', 'apple-touch-icon', 'modulepreload', 'preload'}:
                self.references.add(attrs['href'])


def local_asset(root, url):
    address = urlsplit(url)
    path = PurePosixPath(unquote(address.path).removeprefix('/'))
    if (address.scheme or address.netloc or path.is_absolute() or not path.parts or
            '..' in path.parts or any(':' in part or '\\' in part for part in path.parts)):
        raise ValueError(f'Invalid bundled frontend asset path: {url!r}')
    asset = (root / path).resolve()
    if not asset.is_relative_to(root):
        raise ValueError(f'Frontend asset escapes the bundle: {url!r}')
    if not asset.is_file() or not asset.stat().st_size:
        raise ValueError(f'Missing or empty bundled frontend asset: {path}')
    return path


def check(directory):
    root = Path(directory).resolve()
    entry = root / 'index.html'
    if not entry.is_file() or entry.resolve().parent != root:
        raise ValueError(f'Missing index.html in prebuilt frontend fallback: {root}')
    index = BuildIndex()
    index.feed(entry.read_text(encoding='utf-8-sig'))
    index.close()
    if not index.modules:
        raise ValueError('Prebuilt frontend fallback has no application module')
    for reference in sorted(index.references):
        asset = local_asset(root, reference)
        if reference in index.modules and asset.suffix.lower() not in {'.js', '.mjs'}:
            raise ValueError(f'Frontend application module is not built JavaScript: {asset}')
    for file in root.rglob('*'):
        if file.resolve() != file:
            raise ValueError(f'Prebuilt frontend bundle contains a redirected path: {file}')
    return root


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    try:
        root = check(parser.parse_args().directory)
    except (OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')
    print(f'Using prebuilt web fallback: {root}')


if __name__ == '__main__':
    main()
