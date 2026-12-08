import json
import shutil
import subprocess
import unittest

from tools.control_resources import ROOT, palettes, resource_bytes, translations


class ControlResourceTests(unittest.TestCase):
    def test_lookup_and_theme_format(self):
        locale, theme = resource_bytes()
        self.assertEqual(json.loads(locale)['概览'], 'Overview')
        self.assertEqual(list(json.loads(theme)), ['light', 'light-gray', 'dark-gray', 'dark'])
        self.assertEqual(json.loads(theme)['dark'][-1], '#4da6ff')
        self.assertTrue(all(value.startswith(b'{') and value.endswith(b'}') and b'\n' not in value
                            for value in (locale, theme)))

    def test_literal_string_formats_and_duplicate_key_order(self):
        locale = translations(r'''export default {
            "menu":"old",
            '移除': 'Remove',
            "text":"comma, } and line\nquote \"",
            "menu":"new",
        };''')
        self.assertEqual(list(locale.items()), [
            ('menu', 'new'), ('移除', 'Remove'), ('text', 'comma, } and line\nquote "'),
        ])

    def test_unsupported_data_is_rejected(self):
        for source in ('export default {"label": invoke()};',
                       'export default {"label":"first" "second":"other"};',
                       'export default {"__proto__":"anything"};',
                       'export default {"12":"numeric order"};'):
            with self.subTest(source=source), self.assertRaises(ValueError):
                translations(source)
        with self.assertRaises(ValueError):
            palettes("export const menuThemes = Object.freeze({dark: ['#323232']});")

    @unittest.skipUnless(shutil.which('node'), 'Node is optional for comparing the previous generator')
    def test_entire_resources_match_the_previous_node_generator(self):
        previous = subprocess.run(
            [shutil.which('node'), '--input-type=module', '-e',
             "import en from './frontend/src/locales/en.mjs';"
             "import {menuThemes} from './frontend/src/theme.mjs';"
             "process.stdout.write(JSON.stringify(en)+'\\n'+JSON.stringify(menuThemes));"],
            cwd=ROOT, capture_output=True, check=True, timeout=10,
        ).stdout
        self.assertEqual(b'\n'.join(resource_bytes()), previous)

    def test_build_preserves_the_resource_names_without_node(self):
        builder = (ROOT/'tools/build-control-host.ps1').read_text(encoding='utf-8')
        self.assertIn("'control_resources.py') $locale $palette", builder)
        self.assertNotIn('node --input-type', builder)
        self.assertIn('/resource:$locale,management.en.json', builder)
        self.assertIn('/resource:$palette,management.theme.json', builder)
        self.assertIn('/out:$target\\ControlHost.exe', builder)
