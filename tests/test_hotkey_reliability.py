import json
import tempfile
import unittest
from pathlib import Path

from backend import text_plan
from backend.process_integrity import (
    HookEventLog,
    collect_integrity_report,
    compare_integrity,
    integrity_name,
    parent_process_info,
)


class HookReliabilityTests(unittest.TestCase):
    def test_integrity_name_thresholds(self):
        self.assertEqual(integrity_name(0x0000), 'untrusted')
        self.assertEqual(integrity_name(0x1000), 'low')
        self.assertEqual(integrity_name(0x2000), 'medium')
        self.assertEqual(integrity_name(0x2100), 'medium-plus')
        self.assertEqual(integrity_name(0x3000), 'high')
        self.assertEqual(integrity_name(0x4000), 'system')
        self.assertEqual(integrity_name(None), 'unknown')

    def test_compare_integrity_detects_low_hotkey_and_elevated_photoshop(self):
        ok = compare_integrity({'rid': 0x2000, 'level': 'medium'}, [{'rid': 0x2000, 'level': 'medium'}])
        self.assertTrue(ok['ok'])
        self.assertFalse(ok['mismatch'])
        self.assertEqual(ok['message'], '')

        low = compare_integrity({'rid': 0x1000, 'level': 'low'}, [{'rid': 0x2000, 'level': 'medium'}])
        self.assertFalse(low['ok'])
        self.assertTrue(low['mismatch'])
        self.assertFalse(low['elevated_photoshop'])
        self.assertIn('权限低于 Photoshop', low['message'])

        elevated = compare_integrity({'rid': 0x2000, 'level': 'medium'}, [{'rid': 0x3000, 'level': 'high'}])
        self.assertFalse(elevated['ok'])
        self.assertTrue(elevated['mismatch'])
        self.assertTrue(elevated['elevated_photoshop'])
        self.assertIn('管理员', elevated['message'])

        denied = compare_integrity({'rid': 0x2000, 'level': 'medium'}, [{'rid': None, 'level': 'access-denied'}])
        self.assertFalse(denied['ok'])
        self.assertTrue(denied['elevated_photoshop'])

    def test_collect_integrity_report_uses_reader(self):
        levels = {
            10: {'pid': 10, 'rid': 0x2000, 'level': 'medium'},
            20: {'pid': 20, 'rid': 0x1000, 'level': 'low'},
            30: {'pid': 30, 'rid': 0x2000, 'level': 'medium'},
            40: {'pid': 40, 'rid': 0x2000, 'level': 'medium'},
        }
        report = collect_integrity_report(10, 20, 30, (40,), reader=lambda pid: levels[pid])
        self.assertTrue(report['mismatch'])
        self.assertEqual(report['hotkey']['level'], 'low')
        self.assertEqual(report['photoshop'][0]['pid'], 40)
        self.assertIn('backend_parent', report)

    def test_parent_process_info_returns_dict(self):
        info = parent_process_info()
        self.assertIn('pid', info)
        self.assertIn('name', info)

    def test_text_plan_wf5_tidy_operations(self):
        cjk = text_plan.compute('你好World123测试', {'revision': 'r1', 'draft': '你好World123测试', 'operation': 'cjk-space'})
        self.assertEqual(cjk['value'], '你好 World123 测试')

        punct = text_plan.compute('标题：测试（一），完成！', {'revision': 'r1', 'draft': '标题：测试（一），完成！', 'operation': 'punct-half'})
        self.assertEqual(punct['value'], '标题:测试(一),完成!')

        src = '第一行\n第二行\n第一行\n第三行\n第二行'
        dedupe = text_plan.compute(src, {'revision': 'r1', 'draft': src, 'operation': 'dedupe-lines'})
        self.assertEqual(dedupe['value'], '第一行\r第二行\r第三行')

    def test_hook_event_log_persists_and_bounds_ring(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'hook-events.jsonl'
            log = HookEventLog(path, max_events=12)
            for idx in range(25):
                log.append('hook.reconciled', key=20, count=1, duration_ms=idx * 10, reason='idle')
            recent = log.recent(50)
            self.assertEqual(len(recent), 12)
            self.assertEqual(recent[0]['duration_ms'], 130)
            self.assertEqual(recent[-1]['duration_ms'], 240)
            # Reload from disk preserves latest events.
            reloaded = HookEventLog(path, max_events=12)
            self.assertEqual(len(reloaded.recent(50)), 12)
            self.assertEqual(reloaded.recent(1)[0]['duration_ms'], 240)
            lines = path.read_text(encoding='utf-8').splitlines()
            self.assertTrue(all(json.loads(line)['type'] == 'hook.reconciled' for line in lines))


if __name__ == '__main__':
    unittest.main()
