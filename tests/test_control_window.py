import os
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, patch
from backend.control_window import ControlWindow, TITLE


@unittest.skipUnless(os.name=='nt','Windows management window')
class ControlWindowTests(unittest.TestCase):
    def test_same_title_from_other_process_cannot_be_found_or_closed(self):
        control=ControlWindow('http://localhost')
        control.process=SimpleNamespace(pid=100,poll=Mock(return_value=None),wait=Mock())
        def enum(callback,extra):
            callback(21,extra);callback(20,extra)
        with patch('win32gui.EnumWindows',side_effect=enum),patch('win32gui.GetWindowText',return_value=TITLE), \
             patch('win32gui.IsWindow',return_value=True),patch('win32process.GetWindowThreadProcessId',side_effect=lambda hwnd:(0,100 if hwnd==20 else 200)), \
             patch('win32gui.PostMessage') as close:
            self.assertEqual(control._find_window(),20)
            control.hwnd=21;control.close()
            close.assert_not_called()
            control.hwnd=20;control.close()
            close.assert_called_once()

    def test_failed_start_reports_manual_url_without_starting_browser(self):
        manager=Mock()
        control=ControlWindow('http://127.0.0.1:15151',manager=manager)
        with patch('pathlib.Path.is_file', return_value=True), \
             patch('backend.control_window.subprocess.Popen', return_value=Mock(poll=Mock(return_value=3))) as launch, \
             patch('backend.control_window.threading.Thread') as thread, \
             patch('backend.control_window.webbrowser.open') as browser:
            with self.assertRaisesRegex(RuntimeError, '后台窗口未就绪.*127.0.0.1:15151'):
                control.open('backend-loop')
            arguments=launch.call_args.args[0]
            self.assertTrue(arguments[0].endswith('MenuHost.exe'))
            self.assertEqual(arguments[1:4],['--manager-window','--parent',str(os.getpid())])
            self.assertNotIn(control.url,arguments)
            self.assertEqual(thread.call_args.kwargs['target'],manager.serve)
            self.assertEqual(thread.call_args.kwargs['args'][:2],(control.process,'backend-loop'))
            browser.assert_not_called()

    def test_missing_native_host_reports_manual_url(self):
        control=ControlWindow('http://127.0.0.1:15151',manager=Mock())
        with patch('pathlib.Path.is_file',return_value=False), \
             patch('backend.control_window.subprocess.Popen') as launch:
            with self.assertRaisesRegex(RuntimeError,'后台窗口组件缺失.*127.0.0.1:15151'):
                control.open('backend-loop')
        launch.assert_not_called()

    def test_open_reuses_and_restores_verified_window(self):
        control=ControlWindow('http://127.0.0.1:15151')
        control.hwnd=20
        control.process=SimpleNamespace(pid=100,poll=Mock(return_value=None))
        with patch('win32gui.IsWindow',return_value=True), \
             patch('win32process.GetWindowThreadProcessId',return_value=(0,100)), \
             patch('win32gui.ShowWindow') as restore,patch('win32gui.SetForegroundWindow') as focus, \
             patch('backend.control_window.subprocess.Popen') as launch:
            control.open()
        launch.assert_not_called()
        restore.assert_called_once_with(20,9)
        focus.assert_called_once_with(20)
