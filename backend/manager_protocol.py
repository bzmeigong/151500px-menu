"""Private inherited-pipe management protocol for MenuHost."""
import asyncio
import json
import logging
import os
from pathlib import Path
import stat
from tempfile import NamedTemporaryFile

from .plugins import MAX_PACKAGE
from .settings import shortcut_issues


MAX_REQUEST = 32 * 1024
MAX_RESPONSE = 8 * 1024 * 1024
SHORTCUTS = {'toggle', 'hide', 'select', 'color', 'moveToTop', 'moveToBottom', 'selectAbove',
             'selectBelow', 'extendAbove', 'extendBelow', 'copyShapeFill', 'copyStyle', 'pasteStyle', 'editStyle',
             'convertSmartObject', 'cutMove'}
SETTINGS = dict.fromkeys(('enabled', 'ime_hook', 'shortcut_corner_tip', 'right_click_hide', 'remote_compatibility', 'open_control_on_start'), bool)
SETTINGS.update(dict.fromkeys(('render_mode', 'gradient_layer_tint', 'update_url'), str))
SETTINGS.update(dict.fromkeys(('menu_width', 'menu_height'), int))
SETTINGS.update({f'shortcuts.{key}': str for key in SHORTCUTS})

ACTIONS = {
    'status', 'photoshop.start', 'service.restart', 'service.restart.desktop', 'service.quit', 'language.set',
    'uxp.install', 'uxp.enable', 'uxp.disable', 'uxp.repair-registration', 'uxp.apply-language',
    'uxp.rollback', 'plugin.rollback', 'uxp.uninstall', 'plugin.uninstall', 'uxp.auto', 'filter.auto',
    'filter.authorize', 'canvas.auto', 'canvas.authorize', 'input.service.remove', 'plugin.check', 'plugin.download', 'plugin.install',
    'photoshop.com.status', 'photoshop.com.switch', 'photoshop.com.restore',
    'application.update.check', 'application.update.download', 'application.update.install',
    'application.update.auto', 'diagnostics.start', 'version.health.acknowledge', 'stability.start',
    'stability.stop', 'stability.cleanup', 'tasks.cancel', 'tasks.reconcile', 'tasks.reconcile.dismiss', 'logs.read',
}
REPORTS = {'diagnostics.export', 'version.health.export', 'stability.export', 'tasks.list'}


def file_path(value, suffix):
    if not isinstance(value, str) or len(value) > 8192:
        raise ValueError('文件路径无效')
    path = Path(value)
    if not path.is_absolute() or path.suffix.lower() != suffix or path.is_reserved():
        raise ValueError('请选择本地文件系统中的有效文件')
    if os.name == 'nt' and (value.startswith(('\\\\?\\', '\\\\.\\')) or ':' in str(path.relative_to(path.anchor))):
        raise ValueError('该文件路径不受支持')
    return path


def file_stamp(path):
    try:
        status = path.lstat()
    except FileNotFoundError:
        return None
    if not stat.S_ISREG(status.st_mode):
        raise ValueError('请选择普通文件')
    return (status.st_ino, status.st_size, status.st_mtime_ns)


def package_bytes(path):
    file_stamp(path)
    with path.open('rb') as stream:
        body = stream.read(MAX_PACKAGE + 1)
    if len(body) > MAX_PACKAGE:
        raise ValueError('安装包必须小于 5 MiB')
    return body


def write_export(path, stamp, content):
    with NamedTemporaryFile(dir=path.parent, prefix='.menu-export-', delete=False) as stream:
        temp = Path(stream.name)
        try:
            stream.write(content)
            stream.close()
            if file_stamp(path) != stamp:
                raise ValueError('导出目标已变化，请重新选择')
            if stamp is not None:
                os.replace(temp, path)
            elif os.name == 'nt':
                temp.rename(path)  # Windows rename fails if a new destination just appeared.
            else:
                os.link(temp, path)
        finally:
            stream.close()
            temp.unlink(missing_ok=True)


class ManagerProtocol:
    def __init__(self, application):
        self.application = application

    async def request(self, action, args):
        app = self.application
        if action in ACTIONS:
            return await app.dispatch(action, args)
        if getattr(app, 'closing', False) or getattr(app, 'updating', False):
            raise RuntimeError('后台正在关闭或更新，请稍后重试')
        if action == 'settings.shortcuts.validate':
            shortcuts = args.get('shortcuts')
            if (set(args) != {'shortcuts'} or not isinstance(shortcuts, dict) or
                    set(shortcuts) != SHORTCUTS or any(not isinstance(value, str) for value in shortcuts.values())):
                raise ValueError('快捷键设置不完整')
            return {'issues': {name: issue[0] for name, issue in shortcut_issues(shortcuts).items()}}
        if action == 'settings.patch':
            patch = args.get('settings')
            if not isinstance(patch, dict) or not patch or any(
                key not in SETTINGS or type(value) is not SETTINGS[key] for key, value in patch.items()
            ):
                raise ValueError('管理设置无效')
            settings = app.preferences.get()
            shortcuts = settings['shortcuts'].copy()
            for key, value in patch.items():
                if key.startswith('shortcuts.'):
                    shortcuts[key[len('shortcuts.'):]] = value
                else:
                    settings[key] = value
            settings['shortcuts'] = shortcuts
            return await app.dispatch('settings.save', {'settings': settings})
        if action in ('package.preview', 'package.export'):
            kind = args.get('kind')
            if kind not in ('uxp', 'plugins'):
                raise ValueError('安装包类型无效')
            manager = app.uxp if kind == 'uxp' else app.plugins
            path = file_path(args.get('path'), '.zip')
            if action == 'package.preview':
                return await asyncio.to_thread(lambda: manager.prepare(package_bytes(path)))
            stamp = await asyncio.to_thread(file_stamp, path)
            content = await asyncio.to_thread(manager.export)
        elif action == 'report.export' and isinstance(args.get('report'), str) and args['report'] in REPORTS:
            path = file_path(args.get('path'), '.json')
            stamp = await asyncio.to_thread(file_stamp, path)
            value = await app.dispatch(args['report'], {})
            content = json.dumps(value, ensure_ascii=False, indent=2).encode('utf-8')
        else:
            raise ValueError('未知的管理操作')
        await asyncio.to_thread(write_export, path, stamp, content)
        return {'message': '已导出文件'}

    def serve(self, process, loop, stopping):
        """Run from the pipe reader thread. Once dispatched, a request runs exactly once."""
        last_id = 0
        try:
            with process.stdout, process.stdin:
                while not stopping.is_set():
                    line = process.stdout.readline(MAX_REQUEST + 1)
                    if stopping.is_set() or not line:
                        break
                    if len(line) > MAX_REQUEST or not line.endswith(b'\n'):
                        break
                    request_id = None
                    try:
                        request = json.loads(line)
                        if not isinstance(request, dict) or set(request) != {'id', 'action', 'args'}:
                            raise ValueError('无效的管理请求')
                        request_id, action, args = request['id'], request['action'], request['args']
                        if type(request_id) is not int or request_id != last_id + 1 or not isinstance(action, str) or not isinstance(args, dict):
                            raise ValueError('管理请求身份无效')
                        last_id = request_id
                        pending = asyncio.run_coroutine_threadsafe(self.request(action, args), loop)
                        value = pending.result()
                        response = {'id': request_id, 'pid': os.getpid(), 'ok': True, 'data': value}
                    except Exception as error:
                        if not isinstance(error, (ValueError, RuntimeError, OSError)):
                            logging.exception('Native manager request failed')
                        response = {'id': request_id, 'pid': os.getpid(), 'ok': False,
                                    'error': str(error) or '管理操作失败'}
                    body = json.dumps(response, ensure_ascii=False, separators=(',', ':')).encode('utf-8') + b'\n'
                    if len(body) > MAX_RESPONSE:
                        body = json.dumps({'id': request_id, 'pid': os.getpid(), 'ok': False,
                                           'error': '管理响应超限，请核对操作结果'}, ensure_ascii=False).encode('utf-8') + b'\n'
                    if stopping.is_set():
                        break
                    process.stdin.write(body)
                    process.stdin.flush()
        except (BrokenPipeError, OSError):
            return
