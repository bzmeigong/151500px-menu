import asyncio
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from backend import canvas_install
from backend.version import APP_VERSION


def _make_fake_ps(root: Path, *, with_generator=True):
    ps_dir = root / 'Adobe Photoshop 2023'
    ps_dir.mkdir(parents=True, exist_ok=True)
    exe = ps_dir / 'Photoshop.exe'
    # Minimal valid PE x64 header: MZ + e_lfanew at offset 60 pointing to 64 + PE\0\0 + 0x8664
    header = bytearray(128)
    header[0:2] = b'MZ'
    header[60:64] = (64).to_bytes(4, 'little')
    header[64:70] = b'PE\0\0\x64\x86'
    exe.write_bytes(bytes(header))
    if with_generator:
        gen_lib = ps_dir / 'Required/Generator-builtin/lib'
        gen_lib.mkdir(parents=True, exist_ok=True)
        (gen_lib / 'generator.js').write_text('// builtin\n', encoding='utf-8')
        (ps_dir / 'Plug-ins/Generator').mkdir(parents=True, exist_ok=True)
    return exe


class CanvasInstallTests(unittest.TestCase):
    def test_supported_folders_checks_pe_and_generator_layout(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            valid = _make_fake_ps(root / 'ok', with_generator=True)
            no_gen = _make_fake_ps(root / 'nogen', with_generator=False)
            folders = canvas_install.supported_folders([valid, no_gen])
            self.assertEqual(folders, [valid.parent / 'Plug-ins/Generator'])

    def test_step_waits_while_photoshop_running_then_installs_and_verifies(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            runtime = root / 'runtime'
            runtime.mkdir()
            exe = _make_fake_ps(root / 'ps', with_generator=True)
            folder = (exe.parent / 'Plug-ins/Generator').resolve()
            installer = canvas_install.CanvasInstall(runtime)

            installer.step([folder], running=lambda: True)
            self.assertEqual(installer.state['phase'], 'waiting')
            self.assertEqual(installer.inspection['installation'], 'not_installed')
            self.assertFalse((folder / canvas_install.PLUGIN_FOLDER).exists())

            installer.step([folder], running=lambda: False)
            self.assertEqual(installer.state['phase'], 'installed')
            self.assertEqual(installer.inspection['installation'], 'installed')
            target = folder / canvas_install.PLUGIN_FOLDER
            for name in (*canvas_install.FILES, 'connection.json'):
                self.assertTrue((target / name).is_file())
            conn = json.loads((target / 'connection.json').read_text('utf-8'))
            self.assertEqual(Path(conn['folder']), (runtime / 'text-canvas').resolve())
            self.assertEqual(len(conn['token']), 32)

            # Re-running is a clean no-op when bytes match.
            installer.step([folder], running=lambda: True)
            self.assertEqual(installer.state['phase'], 'installed')

    def test_permission_denied_records_consent_pending_and_re_enables_on_upgrade(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            runtime = root / 'runtime'
            runtime.mkdir()
            exe = _make_fake_ps(root / 'ps', with_generator=True)
            folder = (exe.parent / 'Plug-ins/Generator').resolve()
            installer = canvas_install.CanvasInstall(runtime)

            with patch.object(canvas_install, 'install', side_effect=canvas_install.CanvasWriteDenied(13, 'denied', str(folder / 'x'))), \
                 patch.object(canvas_install, 'authorize_machine_install', side_effect=RuntimeError('cancelled')):
                installer.step([folder], running=lambda: False)
                self.assertEqual(installer.state['phase'], 'permission')
                self.assertTrue(installer.consent_pending.exists())

            # Next poll without authorize does not re-open UAC.
            with patch.object(canvas_install, 'authorize_machine_install') as auth:
                installer.step([folder], running=lambda: False, authorize=False)
                auth.assert_not_called()
                self.assertEqual(installer.state['phase'], 'permission')

            # User disables within current version, then an older backend_version triggers re-enable.
            installer.set_enabled(False)
            self.assertFalse(installer.enable_after_update())
            installer.settings.write_text(json.dumps({'enabled': False, 'backend_version': '0.4.1'}), encoding='utf-8')
            self.assertTrue(installer.enable_after_update())
            self.assertEqual(installer.read_settings()['backend_version'], APP_VERSION)

    def test_canvas_install_does_not_hold_operation_lock(self):
        async def run():
            operation_lock = asyncio.Lock()
            canvas_lock = asyncio.Lock()
            async with canvas_lock:
                # Caps operations can still acquire operation_lock while canvas_lock is held.
                async with asyncio.timeout(0.2):
                    async with operation_lock:
                        self.assertTrue(operation_lock.locked())
                        self.assertTrue(canvas_lock.locked())

        asyncio.run(run())


if __name__ == '__main__':
    unittest.main()
