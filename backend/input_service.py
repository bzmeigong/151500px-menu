"""Inspect and remove the retired machine-wide PhotoshopMenu TSF service."""
import ctypes
import hashlib
import json
import os
import sys
import secrets
import time
from pathlib import Path
from .paths import resource_root

CLSID = '{A4D1C7F2-5E3B-4C8D-9F01-6B2E8D4A7C15}'
DESCRIPTION = '151500px-menu 输入法服务'
LANGIDS = (0x0804, 0x0409)
TIP_KEY = rf'SOFTWARE\Microsoft\CTF\TIP\{CLSID}'
CLASS_KEY = rf'SOFTWARE\Classes\CLSID\{CLSID}'
FILES = ('InputService.dll', 'InputContext.dll')
PAYLOAD = 'service.json'
PROGRAM_DATA = Path(os.environ.get('ProgramData', r'C:\ProgramData')) / 'PhotoshopMenu' / 'InputService'


def _read_hklm(path, name='', *, strict=False):
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, path, 0, winreg.KEY_READ | winreg.KEY_WOW64_64KEY) as key:
            return winreg.QueryValueEx(key, name)[0]
    except FileNotFoundError:
        return None
    except OSError:
        if strict:raise
        return None


def status():
    """Report legacy registration separately from the current process-local transport."""
    server = _read_hklm(CLASS_KEY + r'\InprocServer32')
    description = _read_hklm(TIP_KEY)
    languages = [lang for lang in LANGIDS
                 if _read_hklm(rf'{TIP_KEY}\LanguageProfile\0x00000000\0x{lang:04x}', 'Enable') == 1]
    return {'registered': bool(server or description), 'server': server or '', 'languages': languages,
            'install_dir': str(PROGRAM_DATA), 'channel': 'injection', 'needs_admin': True}


def request(operation, receipt_dir, timeout=120):
    """Launch the elevated helper and return its receipt content."""
    if operation != 'remove':
        raise ValueError('未知的输入法服务操作')
    receipt = Path(receipt_dir) / f'input-service-remove-{secrets.token_hex(16)}.json'
    executable, arguments = _elevated_command(operation, receipt)
    result = ctypes.windll.shell32.ShellExecuteW(None, 'runas', str(executable), arguments,
                                                 str(Path(executable).parent), 1)
    if result <= 32:
        raise RuntimeError('已取消管理员授权，输入法服务未更改')
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if receipt.is_file():
            try:
                content = json.loads(receipt.read_text('utf-8'))
            except (OSError, ValueError):
                time.sleep(0.2)
                continue
            try:
                receipt.unlink()
            except OSError:
                pass
            if not content.get('ok'):
                raise RuntimeError(content.get('error') or '输入法服务操作失败')
            return content
        time.sleep(0.25)
    raise RuntimeError('等待管理员操作结果超时；请重新打开后台确认状态')


def _elevated_command(operation, receipt):
    if getattr(sys, 'frozen', False):
        return Path(sys.executable), f'--input-service {operation} --receipt "{receipt}"'
    return Path(sys.executable), f'"{Path(resource_root()) / "main.py"}" --input-service {operation} --receipt "{receipt}"'


def apply_privileged(operation, receipt):
    """Runs only inside the elevated helper; writes the receipt the backend waits for."""
    value = {'ok': False, 'operation': operation, 'at': round(time.time())}
    try:
        if operation == 'remove':
            value.update(_remove())
        else:
            raise ValueError('未知的输入法服务操作')
        value['ok'] = True
    except Exception as exc:
        value['error'] = str(exc) or type(exc).__name__
    with Path(receipt).open('x', encoding='utf-8') as out:
        json.dump(value, out, ensure_ascii=False)
    return value


def _remove():
    import winreg
    server = _read_hklm(CLASS_KEY + r'\InprocServer32', strict=True)
    if server is not None and (not isinstance(server,str) or Path(server) != PROGRAM_DATA/'InputService.dll'):
        raise ValueError('旧输入服务指向其他程序，请核对注册信息')
    for key in (CLASS_KEY, TIP_KEY):
        if _read_hklm(key, strict=True) not in (None, DESCRIPTION):
            raise ValueError('旧输入服务注册项身份不一致')
    manifest = PROGRAM_DATA / PAYLOAD
    paths = [PROGRAM_DATA / name for name in FILES]
    removed = []
    if manifest.exists() or any(path.exists() for path in paths):
        # The original installer recorded both hashes. Leave an unrecognised
        # directory or independently replaced file intact.
        if any(path.resolve() != path for path in [PROGRAM_DATA, manifest, *paths]):
            raise ValueError('旧输入服务目录存在重定向')
        record = json.loads(manifest.read_text('utf-8'))
        files = record.get('files')
        if record.get('version') != 1 or record.get('clsid') != CLSID or not isinstance(files,dict) or set(files) != set(FILES):
            raise ValueError('旧输入服务安装清单不匹配')
        for path in paths:
            if path.exists() and hashlib.sha256(path.read_bytes()).hexdigest() != files[path.name]:
                raise ValueError('旧输入服务文件已改变：' + path.name)
    for key in (TIP_KEY, CLASS_KEY):
        _delete_tree(winreg.HKEY_LOCAL_MACHINE, key)
    for path in [*paths, manifest]:
        if path.is_file():
            path.unlink()
            removed.append(path.name)
    try:
        PROGRAM_DATA.rmdir()
    except OSError:
        pass
    return {'message': '输入法服务已卸载；重启 Photoshop 后恢复原输入法行为',
            'requires_photoshop_restart': True, 'files': removed}


def _delete_tree(root, path):
    import winreg
    try:
        key = winreg.OpenKey(root, path, 0, winreg.KEY_READ | winreg.KEY_WRITE | winreg.KEY_WOW64_64KEY)
    except FileNotFoundError:
        return
    while True:
        try:
            child = winreg.EnumKey(key, 0)
        except OSError as exc:
            if exc.winerror != 259:raise
            break
        _delete_tree(root, path + '\\' + child)
    key.Close()
    try:
        winreg.DeleteKey(root, path)
    except FileNotFoundError:
        pass
