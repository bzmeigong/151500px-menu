"""Check the native diagnosis controls and the inherited service actions."""

import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest

from backend.diagnostics import Diagnostics, uxp_findings
from backend.manager_protocol import ManagerProtocol


PANEL = (Path(__file__).resolve().parents[1] / 'native/ManagerPanel.h').read_text(encoding='utf-8')
VIEW = PANEL.split('    void diagnostics(){', 1)[1].split('    void stability(){', 1)[0]


class NativeManagerDiagnosticsContractTests(unittest.TestCase):
    def test_reads_only_the_current_job_and_effective_shortcut(self):
        for field in ('phase', 'stage', 'scope', 'samples_done', 'samples_total', 'components', 'findings'):
            self.assertIn(f'{{"diagnostics","{field}"}}', VIEW)
        self.assertIn('::shortcut(s({"settings","shortcuts","toggle"}))', VIEW)
        self.assertIn('trigger+"  /  F"', VIEW)
        self.assertIn('if(action=="diagnostics.start" && data.is_object())', PANEL)
        self.assertIn('state["diagnostics"]=data;', PANEL)
        self.assertIn('diagnosticClock.observe(value({"diagnostics","phase"})=="collecting"', PANEL)
        self.assertIn('{"diagnostics","remaining_ms"}', PANEL)
        self.assertIn('seconds!=lastDiagnosticSeconds', PANEL)

    def test_start_and_both_exports_respect_their_own_phase(self):
        self.assertIn('mayStart=!collecting && !flag({"stability","active"})', VIEW)
        self.assertIn('ImGui::BeginDisabled(!mayStart || !canAct())', VIEW)
        self.assertIn('"diagnostics.start",mayStart,', VIEW)
        self.assertIn('"diagnostics.export",flag({"diagnostics","ready"})', VIEW)
        self.assertIn('"version.health.export",flag({"version_health","ready"})', VIEW)
        self.assertIn('if(!button(label,enabled && canAct()))return;', PANEL)
        self.assertIn('flag({"version_health","attention"}) && !flag({"version_health","acknowledged"})', VIEW)

    def test_every_known_uxp_finding_has_a_bilingual_readable_label(self):
        # An unconfirmed load uses the explicit default, including future codes.
        sources = [{'backend': {'ready': True}}, {},
                   *({'backend': {'registration': {'state': state}}, 'plugin_exists': True}
                     for state in ('missing', 'disabled', 'invalid', 'outdated')),
                   {'plugin_exists': True},
                   {'plugin_exists': True, 'logs': [{'matches_running_host': True, 'after_host_start': True}]}]
        labels = PANEL.split('    static Label diagnosticFinding(', 1)[1].split('    void diagnostics()', 1)[0]
        for source in sources:
            self.assertIn(f'"{uxp_findings(source)[0]}"', labels)
        self.assertIn('The loading cause remains unconfirmed'.lower(), labels.lower())


class NativeManagerDiagnosticsProtocolTests(unittest.IsolatedAsyncioTestCase):
    async def test_existing_manager_actions_start_once_and_export_only_completed_report(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            diagnostics = Diagnostics(root, root / 'unused.ps1', 15151)
            diagnostics.runtime_provider = lambda: {}

            async def dispatch(action, args):
                if action == 'diagnostics.start':
                    return diagnostics.start(args['scope'])
                if action == 'status':
                    return {'diagnostics': diagnostics.snapshot()}
                if action == 'diagnostics.export':
                    return diagnostics.export()
                raise AssertionError(action)

            protocol = ManagerProtocol(SimpleNamespace(dispatch=dispatch))
            path = root / 'report.json'
            export = {'report': 'diagnostics.export', 'path': str(path)}

            with self.assertRaises(RuntimeError):
                await protocol.request('report.export', export)
            self.assertFalse(path.exists())
            startup = await protocol.request('diagnostics.start', {'scope': 'runtime'})
            self.assertEqual(startup['phase'], 'collecting')
            self.assertFalse(startup['ready'])
            with self.assertRaises(RuntimeError):
                await protocol.request('diagnostics.start', {'scope': 'runtime'})

            await diagnostics.task
            current = (await protocol.request('status', {}))['diagnostics']
            self.assertTrue(current['ready'])
            self.assertEqual(current['components'], {'runtime': 'completed'})
            await protocol.request('report.export', export)
            self.assertEqual(json.loads(path.read_text(encoding='utf-8')), diagnostics.export())
