"""Independent native Windows management window."""
import os
from pathlib import Path
import subprocess
import threading
import time
import webbrowser

from .paths import ROOT, runtime_dir, system_dll_search


TITLE = "151500px-menu — 后台管理"


class ControlWindow:
    def __init__(self, url, runtime=None, manager=None):
        self.url = url
        self.runtime = Path(runtime) if runtime else runtime_dir()
        self.hwnd = None
        self.process = None
        self.manager = manager
        self.stopping = threading.Event()

    def _owns(self, hwnd):
        import win32gui
        import win32process
        return bool(self.process and self.process.poll() is None and hwnd
                    and win32gui.IsWindow(hwnd)
                    and win32process.GetWindowThreadProcessId(hwnd)[1] == self.process.pid)

    def _find_window(self):
        import win32gui
        found = []

        def candidate(hwnd, unused):
            if win32gui.GetWindowText(hwnd) == TITLE and self._owns(hwnd):
                found.append(hwnd)

        win32gui.EnumWindows(candidate, None)
        return found[0] if found else None

    def open(self, loop=None):
        if os.name != "nt":
            webbrowser.open(self.url)
            return {"message": "后台管理已在浏览器打开"}
        import win32gui
        if not self._owns(self.hwnd):
            self.hwnd = None
            if self.process is None or self.process.poll() is not None:
                native = os.environ.get("PX_MENU_NATIVE_MANAGER_TRIAL") == "1"
                host = ROOT / ("native/MenuHost.exe" if native else "native/control/ControlHost.exe")
                if not host.is_file():
                    raise RuntimeError(f"后台窗口组件缺失，可手动访问 {self.url}")
                command = [str(host), self.url, str(os.getpid())]
                streams = subprocess.DEVNULL
                if native:
                    if self.manager is None or loop is None:
                        raise RuntimeError(f"后台窗口连接未就绪，可手动访问 {self.url}")
                    command = [str(host), "--manager-window", "--parent", str(os.getpid()),
                               "--icon", str(ROOT / "frontend/public/icon.ico")]
                    streams = subprocess.PIPE
                self.stopping = threading.Event()
                with system_dll_search():
                    self.process = subprocess.Popen(
                        command, stdin=streams, stdout=streams, stderr=subprocess.DEVNULL,
                        creationflags=subprocess.CREATE_NO_WINDOW,
                    )
                if native:
                    threading.Thread(target=self.manager.serve, args=(self.process, loop, self.stopping),
                                     daemon=True, name="native-manager").start()
            deadline = time.monotonic() + 12
            while time.monotonic() < deadline and self.process.poll() is None:
                self.hwnd = self._find_window()
                if self.hwnd:
                    break
                time.sleep(.1)
            if not self.hwnd:
                raise RuntimeError(f"后台窗口未就绪，可手动访问 {self.url}")

        win32gui.ShowWindow(self.hwnd, 9)
        try:
            win32gui.SetForegroundWindow(self.hwnd)
        except Exception:
            pass
        return {"message": "后台管理已打开"}

    def close(self):
        if self.hwnd and self._owns(self.hwnd):
            import win32gui
            self.stopping.set()
            win32gui.PostMessage(self.hwnd, 0x0010, 0, 0)
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                pass
