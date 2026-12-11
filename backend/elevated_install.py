"""Self-elevated extension installer so Windows UAC displays 151500px-menu's own icon."""
import ctypes
from ctypes import wintypes as W
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import uuid

from .paths import runtime_dir
from .photoshop_version import installed_paths
from .uxp_management import photoshop_running
from .version import APP_VERSION


ELEVATED_FLAG = '--elevated-install'
ERROR_CANCELLED = 1223
SEE_MASK_NOCLOSEPROCESS = 0x00000040
SEE_MASK_NOASYNC = 0x00000100


class _ShellExecuteInfoW(ctypes.Structure):
    _fields_ = [
        ('cbSize', W.DWORD),
        ('fMask', ctypes.c_ulong),
        ('hwnd', W.HWND),
        ('lpVerb', W.LPCWSTR),
        ('lpFile', W.LPCWSTR),
        ('lpParameters', W.LPCWSTR),
        ('lpDirectory', W.LPCWSTR),
        ('nShow', ctypes.c_int),
        ('hInstApp', W.HINSTANCE),
        ('lpIDList', ctypes.c_void_p),
        ('lpClass', W.LPCWSTR),
        ('hkeyClass', W.HKEY),
        ('dwHotKey', W.DWORD),
        ('hIconOrMonitor', W.HANDLE),
        ('hProcess', W.HANDLE),
    ]


def _sha256(data):
    return hashlib.sha256(data).hexdigest()


def _validate_connection_json(payload):
    parsed = json.loads(payload.decode('utf-8'))
    if not isinstance(parsed, dict) or set(parsed) != {'folder', 'token'}:
        raise ValueError('画布组件连接配置格式无效')
    folder = parsed.get('folder')
    token = parsed.get('token')
    if not isinstance(folder, str) or not Path(folder).is_absolute():
        raise ValueError('画布组件连接目录无效')
    if not isinstance(token, str) or len(token) != 32 or any(ch not in '0123456789abcdef' for ch in token):
        raise ValueError('画布组件连接凭据无效')


def execute_job(job_path, *, running=photoshop_running, allowed_filter_dirs=None, allowed_canvas_dirs=None):
    """Verify and execute a staged elevated install job strictly inside trusted PS plugin folders."""
    from . import canvas_install, filter_install

    result_path = None
    def _write_result(payload):
        if result_path is None:
            return
        try:
            result_path.parent.mkdir(parents=True, exist_ok=True)
            result_path.write_text(json.dumps(payload, ensure_ascii=False), 'utf-8')
        except OSError:
            pass

    try:
        job_file = Path(job_path).resolve()
        job = json.loads(job_file.read_text('utf-8'))
        if isinstance(job, dict) and isinstance(job.get('result_path'), str):
            result_path = Path(job['result_path'])
        if not isinstance(job, dict) or job.get('version') != APP_VERSION:
            raise ValueError('提权安装任务版本与当前程序不一致')
        if running():
            raise RuntimeError('Photoshop 正在运行，已中止插件目录写入')
        items = job.get('items')
        if not isinstance(items, list) or not items or len(items) > 64:
            raise ValueError('提权安装任务文件清单无效')

        if allowed_filter_dirs is None:
            ps_paths = installed_paths()
            filter_roots = {p.resolve() for p in filter_install.supported_folders(ps_paths)}
        else:
            filter_roots = {Path(p).resolve() for p in allowed_filter_dirs}

        if allowed_canvas_dirs is None:
            ps_paths = installed_paths()
            canvas_roots = {(p / canvas_install.PLUGIN_FOLDER).resolve() for p in canvas_install.supported_folders(ps_paths)}
        else:
            canvas_roots = {Path(p).resolve() for p in allowed_canvas_dirs}

        verified = []
        for item in items:
            if not isinstance(item, dict):
                raise ValueError('安装条目格式无效')
            kind = item.get('kind')
            target = Path(item['target'])
            staged = Path(item['staged'])
            expected_before = item.get('before_sha256')
            expected_payload = item.get('payload_sha256')
            if kind not in ('filter', 'canvas') or not target.is_absolute() or not staged.is_absolute():
                raise ValueError('安装条目路径或类型无效')
            if not isinstance(expected_payload, str) or len(expected_payload) != 64:
                raise ValueError('安装条目缺少有效的 SHA-256 校验')
            payload = staged.read_bytes()
            if _sha256(payload) != expected_payload:
                raise ValueError(f'暂存文件校验不匹配：{target.name}')

            if kind == 'filter':
                filter_install.plain_path(target)
                if target.parent.resolve() not in filter_roots:
                    raise ValueError(f'目标路径不属于受信任的 Photoshop 滤镜目录：{target}')
                if target.name not in filter_install.NATIVE:
                    raise ValueError(f'不允许写入未知滤镜文件：{target.name}')
                if filter_install.digest(target.name, payload) != filter_install.REVISIONS[target.name][-1]:
                    raise ValueError(f'滤镜文件与内置版本摘要不一致：{target.name}')
            else:
                canvas_install.plain_path(target)
                if target.parent.resolve() not in canvas_roots:
                    raise ValueError(f'目标路径不属于受信任的 Photoshop Generator 目录：{target}')
                if target.name not in canvas_install.KNOWN_FILES:
                    raise ValueError(f'不允许写入未知画布组件文件：{target.name}')
                if target.name in canvas_install.FILES:
                    bundled = (canvas_install.BUNDLE / target.name).read_bytes()
                    if payload != bundled:
                        raise ValueError(f'画布组件文件与内置版本不一致：{target.name}')
                elif target.name == 'connection.json':
                    _validate_connection_json(payload)

            current = target.read_bytes() if target.exists() else None
            current_hash = _sha256(current) if current is not None else None
            if current_hash != expected_before:
                raise RuntimeError(f'安装期间目标文件已变化：{target}')
            verified.append((kind, target, current, payload, expected_payload))

        written = []
        try:
            for kind, target, before, payload, expected_payload in verified:
                if running():
                    raise RuntimeError('Photoshop 正在运行，已中止插件目录写入')
                if kind == 'filter':
                    filter_install.replace_file(target, before, payload)
                else:
                    canvas_install.replace_file(target, before, payload)
                written.append((kind, target, before, payload))
                if not target.exists() or _sha256(target.read_bytes()) != expected_payload:
                    raise RuntimeError(f'写入后校验失败：{target}')
        except Exception:
            if not running():
                for kind, target, before, payload in reversed(written):
                    try:
                        if kind == 'filter':
                            filter_install.replace_file(target, payload, before)
                        else:
                            canvas_install.replace_file(target, payload, before)
                    except OSError:
                        pass
            raise

        _write_result({'ok': True, 'written': len(written)})
        return 0
    except Exception as exc:
        _write_result({'ok': False, 'error': str(exc)})
        return 1


def can_self_elevate():
    """Return True when running from the frozen 151500px-menu.exe with embedded app icon."""
    if os.name != 'nt' or not getattr(sys, 'frozen', False):
        return False
    exe = Path(sys.executable)
    return exe.is_file() and exe.name.lower() in ('151500px-menu.exe', 'photoshopmenu.exe')


def _launch_runas_and_wait(executable, parameters, working_dir, timeout_ms=120000):
    shell32 = ctypes.windll.shell32
    kernel32 = ctypes.windll.kernel32
    shell32.ShellExecuteExW.argtypes = [ctypes.POINTER(_ShellExecuteInfoW)]
    shell32.ShellExecuteExW.restype = W.BOOL

    info = _ShellExecuteInfoW()
    info.cbSize = ctypes.sizeof(_ShellExecuteInfoW)
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC
    info.hwnd = None
    info.lpVerb = 'runas'
    info.lpFile = str(executable)
    info.lpParameters = str(parameters)
    info.lpDirectory = str(working_dir)
    info.nShow = 0  # SW_HIDE — no console window flash

    if not shell32.ShellExecuteExW(ctypes.byref(info)):
        err = ctypes.get_last_error() or ctypes.GetLastError()
        if err == ERROR_CANCELLED:
            raise PermissionError('已取消管理员授权')
        raise OSError(err, f'无法请求 Windows 管理员授权（错误码 {err}）')

    handle = info.hProcess
    if not handle:
        raise RuntimeError('未能追踪管理员安装进程')
    try:
        wait_res = kernel32.WaitForSingleObject(handle, timeout_ms)
        if wait_res != 0:
            raise RuntimeError('管理员安装进程等待超时')
        exit_code = W.DWORD(1)
        if not kernel32.GetExitCodeProcess(handle, ctypes.byref(exit_code)):
            raise RuntimeError('无法读取管理员安装进程退出码')
        return int(exit_code.value)
    finally:
        kernel32.CloseHandle(handle)


def authorize_batched_install(tagged_plans, running, *, runtime=None, launcher=None):
    """Stage one or more (kind, plan) batches and run a single UAC-elevated 151500px-menu.exe."""
    flat = []
    for kind, plan in tagged_plans:
        for path, before, payload in plan:
            flat.append((kind, Path(path), before, payload))
    if not flat:
        return
    if running():
        raise RuntimeError('请先保存并关闭 Photoshop，再进行管理员授权安装')

    base = Path(runtime) if runtime is not None else runtime_dir()
    stage_root = base / 'elevated-install'
    stage_root.mkdir(parents=True, exist_ok=True)
    job_dir = Path(tempfile.mkdtemp(prefix=f'job-{uuid.uuid4().hex[:8]}-', dir=stage_root))
    try:
        items = []
        for idx, (kind, target, before, payload) in enumerate(flat):
            staged_file = job_dir / f'{idx:02d}-{target.name}.bin'
            staged_file.write_bytes(payload)
            items.append({
                'kind': kind,
                'name': target.name,
                'target': str(target),
                'before_sha256': _sha256(before) if before is not None else None,
                'payload_sha256': _sha256(payload),
                'staged': str(staged_file),
            })
        result_path = job_dir / 'result.json'
        job_path = job_dir / 'job.json'
        job_path.write_text(json.dumps({
            'version': APP_VERSION,
            'items': items,
            'result_path': str(result_path),
        }, ensure_ascii=False, indent=2), 'utf-8')

        if launcher is not None:
            rc = launcher(job_path)
        else:
            params = f'{ELEVATED_FLAG} "{job_path}"'
            rc = _launch_runas_and_wait(Path(sys.executable), params, Path(sys.executable).parent)

        result = None
        if result_path.exists():
            try:
                result = json.loads(result_path.read_text('utf-8'))
            except (OSError, ValueError):
                result = None

        if rc != 0 or not (isinstance(result, dict) and result.get('ok') is True):
            detail = result.get('error') if isinstance(result, dict) and result.get('error') else f'退出码 {rc}'
            raise RuntimeError(f'管理员安装未完成：{detail}')

        for _, target, _, payload in flat:
            if not target.exists() or target.read_bytes() != payload:
                raise RuntimeError(f'管理员安装后核验不一致：{target}')
    finally:
        shutil.rmtree(job_dir, ignore_errors=True)


def cli():
    if len(sys.argv) < 2:
        sys.exit(2)
    try:
        code = execute_job(sys.argv[1])
    except Exception:
        code = 1
    sys.exit(int(code))
