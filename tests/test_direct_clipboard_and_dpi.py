import copy
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import AsyncMock, Mock

from backend.desktop import Desktop
from backend.main import Application
from backend.settings import DEFAULTS, Settings, chord, validate
from backend.text_tools import TextTools
from backend.uxp_bridge import DIRECT_CLIPBOARD_VERSION, UxpBridge


TARGET = {'session': 'sess-1', 'document_id': 10, 'active_layer_id': 20, 'layer_ids': [20]}


class DirectClipboardAndDpiTests(unittest.IsolatedAsyncioTestCase):
    def test_default_shortcuts_and_legacy_migration(self):
        self.assertEqual(DEFAULTS['shortcuts']['toggle'], 'tab')
        self.assertEqual(chord(DEFAULTS['shortcuts']['toggle']), (9,))
        self.assertEqual(DEFAULTS['shortcuts']['copyShapeFill'], 'capslock+d')
        self.assertEqual(DEFAULTS['shortcuts']['copyStyle'], 'capslock+c')
        self.assertEqual(DEFAULTS['shortcuts']['pasteStyle'], 'capslock+v')
        self.assertEqual(DEFAULTS['shortcuts']['cutMove'], 'capslock+x')
        self.assertTrue(DEFAULTS['shortcut_corner_tip'])

        # Old settings without copyShapeFill or shortcut_corner_tip migrate cleanly.
        legacy = copy.deepcopy(DEFAULTS)
        del legacy['shortcut_corner_tip']
        del legacy['shortcuts']['copyShapeFill']
        legacy['shortcuts']['toggle'] = 'capslock'
        migrated = validate(legacy)
        self.assertTrue(migrated['shortcut_corner_tip'])
        self.assertEqual(migrated['shortcuts']['copyShapeFill'], 'capslock+d')
        self.assertEqual(migrated['shortcuts']['toggle'], 'capslock')

        # Existing custom capslock+d assignment wins over stock copyShapeFill.
        conflict = copy.deepcopy(DEFAULTS)
        del conflict['shortcuts']['copyShapeFill']
        conflict['shortcuts']['color'] = 'capslock+d'
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / 'settings.json'
            path.write_text(__import__('json').dumps(conflict), encoding='utf-8')
            loaded = Settings(path).get()
            self.assertEqual(loaded['shortcuts']['color'], 'capslock+d')
            self.assertEqual(loaded['shortcuts']['copyShapeFill'], '')

    async def test_direct_copy_routes_single_roundtrip_and_updates_tip_mode(self):
        desktop = Desktop('http://127.0.0.1:15151', lambda *_: None, copy.deepcopy(DEFAULTS))
        desktop.hwnd = 0
        desktop.clipboard_workspace = Mock(return_value=100)
        desktop.clipboard_feedback = Mock()
        desktop.hide_if_epoch = Mock()

        bridge = Mock(spec=UxpBridge)
        bridge.busy = False
        bridge.layer_context = {}
        bridge.clipboard_protocol.return_value = (DIRECT_CLIPBOARD_VERSION, 'sess-1')

        app = SimpleNamespace(
            desktop=desktop,
            bridge=bridge,
            panel_lock=__import__('asyncio').Lock(),
            operation_lock=__import__('asyncio').Lock(),
            require_uxp_enabled=Mock(),
            dispatch=AsyncMock(),
        )

        for action_name, expected_cmd, expected_mode in (
            ('copyShapeFill', 'shape.copyFill', '填充'),
            ('copyStyle', 'copyStyle', '样式'),
            ('copyFillStyle', 'shape.copyFillStyle', '填充+样式'),
        ):
            bridge.copy_clipboard.reset_mock()
            bridge.copy_clipboard.return_value = {
                'executed': True, 'verified': True, 'command': expected_cmd, 'count': 1, 'target': TARGET,
            }
            await Application.clipboard_action(app, action_name, {})
            call_args = bridge.copy_clipboard.call_args
            self.assertEqual(call_args.args[0], 'sess-1')
            self.assertEqual(call_args.args[1], {'direct': expected_cmd})
            self.assertEqual(call_args.kwargs['action_name'], action_name)
            self.assertEqual(desktop.clipboard_mode, expected_mode)
            self.assertIn(f'V 粘贴[{expected_mode}]', desktop._shortcut_tip_text())

    async def test_text_read_emits_doc_px_per_pt_with_resolution_and_uniform_transform(self):
        for resolution, transform, expected_px_per_pt, expected_box_em in (
            (72, None, 1.0, 20.0),
            (150, None, 150 / 72.0, 20.0 * 150 / 72.0),
            (300, {'xx': 2.0, 'yy': 2.0, 'xy': 0.0, 'yx': 0.0}, (300 / 72.0) * 2.0, 20.0 * (300 / 72.0) * 2.0),
        ):
            raw = {
                'textStyleRange': [
                    {'from': 0, 'to': 2, 'textStyle': {}},
                    {'from': 2, 'to': 4, 'textStyle': {'size': {'_unit': 'pointsUnit', '_value': 20}}},
                ],
                'paragraphStyleRange': [{'from': 0, 'to': 4, 'paragraphStyle': {}}],
                **({'transform': transform} if transform else {}),
            }
            snapshot = {
                'text': 'abcd', 'name': 'body', 'revision': 'r1',
                'typography_supported': True, 'resolution': resolution,
                'box_size': [400, 200], 'style_source': raw, 'target': TARGET,
            }
            bridge = SimpleNamespace(transport=SimpleNamespace(call=Mock(return_value={'session': 'sess-1', 'text': snapshot})))
            tools = TextTools(SimpleNamespace(bridge=bridge))
            tools.available = Mock()
            received = await tools.read({})
            self.assertAlmostEqual(received['doc_px_per_pt'], expected_px_per_pt, places=5)
            self.assertAlmostEqual(received['box_font_pixels'], expected_box_em, places=4)

    async def test_text_read_emits_auto_leading_ratio_from_paragraph_style(self):
        for para_style, expected in (
            ({'autoLeadingPercentage': 1.75}, 1.75),
            ({'baseParentStyle': {'autoLeadingPercentage': 150}}, 1.5),
            ({}, None),
        ):
            raw = {
                'textStyleRange': [{'from': 0, 'to': 4, 'textStyle': {'size': {'_unit': 'pointsUnit', '_value': 20}}}],
                'paragraphStyleRange': [{'from': 0, 'to': 4, 'paragraphStyle': para_style}],
            }
            snapshot = {
                'text': 'abcd', 'name': 'body', 'revision': 'r1',
                'typography_supported': True, 'resolution': 72,
                'box_size': [400, 200], 'style_source': raw, 'target': TARGET,
            }
            bridge = SimpleNamespace(transport=SimpleNamespace(call=Mock(return_value={'session': 'sess-1', 'text': snapshot})))
            tools = TextTools(SimpleNamespace(bridge=bridge))
            tools.available = Mock()
            received = await tools.read({})
            if expected is None:
                self.assertNotIn('auto_leading_ratio', received)
            else:
                self.assertAlmostEqual(received['auto_leading_ratio'], expected, places=5)

    async def test_rename_layer_default_and_shortcut_export_import(self):
        import json
        from backend.manager_protocol import ManagerProtocol, SHORTCUTS
        self.assertEqual(DEFAULTS['shortcuts']['renameLayer'], 'f2')
        self.assertIn('renameLayer', SHORTCUTS)
        with TemporaryDirectory() as folder:
            cfg = Path(folder) / 'settings.json'
            legacy = copy.deepcopy(DEFAULTS)
            del legacy['shortcuts']['renameLayer']
            cfg.write_text(json.dumps(legacy), 'utf-8')
            prefs = Settings(cfg)
            self.assertEqual(prefs.get()['shortcuts']['renameLayer'], 'f2')

            saved = []
            async def fake_dispatch(action, args):
                if action == 'settings.save':
                    res = prefs.save(args['settings'])
                    saved.append(res)
                    return {'settings': res}
                raise AssertionError(action)

            app = SimpleNamespace(preferences=prefs, dispatch=fake_dispatch, closing=False, updating=False)
            proto = ManagerProtocol(app)
            export_path = Path(folder) / 'my-shortcuts.json'
            out = await proto.request('settings.shortcuts.export', {'path': str(export_path)})
            self.assertIn('导出', out['message'])
            exported = json.loads(export_path.read_text('utf-8'))
            self.assertEqual(exported['format'], '151500px-menu-shortcuts')
            self.assertEqual(exported['shortcuts']['renameLayer'], 'f2')

            # Modify exported file and import it back
            exported['shortcuts']['renameLayer'] = 'f3'
            export_path.write_text(json.dumps(exported), 'utf-8')
            imp = await proto.request('settings.shortcuts.import', {'path': str(export_path)})
            self.assertIn('导入', imp['message'])
            self.assertEqual(prefs.get()['shortcuts']['renameLayer'], 'f3')
            self.assertEqual(len(saved), 1)

            # Reject invalid/empty JSON
            bad_path = Path(folder) / 'bad.json'
            bad_path.write_text('{"unknown": "f2"}', 'utf-8')
            with self.assertRaises(ValueError):
                await proto.request('settings.shortcuts.import', {'path': str(bad_path)})

    def test_rename_layer_wired_in_hotkey_host_and_auto_leading_used_in_raster(self):
        hotkey_src = Path('native/HotkeyHost.cpp').read_text('utf-8')
        self.assertIn('RenameLayer', hotkey_src)
        self.assertIn('"renameLayer"', hotkey_src)
        self.assertIn('a==RenameLayer', hotkey_src)
        raster_src = Path('native/FontSampleRaster.h').read_text('utf-8')
        self.assertIn('paragraph.autoLeadingRatio', raster_src)
        self.assertIn('em*ratio', raster_src)
        bridge_src = Path('backend/uxp_bridge.py').read_text('utf-8')
        self.assertIn("payload.get('command')=='renameLayer'", bridge_src)


if __name__ == '__main__':
    unittest.main()
