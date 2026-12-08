"""Install the bundled UXP initially and follow newer versions on close."""
import logging
from .plugins import version
from .settings import atomic_json

class UxpAutoUpdate:
    def __init__(self, runtime):
        self.path=runtime/'uxp-auto-update.json'
        self.phase='idle';self.message='等待检查内置 UXP';self.failed_key=None;self.checked=0

    @property
    def enabled(self):
        import json
        try:return json.loads(self.path.read_text('utf-8')).get('enabled',True) is True
        except FileNotFoundError:return True
        except (OSError,ValueError):return False

    def snapshot(self):return {'enabled':self.enabled,'phase':self.phase,'message':self.message}

    def set_enabled(self, enabled):
        if type(enabled) is not bool:raise ValueError('自动更新选项必须为布尔值')
        atomic_json(self.path,{'enabled':enabled});self.failed_key=None;self.checked=0
        self.phase='idle' if enabled else 'disabled'
        self.message='已启用 UXP 跟随更新' if enabled else '已关闭 UXP 跟随更新'
        return self.snapshot()

    def step(self, manager, blocked=False):
        if not self.enabled:
            self.phase='disabled';return self.snapshot()
        s=manager.status()
        action=self.plan(s)
        if action is None:return self.snapshot()
        if blocked or (action!='minimum' and manager.running()):
            self.wait(action,blocked)
            return self.snapshot()
        registration=s.get('registration',{})
        key=(action,s['version'],s['bundled_version'],registration.get('state'))
        if self.failed_key==key:
            self.phase='error';self.message=self.failed_message
            return self.snapshot()
        try:
            if action=='repair':manager.repair_registration()
            elif action=='minimum':
                manager.sync_minimum_declaration()
                self.plan(manager.status())
                return self.snapshot()
            else:manager.install()
            self.failed_key=None
            self.phase='updated';self.message='UXP 加载登记已自动修复，下次启动 PS 生效' if action=='repair' else '内置 UXP 已自动安装，下次启动 PS 生效'
        except Exception:
            logging.exception('Automatic UXP %s failed',action)
            self.failed_key=key;self.phase='error'
            self.failed_message=self.message=('最低版本声明未同步，请在插件管理中检查' if action=='minimum' else
                'UXP 自动安装失败，请在插件管理中查看安装状态或重新开启自动安装后重试')
        return self.snapshot()

    def wait(self,action,blocked=False):
        self.phase='waiting'
        self.message=('操作或结果待核对，稍后同步最低版本声明' if action=='minimum' else
            '操作或结果待核对，稍后更新 UXP' if blocked else
            'UXP 待安装；保存并关闭 PS 后自动安装' if action=='install' else
            'UXP 待更新；保存并关闭 PS 后自动安装')

    def plan(self,s):
        registration=s.get('registration',{})
        if s.get('config_missing'):
            if not s['enabled']:
                self.phase='inactive';self.message='UXP 已禁用，保留当前选择';return
            if registration.get('state') in ('invalid','disabled'):
                self.phase='blocked';self.message='加载登记需要检查，请在插件管理中修复';return
            return 'update'
        if s['error']:
            self.phase='blocked';self.message='安装异常，请在插件管理中检查';return
        if not s['enabled']:
            self.phase='inactive';self.message='UXP 已禁用，保留当前选择';return
        if registration.get('state') in ('invalid','disabled'):
            self.phase='blocked';self.message='加载登记需要检查，请在插件管理中修复';return
        if not s['installed']:return 'install'
        installed,bundled=version(s['version']),version(s['bundled_version'])
        if installed<bundled:return 'update'
        if installed==bundled and s.get('minimum_declaration_pending'):return 'minimum'
        if registration.get('auto_repair'):return 'repair'
        self.phase='current';self.message='已安装版本已跟随内置插件'
