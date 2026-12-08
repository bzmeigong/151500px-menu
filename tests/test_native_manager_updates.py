"""Cross-check management update and language controls against service fields and actions."""

from pathlib import Path
import re
import unittest

from backend.language import LANGUAGES


PANEL=(Path(__file__).resolve().parents[1]/'native'/'ManagerPanel.h').read_text('utf-8')
UPDATES=PANEL.split('    void updates(){',1)[1].split('    void diagnostics(){',1)[0]


class NativeManagerUpdateContractTests(unittest.TestCase):
    def test_downloaded_version_is_distinct_from_available_and_last_checked_release(self):
        self.assertIn('const auto available=s({"application_update","available_version"})',UPDATES)
        self.assertIn('const auto release=s({"application_update","release","version"})',UPDATES)
        self.assertIn('const auto stagedVersion=s({"application_update","staged","version"})',UPDATES)
        self.assertRegex(UPDATES,r'if\(!available.empty\(\)\)fieldLine\([^\n]+,available\);')
        self.assertRegex(UPDATES,r'else if\(!release.empty\(\)\)fieldLine\([^\n]+,release\);')
        self.assertRegex(UPDATES,r'if\(staged\)fieldLine\([^\n]+,stagedVersion,MenuTextRole::Control\);')

    def test_release_notes_stay_with_their_version_and_render_as_text(self):
        self.assertIn('value({"application_update","release","notes"})',UPDATES)
        self.assertIn('release.empty() || !notes.is_string()',UPDATES)
        self.assertIn('releaseNotesVersion=expanded?std::string{}:release;',UPDATES)
        self.assertIn('if(releaseNotesVersion==release)line(notes.get_ref<const std::string&>(),MenuTextRole::Secondary);',
                      UPDATES)
        self.assertNotIn('SetClipboardText',UPDATES)
        self.assertIn('ImGui::TextUnformatted(value.c_str())',PANEL)

    def test_install_keeps_all_original_guards_and_requires_a_staged_version(self):
        self.assertIn('value({"application_update","staged","version"}).is_string() && !stagedVersion.empty()',UPDATES)
        predicate=UPDATES.split('"application.update.install",',1)[1].split(';',1)[0]
        for check in ('!updating','supported','staged','draft.empty()','idle()',
                      '!flag({"menu","visible"})','!flag({"photoshop","uxp_recovery","active"})'):
            with self.subTest(check=check):
                self.assertIn(check,predicate)
        self.assertEqual(UPDATES.count('"application.update.install"'),1)

    def test_native_language_toggle_submits_and_reads_exact_service_locale_ids(self):
        change=re.search(r'"language.set",draft\.empty\(\),\{\{"language",isEnglish\?"([^"]+)":"([^"]+)"\}\}',
                         PANEL)
        self.assertIsNotNone(change)
        self.assertEqual(change.groups(),LANGUAGES)
        self.assertIn('if(draft.empty())isEnglish=value({"language"})=="en";',PANEL)
        self.assertNotIn('"en-US"',PANEL)

    def test_overview_preserves_busy_guard_and_grants_focus_only_for_start_action(self):
        guard=PANEL.split('    bool canOpenOrStartPhotoshop()const{',1)[1].split('    }',1)[0]
        self.assertIn('!flag({"photoshop","busy"})',guard)
        self.assertIn('flag({"photoshop","connected"}) && value({"photoshop_start","phase"})=="unknown"',guard)
        self.assertIn('GetForegroundWindow()==owner)\n            AllowSetForegroundWindow(backendPid);',PANEL)
        self.assertIn('"photoshop.start",canOpenOrStartPhotoshop()',PANEL)

    def test_overview_does_not_echo_persistent_success_from_an_older_session(self):
        startup=PANEL.split('    std::string startupMessage()const{',1)[1].split('    }',1)[0]
        self.assertIn('phase=="ready" || phase=="already-running")return {};',startup)
        self.assertIn('phase=="started" && (!flag({"photoshop","connected"}) || flag({"photoshop","uxp_ready"}))',startup)
        self.assertIn('return s({"photoshop_start","message"});',startup)
        self.assertIn('notice==s({"photoshop_start","message"})',PANEL)

    def test_update_uses_backend_status_even_when_the_release_is_older(self):
        self.assertIn('s({"application_update","current"})',UPDATES)
        self.assertIn('message.empty()?t(updateStatus(phase))',UPDATES)
        self.assertIn('当前版本高于最新正式版',UPDATES)
        self.assertIn('if(error!=message)line(error,MenuTextRole::Secondary);',UPDATES)
