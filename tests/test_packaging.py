import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from backend.paths import ROOT, resource_root, runtime_dir, overlay_command
from backend.uxp_files import FILES, MODULES, source_files


class PackagingTests(unittest.TestCase):
    def test_uxp_resources_are_whitelisted_without_credentials(self):
        spec=(ROOT/'151500px-menu.spec').read_text('utf-8')
        for name in ('manifest.json','main.js','labels.js'):
            self.assertIn('uxp/offline-probe/'+name,spec)
        self.assertIn('for name in MODULES',spec)
        self.assertEqual(source_files(ROOT/'uxp/offline-probe'),FILES)
        self.assertEqual(set(MODULES),{str(path.relative_to(ROOT/'uxp/offline-probe')).replace('\\','/')
                                      for path in (ROOT/'uxp/offline-probe/src').glob('*.js')})
        self.assertNotIn('probe-config.js',spec)
        self.assertNotIn('uxp-config.json',spec)

    def test_only_current_process_local_ime_is_built_and_packaged(self):
        spec=(ROOT/'151500px-menu.spec').read_text('utf-8').lower()
        build=(ROOT/'build-exe.ps1').read_text('utf-8').lower()
        self.assertIn('native/inputcontext.dll',spec)
        self.assertIn('build-input-context.ps1',build)
        self.assertNotIn('inputservice.dll',spec)
        self.assertNotIn('build-input-service.ps1',build)

    def test_wave_two_artifacts_include_both_existing_and_trial_runtime_dependencies(self):
        spec=(ROOT/'151500px-menu.spec').read_text('utf-8')
        build=(ROOT/'build-exe.ps1').read_text('utf-8')
        package=(ROOT/'tools/build-backend-package.py').read_text('utf-8')
        for component in ('native/MenuHost.exe','native/GlyphOutlineHost.exe','native/control/ControlHost.exe'):
            self.assertIn(component,spec)
            self.assertIn(component,package)
        self.assertIn('frontend/dist',spec)
        self.assertIn('backend.text_object_render',spec)
        for helper in ('build-control-host.ps1','build-menu-host.ps1','build-glyph-outlines.ps1'):
            self.assertIn(helper,build)

    def test_installed_entry_uses_its_own_data_root(self):
        with tempfile.TemporaryDirectory() as folder:
            installed=Path(folder)/'redirected/PhotoshopMenu/app/151500px-menu.exe'
            with patch.object(sys,'frozen',True,create=True),patch.object(sys,'executable',str(installed)),patch.dict('os.environ',{'LOCALAPPDATA':str(Path(folder)/'different-user-location')}):
                self.assertEqual(runtime_dir(),installed.resolve().parent.parent)
    def test_development_resources_and_data_are_in_project(self):
        with patch.object(sys, 'frozen', False, create=True):
            self.assertEqual(resource_root(), ROOT)
            self.assertEqual(runtime_dir(), ROOT / '.runtime')
            args = overlay_command('http://localhost:15151', 'secret', ROOT / '.runtime')
            self.assertEqual(args[0], str(ROOT/'native/MenuHost.exe'))
            self.assertIn('--parent',args)

    def test_frozen_resources_are_separate_from_persistent_data(self):
        with tempfile.TemporaryDirectory() as folder:
            with patch.object(sys, 'frozen', True, create=True), \
                 patch.object(sys, '_MEIPASS', str(Path(folder)/'extracted'), create=True), \
                 patch.dict('os.environ', {'LOCALAPPDATA': str(Path(folder)/'user')}):
                self.assertEqual(resource_root(), Path(folder)/'extracted')
                self.assertEqual(runtime_dir(), Path(folder)/'user'/'151500px-menu')
                args = overlay_command('http://localhost:15151', 'secret', runtime_dir())
                self.assertEqual(args[0], str(Path(folder)/'extracted/native/MenuHost.exe'))
                self.assertNotIn('-m', args)
                self.assertEqual(args[-2:], ['--icon', str(Path(folder)/'extracted/frontend/public/icon.ico')])


if __name__ == '__main__':
    unittest.main()
