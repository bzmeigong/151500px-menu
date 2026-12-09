"""Regression tests for post-architecture-migration quit, recovery, update, and manager fixes."""
import asyncio
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

from backend.control_window import ControlWindow
from backend.main import Application
from backend.manager_protocol import ACTIONS
from backend.update_helper import launch
from backend.uxp_bridge import UxpBridge


class ArchRegressionTests(unittest.IsolatedAsyncioTestCase):
    def test_dismiss_action_is_registered_in_manager_protocol(self):
        self.assertIn('tasks.reconcile.dismiss', ACTIONS)

    async def test_orphan_uxp_pending_allows_service_quit_and_can_be_archived(self):
        with TemporaryDirectory() as root:
            runtime = Path(root)
            storage = runtime / 'uxp-storage'
            plugin_data = storage / '24' / 'External' / 'com.15100px.menu.offline-probe' / 'PluginData'
            plugin_data.mkdir(parents=True)
            pending_path = runtime / 'uxp-pending.json'
            orphan = {
                'schema': 1,
                'id': 'a' * 32,
                'session': 'dead-session-001',
                'operation': 'set_label',
                'folder': str(plugin_data),
                'task_id': 'b' * 32,
                'submitted_at_ms': 1700000000000,
            }
            pending_path.write_text(json.dumps(orphan), encoding='utf-8')

            with patch.dict('os.environ', {'APPDATA': str(runtime / 'roaming')}):
                roaming_plugin = runtime / 'roaming' / 'Adobe/UXP/PluginsStorage/PHSP/24/External/com.15100px.menu.offline-probe/PluginData'
                roaming_plugin.mkdir(parents=True)
                orphan['folder'] = str(roaming_plugin)
                pending_path.write_text(json.dumps(orphan), encoding='utf-8')

                bridge = UxpBridge(task_history=runtime / 'task-history.json', config=runtime / 'uxp-config.json')
                try:
                    self.assertTrue(bridge.busy)
                    self.assertFalse(bridge.has_active_operation())

                    app = Application(15151, runtime=runtime, bridge=bridge)
                    result = await app.dispatch('service.quit', {})
                    self.assertEqual(result['message'], '服务正在退出')
                    self.assertTrue(pending_path.exists())

                    dismissed = await app.dispatch('tasks.reconcile.dismiss', {})
                    self.assertFalse(dismissed['active'])
                    self.assertFalse(bridge.busy)
                    self.assertFalse(pending_path.exists())
                    archived = Path(dismissed['archived'])
                    self.assertTrue(archived.is_file())
                    self.assertEqual(json.loads(archived.read_text(encoding='utf-8')), orphan)
                finally:
                    await bridge.close()

    def test_update_helper_launch_resets_pyinstaller_env(self):
        with TemporaryDirectory() as root:
            target = Path(root) / '151500px-menu.exe'
            data = {'port': 15151, 'runtime': root, 'headless': True, 'no_desktop': True}
            with patch('backend.update_helper.subprocess.Popen') as popen:
                launch(target, data)
            popen.assert_called_once()
            self.assertEqual(popen.call_args.kwargs['env'].get('PYINSTALLER_RESET_ENVIRONMENT'), '1')

    def test_control_window_force_close_terminates_on_timeout(self):
        stdin = Mock()
        stdout = Mock()
        child = Mock(pid=100, poll=Mock(return_value=None), stdin=stdin, stdout=stdout)
        child.wait.side_effect = [subprocess.TimeoutExpired('management', 3), 0]
        control = ControlWindow('http://localhost')
        control.process, control.hwnd = child, 20
        with patch.object(control, '_owns', return_value=True), \
             patch('win32gui.PostMessage') as post:
            control.close(force=True)
        post.assert_called_once_with(20, 0x0010, 0, 0)
        stdin.close.assert_called_once()
        stdout.close.assert_called_once()
        child.terminate.assert_called_once()
        self.assertIsNone(control.hwnd)


if __name__ == '__main__':
    unittest.main()
