"""Non-activating input surface for the isolated, named gradient lab only.

The observer must own a verified lease for the foreground Photoshop canvas.
No global mouse/keyboard hooks. No simulated input. Destroy on lease loss.
"""

import math
import time
import uuid

import win32api
import win32con as w
import win32gui as gui
import win32process


class CanvasDrag:
    def __init__(self, owner, pid, image, rect, valid, ratio, center):
        self.owner, self.pid, self.image = owner, pid, image
        self.valid = valid
        self.rect, self.ratio, self.center = rect, ratio, center
        self.start = self.pending = self.phase = self.error = None
        self.hwnd = None
        self.sent_at = 0
        self.last_motion = None
        self.finished = False
        self.name = 'GradientLab-' + uuid.uuid4().hex
        self.module = win32api.GetModuleHandle(None)

    def check(self):
        if not (gui.GetForegroundWindow() == self.owner and gui.IsWindowEnabled(self.owner)
                and gui.GetClassName(self.owner) == 'Photoshop'
                and gui.GetClassName(self.image) == 'Static'
                and gui.GetAncestor(self.image, w.GA_ROOTOWNER) == self.owner
                and win32process.GetWindowThreadProcessId(self.image)[1] == self.pid
                and gui.IsWindowVisible(self.image) and self.valid()):
            raise RuntimeError('inactive lab canvas')
        l,t,r,b = gui.GetWindowRect(self.image)
        x,y,x1,y1 = self.rect
        if not (l <= x < x1 <= r and t <= y < y1 <= b):
            raise RuntimeError('canvas moved')

    def __enter__(self):
        self.check()
        cls = gui.WNDCLASS()
        cls.hInstance, cls.lpszClassName, cls.lpfnWndProc = self.module, self.name, self.message
        cls.hbrBackground = gui.GetStockObject(w.BLACK_BRUSH)
        gui.RegisterClass(cls)
        try:
            x,y,x1,y1 = self.rect
            self.hwnd = gui.CreateWindowEx(w.WS_EX_TOPMOST | w.WS_EX_NOACTIVATE | w.WS_EX_TOOLWINDOW | w.WS_EX_LAYERED,
                self.name, '', w.WS_POPUP, x, y, x1-x, y1-y, 0, 0, self.module, None)
            gui.SetLayeredWindowAttributes(self.hwnd, 0, 1, w.LWA_ALPHA)
            gui.ShowWindow(self.hwnd, w.SW_SHOWNOACTIVATE)
            self.check()
            return self
        except Exception:
            self.close()
            raise

    def close(self):
        if self.hwnd and gui.IsWindow(self.hwnd):
            if gui.GetCapture() == self.hwnd:
                gui.ReleaseCapture()
            gui.DestroyWindow(self.hwnd)
        self.hwnd = None
        gui.UnregisterClass(self.name, self.module)

    def __exit__(self, *args):
        self.close()

    def message(self, hwnd, msg, wp, lp):
        if msg == w.WM_MOUSEACTIVATE:
            return w.MA_NOACTIVATE
        if msg == w.WM_CAPTURECHANGED and self.start is not None:
            self.error = RuntimeError('capture lost during drag')
        if msg not in (w.WM_LBUTTONDOWN, w.WM_MOUSEMOVE, w.WM_LBUTTONUP):
            return gui.DefWindowProc(hwnd, msg, wp, lp)
        try:
            if self.error or self.finished:
                return 0
            x, y = lp & 65535, (lp >> 16) & 65535
            if x >= 32768: x -= 65536
            if y >= 32768: y -= 65536
            if msg == w.WM_LBUTTONDOWN:
                self.check()
                keys = [k for k in (ord('Z'), w.VK_SPACE, w.VK_CONTROL, w.VK_MENU,
                        w.VK_SHIFT, w.VK_LWIN, w.VK_RWIN) if win32api.GetAsyncKeyState(k) & 0x8000]
                if keys not in ([ord('Z')], [w.VK_SPACE]):
                    raise RuntimeError('unsupported gesture')
                self.phase = 'pan' if keys[0] == w.VK_SPACE else 'zoom'
                gui.SetCapture(hwnd)
                self.start = x,y
            elif self.start is not None:
                dx, dy = x-self.start[0], y-self.start[1]
                final = msg == w.WM_LBUTTONUP
                if self.phase == 'zoom':
                    ratio = self.ratio * math.exp2(max(-4, min(4, dx/120)))
                    values = dict(zoom=round(10000 * max(.5,min(4,ratio))))
                else:
                    values = dict(x=round(100*(self.center[0]-dx/self.ratio)),
                                  y=round(100*(self.center[1]-dy/self.ratio)))
                if not final and values == self.last_motion:
                    return 0
                self.last_motion = values
                self.pending = dict(phase=self.phase, final=final, **values)
                if final:
                    self.finished = True
                    self.start = None
                    gui.ReleaseCapture()
        except Exception as error:
            self.error = error
        return 0

    def poll(self):
        if gui.GetForegroundWindow() != self.owner:
            raise RuntimeError("Photoshop lost foreground")
        gui.PumpWaitingMessages()
        if self.error:
            raise self.error
        now = time.monotonic()
        if self.pending and (self.pending['final'] or now-self.sent_at >= .016):
            self.check()
            value, self.pending, self.sent_at = self.pending, None, now
            return value
