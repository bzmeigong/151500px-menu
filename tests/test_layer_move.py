import asyncio
import copy
import json
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock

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
