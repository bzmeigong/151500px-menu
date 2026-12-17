import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

from tools.tool_stress import exercise, verify_report


class ToolStressTests(unittest.TestCase):
    def test_late_recovery_never_overwrites_first_miss(self):
        owner = 123
        keys = Mock(FOREGROUND_TARGET=(10, owner))
        keys.foreground_pid.return_value = owner
        keys.key_events.side_effect = lambda key: (key+' down', key+' up')
        tools = dict(B='paintbrushTool', A='pathComponentSelectTool',
                     V='moveTool', T='typeCreateOrEditTool')
        outputs = [tools['B'], tools['A'], tools['T']]
        state = ['B']

        def send(items):
            for event in items:
                if event.endswith(' down'):
                    state[0] = event[0]

        keys._send_inputs.side_effect = send
        keys.send.side_effect = lambda key: send([key+' down'])
        with tempfile.TemporaryDirectory() as folder, patch('tools.tool_stress.time.sleep'), \
                contextlib.redirect_stdout(io.StringIO()):
            log = Path(folder)/'first.jsonl'
            failures = exercise(keys, Mock(), lambda: outputs.pop(0) if outputs else tools[state[0]],
                                log, rounds=2)
            self.assertEqual(len(failures), 1)
            self.assertEqual(failures[0]['pair'], 'AT')
            self.assertEqual(failures[0]['first'], tools['A'])
            self.assertEqual(failures[0]['settled'], tools['T'])
            with self.assertRaisesRegex(ValueError, 'line 1'):
                verify_report(log, 2)
            with self.assertRaises(FileExistsError):
                exercise(keys, Mock(), Mock(), log)
            good = Path(folder)/'second.jsonl'
            exercise(keys, Mock(), lambda: tools[state[0]], good, rounds=2)
            self.assertEqual(verify_report(good, 2), 36)
            with self.assertRaisesRegex(ValueError, 'incomplete'):
                verify_report(good, 3)
            self.assertFalse(json.loads(log.read_text().splitlines()[0])['ok'])
