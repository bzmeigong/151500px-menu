"""Transient cut/move gesture owned by one Photoshop document and desktop session."""
import asyncio
import json
import time

from .layer_context import fresh
from .operation_target import validate_target


def ids(value):
    if (not isinstance(value, list) or not 1 <= len(value) <= 512 or
            any(type(i) is not int or i <= 0 for i in value) or len(set(value)) != len(value)):
        raise ValueError('无效的移动图层选择')
    return list(value)


def move_params(value):
    if (not isinstance(value, dict) or set(value) != {'source_ids', 'target_ids', 'placement'} or
            value['placement'] not in ('before', 'after')):
        raise ValueError('无效的图层移动参数')
    return {'source_ids': ids(value['source_ids']), 'target_ids': ids(value['target_ids']), 'placement': value['placement']}


def current_selection(snapshot,target):
    return (isinstance(snapshot,dict) and fresh(snapshot) and
            all(snapshot.get(k)==target[k] for k in ('session','document_id','layer_ids')))


def published_selection_changed(snapshot,target):
    if not isinstance(snapshot,dict) or type(snapshot.get('plugin_time_ms')) not in (int,float) or not fresh(snapshot):
        return False
    session=snapshot.get('session')
    if not isinstance(session,str) or not session:return False
    if session!=target['session']:return True
    document=snapshot.get('document_id')
    layers=snapshot.get('layer_ids')
    if snapshot.get('kind')=='none' and 'document_id' in snapshot and layers==[]:
        return True
    if type(document) is not int or document<=0:return False
    if document!=target['document_id']:return True
    if (not isinstance(layers,list) or not layers or any(type(layer) is not int or layer<=0 for layer in layers)
            or layers!=sorted(set(layers))):return False
    active=snapshot.get('active_layer_id')
    return layers!=target['layer_ids'] or type(active) is int and active in layers and active!=target['active_layer_id']


class LayerMoveManager:
    def __init__(self, app):
        self.app = app
        self.epoch = 0
        self.owner = 0
        self.sources = []
        self.original = self.target = self.view = None
        self.monitor = None
        self.observation_lock = asyncio.Lock()

    def emit(self, phase, **values):
        self.app.desktop._send_menu_event({'type': 'layer.move.state', 'phase': phase, 'epoch': self.epoch,
            'owner': self.owner, 'count': len(self.sources), **values})

    def clear(self):
        self.epoch += 1
        self.emit('idle')
        self.owner = 0
        self.sources = []
        self.original = self.target = self.view = None
        self.app.desktop.layer_move_active = False
        self.app.desktop._native_config()

    def ensure_idle(self):
        app = self.app
        app.require_uxp_enabled()
        if (app.updating or app.closing or app.photoshop_launcher.active or app.stability.active or
                app.operation_lock.locked() or app.bridge.busy or getattr(app.bridge, '_queue', [])):
            raise RuntimeError('正在执行其他操作，请稍后再试')

    def workspace(self):
        desk = self.app.desktop
        owner = desk.clipboard_workspace()
        if not desk.visible:
            desk.require_layer_frame()
        elif desk.menu_tools_active or desk.color_editor_active:
            raise RuntimeError('请先退出编辑')
        return owner

    async def inspect(self, query):
        self.ensure_idle()
        async with self.app.operation_lock:
            response = await asyncio.to_thread(self.app.bridge.transport.call, 'inspect', layer_move=query)
            return response['layer_move']

    async def mark(self):
        snapshot = self.app.desktop.layer_context
        expected = None
        if isinstance(snapshot, dict) and fresh(snapshot) and snapshot.get('layer_ids'):
            expected = (snapshot.get('session'), snapshot.get('document_id'), tuple(snapshot['layer_ids']))
        # A new shortcut supersedes the old marker even when its target is
        # being inspected. Let that read exit before binding the new selection.
        self.clear()
        epoch = self.epoch
        async with self.observation_lock:
            if epoch != self.epoch:return
            self.ensure_idle()
            # The prefix may have queued a menu open/pin on another executor thread.
            # Finish that transition before taking the focus ticket. Host reads do
            # not hold the panel lock.
            async with self.app.panel_lock:
                if epoch != self.epoch:return
                ticket = await asyncio.to_thread(self.app.desktop.layer_move_mark_workspace)
            if epoch != self.epoch:return
            if expected is None:
                first = (await self.inspect({'mode':'mark'}))['target']
                if epoch != self.epoch:return
                validate_target(first)
                expected = (first['session'],first['document_id'],tuple(first['layer_ids']))
            view = await self.inspect({'mode': 'mark'})
            if epoch != self.epoch:return
            await asyncio.to_thread(self.app.desktop.layer_move_mark_workspace, ticket)
            if epoch != self.epoch:return
            self.ensure_idle()
            target = view['target']
            validate_target(target)
            if expected != (target['session'], target['document_id'], tuple(target['layer_ids'])):
                raise RuntimeError('标记期间选区已改变，请重新按快捷键')
            self.sources = ids(view['source_ids'])
            self.owner, self.original = ticket[0], target
            self.emit('waiting')
            self.app.desktop.layer_move_active = True
            self.app.desktop._native_config()
            self.monitor = asyncio.create_task(self.watch(epoch))

    def publish_target(self, view):
        target = view['target']
        validate_target(target)
        if (target['session'], target['document_id']) != (self.original['session'], self.original['document_id']):
            self.clear()
            return
        self.target, self.view = target, view
        if target['layer_ids'] == self.original['layer_ids'] or set(target['layer_ids']) == set(self.sources):
            self.emit('waiting')
            self.target = self.view = None
        else:
            self.emit('target', target_ids=target['layer_ids'], target_name=view['target_name'],
                can_before=view['can_before'], can_after=view['can_after'],
                reason_before=view['reason_before'], reason_after=view['reason_after'])

    async def watch(self, epoch):
        previous = None
        raced_snapshot = None
        missing_since = last_background_check = None
        while self.epoch == epoch and not self.app.closing:
            await asyncio.sleep(.12)
            if self.epoch != epoch:return
            desk = self.app.desktop
            if not desk.settings['enabled'] or desk.photoshop_absent:
                self.clear()
                return
            if not desk.photoshop_foreground:
                # A hidden gesture must not survive a plugin disconnect or reload.
                missing_since = None
                if last_background_check is None or time.monotonic()-last_background_check >= 2:
                    last_background_check=time.monotonic()
                    try:
                        session=self.original['session']
                        _, heartbeat=await asyncio.to_thread(self.app.bridge._observe_transport)
                        live=(heartbeat.get('session')==session and
                              0<=time.time()*1000-heartbeat['plugin_time_ms']<15000)
                    except (ValueError,OSError,RuntimeError,KeyError,TypeError):
                        live=False
                    if self.epoch!=epoch:return
                    if not live:
                        self.clear()
                        return
                continue
            last_background_check = None
            snapshot = desk.layer_context
            session = snapshot.get('session') if isinstance(snapshot, dict) and fresh(snapshot) else None
            document = snapshot.get('document_id') if session else None
            has_document = type(document) is int and document > 0
            if session and (session != self.original['session'] or
                            has_document and document != self.original['document_id']):
                self.clear()
                return
            # Photoshop can briefly report no active document during a palette
            # click. Retire the old placement immediately and wait for a fresh
            # document before resolving another target.
            if not has_document:
                if missing_since is None:missing_since = time.monotonic()
                if self.target is not None:
                    self.target = self.view = None
                    self.emit('waiting')
                    previous = None
                if time.monotonic() - missing_since > 2:
                    self.clear()
                    return
                continue
            missing_since = None
            key = (tuple(snapshot['layer_ids']),snapshot.get('locked'),snapshot.get('background'),snapshot.get('same_parent'))
            if key == previous and self.target is not None:continue
            if self.target is not None:
                self.target = self.view = None
                self.emit('waiting')
            if not key[0] or list(key[0])==self.original['layer_ids'] or set(key[0])==set(self.sources):
                previous = key
                continue
            if raced_snapshot==(key,snapshot['plugin_time_ms']):continue
            if self.app.operation_lock.locked() or self.app.bridge.busy:continue
            try:
                async with self.observation_lock:
                    if self.epoch != epoch:return
                    view = await self.inspect({'mode': 'target', 'session': self.original['session'],
                        'document_id': self.original['document_id'], 'source_ids': self.sources})
                if self.epoch != epoch:return
                if view.get('changed_document'):
                    self.clear()
                    return
                if view.get('changed_selection') is True:
                    # A completed read saw the user navigate while Photoshop walked the tree.
                    # Wait for a new host observation before independently inspecting its target.
                    raced_snapshot=(key,snapshot['plugin_time_ms'])
                    continue
                if (not current_selection(desk.layer_context,view['target']) or
                        tuple(view['target']['layer_ids'])!=key[0] or not desk.photoshop_foreground):
                    continue
                self.publish_target(view)
                previous = key
            except Exception as error:
                if self.epoch == epoch:
                    owner = self.owner
                    self.clear()
                    await asyncio.to_thread(desk.clipboard_feedback, owner, str(error))
                return

    async def execute(self, click, menu_epoch=None):
        target = self.target
        if (not target or not self.view or not isinstance(click, dict) or click.get('epoch') != self.epoch or
                click.get('target_ids') != target['layer_ids']):
            return
        placement = click.get('placement')
        params = move_params({'source_ids': self.sources, 'target_ids': target['layer_ids'], 'placement': placement})
        if self.view.get('can_' + placement) is not True:
            raise RuntimeError(self.view['reason_' + placement])
        self.ensure_idle()
        if self.observation_lock.locked():raise RuntimeError('正在核对图层移动目标，请稍后再试')
        desk = self.app.desktop
        owner, epoch, visible = self.owner, self.epoch, desk.visible
        if menu_epoch is None:menu_epoch=desk.menu_epoch

        def current():
            if epoch!=self.epoch or self.target!=target or desk.menu_epoch!=menu_epoch or desk.visible!=visible:
                return False
            if not current_selection(desk.layer_context,target):
                self.target=self.view=None
                self.emit('waiting')
                return False
            return True

        async with self.observation_lock:
            if not current():return
            ticket=None
            if visible:
                if owner!=await asyncio.to_thread(self.workspace):return
            else:
                ticket=await asyncio.to_thread(desk.layer_move_click_workspace,owner,menu_epoch,choice=click.get('choice'))
        if not current():return
        self.ensure_idle()
        async with self.app.operation_lock:
            async def require_workspace():
                if ticket is not None:
                    await asyncio.to_thread(desk.layer_move_click_workspace,owner,menu_epoch,ticket)
                elif owner!=await asyncio.to_thread(self.workspace):
                    raise RuntimeError('移动前 Photoshop 窗口已改变')
            await require_workspace()
            if not current():return
            self.clear()
            dispatch_epoch=self.epoch
            async def guard(bound):
                await require_workspace()
                if self.epoch!=dispatch_epoch or desk.menu_epoch!=menu_epoch or desk.visible!=visible:
                    raise RuntimeError('移动前菜单或目标选区已改变')
                # Busy may expire or clear the public selection cache. Require
                # the live capture, and reject a fresh observation that disagrees.
                if validate_target(bound)!=validate_target(target) or bound.get('session')!=target['session']:
                    raise RuntimeError('移动前捕获的文档或图层选区已改变')
                if published_selection_changed(desk.layer_context,target):
                    raise RuntimeError('移动前菜单或目标选区已改变')
            result = await self.app.bridge.execute_layer_move(target, params, guard)
            value = json.loads(result['result'])
            if value.get('verified') is not True:raise RuntimeError('移动结果未核验')
        message = ('图层已在目标位置' if value.get('unchanged') else
            f"已将 {value['count']} 个图层移到目标{'上方' if placement == 'before' else '下方'}")
        await asyncio.to_thread(self.app.desktop.clipboard_feedback, owner, message)
