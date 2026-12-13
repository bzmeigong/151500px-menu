"""Exercise the input surface without opening a window or sending events."""

import unittest
from unittest.mock import patch

from navigation import CanvasDrag, w


class Navigation(unittest.TestCase):
    def setUp(self):
        self.drag = CanvasDrag(10, 11, 12, (0, 0, 700, 500), lambda: True, 1, (700,525))
        self.drag.hwnd = 13
        for target, value in (('navigation.gui.GetForegroundWindow', 10),
                              ('navigation.gui.PumpWaitingMessages', 0),
                              ('navigation.gui.SetCapture', 0),
                              ('navigation.gui.ReleaseCapture', 0),
                              ('navigation.win32api.GetAsyncKeyState', 0)):
            mock = patch(target, return_value=value)
            self.addCleanup(mock.stop)
            self.keys = mock.start()
        self.drag.check = lambda: None
        self.hold(ord('Z'))

    def hold(self, *keys):
        self.keys.side_effect = lambda key: 0x8000 if key in keys else 0

    def mouse(self, msg, x, y):
        self.drag.message(13, msg, 0, (x & 65535) | ((y & 65535) << 16))

    def test_coalescing_and_release(self):
        with patch('navigation.time.monotonic',return_value=2):
            self.mouse(w.WM_LBUTTONDOWN,30,10)
            self.mouse(w.WM_MOUSEMOVE,60,10)
            self.assertEqual(self.drag.poll()['zoom'],11892)
            for x in (60,90,120,150):
                self.mouse(w.WM_MOUSEMOVE,x,10)
                self.assertIsNone(self.drag.poll())
            self.mouse(w.WM_LBUTTONUP,150,10)
            self.assertEqual(self.drag.poll(),dict(phase='zoom',zoom=20000,final=True))
            self.assertIsNone(self.drag.poll())

    def test_pan_sign_and_duplicate_suppression(self):
        self.hold(w.VK_SPACE)
        self.drag.ratio=2
        self.mouse(w.WM_LBUTTONDOWN,50,40)
        self.mouse(w.WM_MOUSEMOVE,250,190)
        self.assertEqual(self.drag.poll(),dict(phase='pan',x=60000,y=45000,final=False))
        self.mouse(w.WM_MOUSEMOVE,250,190)
        self.assertIsNone(self.drag.pending)
        self.mouse(w.WM_LBUTTONUP,250,190)
        self.assertTrue(self.drag.poll()['final'])

    def test_lost_capture(self):
        self.mouse(w.WM_LBUTTONDOWN,50,40)
        self.mouse(w.WM_CAPTURECHANGED,0,0)
        with self.assertRaisesRegex(RuntimeError,'capture'):
            self.drag.poll()

    def test_wrong_focus_and_modifiers(self):
        with patch('navigation.gui.GetForegroundWindow',return_value=99):
            with self.assertRaisesRegex(RuntimeError,'foreground'):
                self.drag.poll()
        self.hold(w.VK_CONTROL,ord('Z'))
        self.mouse(w.WM_LBUTTONDOWN,50,40)
        with self.assertRaisesRegex(RuntimeError,'unsupported'):
            self.drag.poll()


if __name__=='__main__':
    unittest.main()
