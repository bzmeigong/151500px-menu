import asyncio
import copy
import json
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock, patch

from backend.commands import validate_command
from backend.layer_move import LayerMoveManager
from backend.settings import DEFAULTS, Settings, validate


def selection(doc, *layers, session='s'):
    return dict(session=session, document_id=doc, layer_ids=sorted(layers), active_layer_id=layers[0])


def view(target, source, before=True, after=True):
    return dict(target=target, source_ids=source, target_name='B', can_before=before, can_after=after,
                reason_before='' if before else 'locked', reason_after='' if after else 'background')


class MoveSettingsTests(unittest.TestCase):
    def test_default_conflicts_and_explicit_disable(self):
        for assigned, expected in [(' CAPSLOCK+X ', ''), ('ctrl+f9', 'capslock+x')]:
            data=copy.deepcopy(DEFAULTS)
            del data['shortcuts']['cutMove']
            data['shortcuts']['editStyle']=assigned
            self.assertEqual(validate(data)['shortcuts']['cutMove'],expected)
            with tempfile.TemporaryDirectory() as temp:
                path=Path(temp)/'settings.json'
                path.write_text(json.dumps(data),encoding='utf-8')
                self.assertEqual(Settings(path).get()['shortcuts']['cutMove'],expected)
        data=copy.deepcopy(DEFAULTS)
        data['shortcuts']['cutMove']=''
        self.assertEqual(validate(data)['shortcuts']['cutMove'],'')

    def test_move_parameter_validation(self):
        params={'source_ids':[1],'target_ids':[2],'placement':'after'}
        self.assertEqual(validate_command('layer.moveToTarget',params).channel,'uxp-local-files')
        for wrong in [dict(source_ids=[]),dict(source_ids=[True]),dict(target_ids=[2,2]),dict(target_ids=list(range(1,514))),dict(placement='inside'),dict(extra=0)]:
            with self.assertRaises(ValueError):validate_command('layer.moveToTarget',{**params,**wrong})


class LayerMoveTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        bridge=Mock(busy=False,_queue=[])
        bridge.execute_layer_move=AsyncMock(return_value={'result':'{"verified":true,"count":1}'})
        self.desktop=Mock(visible=False,layer_move_active=False,photoshop_foreground=True,photoshop_absent=False,
                          settings={'enabled':True})
        self.desktop.clipboard_workspace.return_value=123
        self.desktop.layer_move_mark_workspace.return_value=(123,101,2,130,8)
        self.app=SimpleNamespace(bridge=bridge,desktop=self.desktop,require_uxp_enabled=lambda:None,
            updating=False,closing=False,photoshop_launcher=Mock(active=False),stability=Mock(active=False),operation_lock=asyncio.Lock())
        self.manager=LayerMoveManager(self.app)
        self.markView=view(selection(7,1,6),[1])
        self.targetView=view(selection(7,4),[1],after=False)

    async def mark(self):
        self.app.bridge.transport.call.return_value={'layer_move':self.markView}
        await self.manager.mark()

    async def asyncTearDown(self):
        self.manager.clear()
        if self.manager.monitor:await self.manager.monitor

    async def test_mark_rearm_cancel_and_only_matching_click_dispatches(self):
        await self.mark()
        epoch=self.manager.epoch
        self.assertTrue(self.desktop.layer_move_active)
        self.assertEqual(self.manager.sources,[1])
        self.manager.publish_target(self.targetView)
        await self.manager.execute(dict(epoch=epoch-1,target_ids=[4],placement='before'))
        await self.manager.execute(dict(epoch=epoch,target_ids=[5],placement='before'))
        with self.assertRaisesRegex(RuntimeError,'background'):
            await self.manager.execute(dict(epoch=epoch,target_ids=[4],placement='after'))
        self.app.bridge.execute_layer_move.assert_not_awaited()
        self.manager.publish_target(self.markView)
        self.assertIsNone(self.manager.target)
        await self.mark()
        self.assertGreater(self.manager.epoch,epoch)
        self.manager.publish_target(self.targetView)
        await self.manager.execute(dict(epoch=self.manager.epoch,target_ids=[4],placement='before'))
        self.app.bridge.execute_layer_move.assert_awaited_once()
        self.assertFalse(self.desktop.layer_move_active)

    async def test_mark_refuses_selection_changed_since_shortcut(self):
        self.desktop.layer_context={**selection(7,12),'plugin_time_ms':time.time()*1000}
        with self.assertRaisesRegex(RuntimeError,'选区已改变'):
            await self.mark()
        self.assertFalse(self.desktop.layer_move_active)

    async def test_focus_changed_during_read_cannot_arm(self):
        self.desktop.layer_move_mark_workspace.side_effect=[(123,101,2,130,8),RuntimeError('focus changed')]
        with self.assertRaisesRegex(RuntimeError,'focus changed'):await self.mark()
        self.assertFalse(self.desktop.layer_move_active)
        self.app.bridge.transport.call.assert_called_once_with('inspect',layer_move={'mode':'mark'})
        self.app.bridge.execute_layer_move.assert_not_awaited()

    async def test_changed_document_and_stale_session_clear_mark(self):
        await self.mark()
        self.manager.publish_target(view(selection(8,4),[1]))
        self.assertIsNone(self.manager.target)
        self.assertFalse(self.desktop.layer_move_active)
        await self.mark()
        self.manager.publish_target(view(selection(7,4,session='other'),[1]))
        self.assertFalse(self.desktop.layer_move_active)

    async def test_rejects_busy_and_does_not_retry_unknown(self):
        await self.mark()
        self.manager.publish_target(self.targetView)
        click=dict(epoch=self.manager.epoch,target_ids=[4],placement='before')
        self.app.bridge.busy=True
        with self.assertRaises(RuntimeError):await self.manager.execute(click)
        self.app.bridge.busy=False
        self.app.bridge.execute_layer_move.side_effect=RuntimeError('unknown')
        with self.assertRaisesRegex(RuntimeError,'unknown'):await self.manager.execute(click)
        await self.manager.execute(click)
        self.app.bridge.execute_layer_move.assert_awaited_once()
        self.assertFalse(self.desktop.layer_move_active)


class CutMoveFocusTests(unittest.TestCase):
    def setUp(self):
        from backend.desktop import Desktop
        self.enterContext(patch.dict(sys.modules, {'win32api':Mock(GetTickCount=Mock(return_value=1000))}))
        self.desk=Mock(window_lock=threading.RLock(),hwnd=311,menu_epoch=9,target=120,restore_pending=True,
                       menu_tools_active=False,color_editor_active=False,visible=False)
        self.desk.clipboard_workspace.return_value=120
        self.desk._workspace_root.side_effect=lambda h:120 if h==120 else None
        self.desk.gui.GetWindow.return_value=120
        self.fg=311
        self.desk.gui.GetForegroundWindow.side_effect=lambda:self.fg
        self.desk.gui.PostMessage.side_effect=lambda *args:setattr(self,'fg',120)
        self.desk.input_focus.native_epoch=33
        self.desk.input_focus.native_sample.return_value={'workspace':True,'root':120,'focus':128}
        self.desk.input_focus.shortcut_context.return_value={'root':120,'focus':128,'epoch':33,'state':'non-input'}
        self.check=lambda *args:Desktop.layer_move_mark_workspace(self.desk,*args)

    def test_native_handoff_once_and_recheck_without_reactivation(self):
        ticket=self.check()
        self.assertEqual(ticket,(120,311,9,128,33))
        popup,message,target,packet=self.desk.gui.PostMessage.call_args.args
        self.assertEqual((popup,message,target,packet>>32),(311,0x8029,120,9))
        self.assertEqual(self.check(ticket),ticket)
        self.desk.gui.PostMessage.assert_called_once()
        self.assertEqual(self.desk.require_layer_frame.call_count,2)

    def test_refuse_foreign_foreground_wrong_owner_input_and_stale_epoch(self):
        self.fg=700
        with self.assertRaises(RuntimeError):self.check()
        self.fg=311;self.desk.gui.GetWindow.return_value=999
        with self.assertRaises(RuntimeError):self.check()
        self.fg=120;self.desk.input_focus.shortcut_context.return_value['state']='input'
        with self.assertRaises(RuntimeError):self.check()
        with self.assertRaises(RuntimeError):self.check((120,311,8,128,33))
        self.desk.gui.PostMessage.assert_not_called()

    def test_focus_changes_between_inspection_and_mark(self):
        self.fg=120
        with self.assertRaises(RuntimeError):self.check((120,311,9,129,33))
        self.desk.gui.PostMessage.assert_not_called()

    def test_owner_foreground_precedes_keyboard_focus_handoff(self):
        self.desk.input_focus.native_sample.side_effect=[{'foreign_focus':311},{'foreign_focus':311},{'root':120,'focus':128,'workspace':True}]
        with patch('backend.desktop.time.sleep') as pause:
            self.assertEqual(self.check(),(120,311,9,128,33))
        self.assertEqual(pause.call_count,2)
        self.desk.require_layer_frame.assert_called_once()
        self.desk.gui.PostMessage.assert_called_once()

    def test_foreign_focus_or_input_cannot_complete_handoff(self):
        self.fg=120
        for invalid in ({'foreign_focus':412},{'state':'input','root':120,'focus':128},{'blocked':True},{'root':120,'focus':130}):
            self.desk.input_focus.native_sample.side_effect=[{'foreign_focus':311},invalid]
            with self.subTest(invalid=invalid),patch('backend.desktop.time.sleep'),self.assertRaises(RuntimeError):
                self.check()
        self.desk.require_layer_frame.assert_not_called()

    def test_handoff_refuses_changed_input_epoch_or_expiration(self):
        self.fg=120;self.desk.input_focus.native_sample.return_value={'foreign_focus':311}
        with patch('backend.desktop.time.sleep',side_effect=lambda _:setattr(self.desk.input_focus,'native_epoch',34)):
            with self.assertRaises(RuntimeError):self.check()
        self.desk.input_focus.native_epoch=33
        with patch('backend.desktop.time.monotonic',side_effect=[0,.01,.1,1]),patch('backend.desktop.time.sleep'):
            with self.assertRaises(RuntimeError):self.check()
        self.desk.require_layer_frame.assert_not_called()
