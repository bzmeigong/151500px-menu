import tempfile
import threading
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import ANY, Mock

from backend.input_method import InputMethod, type_tool


class CanvasControlTests(unittest.TestCase):
    def make(self):
        temp=tempfile.TemporaryDirectory();self.addCleanup(temp.cleanup)
        desktop=SimpleNamespace(runtime=Path(temp.name),visible=False,settings={'enabled':True},
                                stop=threading.Event(),input_language_busy=lambda:False)
        controller=InputMethod(desktop)
        controller.focus_policy=True;controller.policy_window=20
        controller.ime=SimpleNamespace(set_canvas_tool=Mock(return_value=1),
                                       canvas_correct=Mock(return_value=1),
                                       command=Mock(return_value=1),
                                       canvas_diagnostics=Mock(return_value={'available':True}))
        return controller

    def test_type_tool_names_cover_horizontal_vertical_and_mask(self):
        for name in ('typeCreateOrEditTool','typeVerticalCreateOrEditTool','typeCreateMaskTool','typeVerticalCreateMaskTool','typeMaskTool','typeVerticalMaskTool'):
            self.assertTrue(type_tool(name),name)
        for name in ('moveTool','typewriterTool','typeToolExtra','TypeTool',''):
            self.assertFalse(type_tool(name),name)

    def test_type_tool_push_only_on_change_and_retries_after_failure(self):
        controller=self.make()
        controller.push_type_tool({'classID':'typeCreateOrEditTool','created_at_ms':11})
        controller.push_type_tool({'classID':'typeCreateOrEditTool','created_at_ms':11})
        controller.ime.set_canvas_tool.assert_called_once_with(20,True,11)
        controller.ime.set_canvas_tool.side_effect=RuntimeError('busy')
        controller.push_type_tool({'classID':'moveTool','created_at_ms':12})
        self.assertTrue(controller.canvas_tool[0])  # failed push is not recorded
        controller.ime.set_canvas_tool.side_effect=None
        controller.push_type_tool({'classID':'moveTool','created_at_ms':12})
        self.assertEqual(controller.ime.set_canvas_tool.call_args_list[-1].args,(20,False,12))
        self.assertFalse(controller.canvas_tool[0])
        controller.push_type_tool({'classID':'typeMaskTool','created_at_ms':13})
        self.assertTrue(controller.canvas_tool[0])

    def test_modal_events_are_ordered_and_timestamped(self):
        controller=self.make()
        controller.canvas_event({'session':'s','sequence':2,'state':'enter','created_at_ms':111}, {})
        controller.ime.canvas_correct.assert_called_once_with(20,True,111)
        controller.canvas_event({'session':'s','sequence':2,'state':'enter','created_at_ms':111}, {})
        self.assertEqual(controller.ime.canvas_correct.call_count,1)
        controller.canvas_event({'session':'s','sequence':3,'state':'exit','created_at_ms':222}, {})
        self.assertEqual(controller.ime.canvas_correct.call_args_list[-1].args,(20,False,222))
        controller.canvas_event({'session':'s','sequence':2,'state':'enter','created_at_ms':333}, {})
        self.assertEqual(controller.ime.canvas_correct.call_count,2)
        self.assertFalse(controller.canvas_modal_state)

    def test_new_nonmodal_snapshot_after_800ms_rolls_back_once(self):
        controller=self.make();controller.modal_events_seen=1
        controller.canvas_state=True;controller.canvas_modal_seen=False
        controller.canvas_entry_at=time.monotonic()-1;controller.canvas_entry_tool_seq=0
        controller.canvas_entry_wall_ms=2
        sample={'canvas_text_editing':True,'canvas_entry_pending':True,
                'type_tool_active':True,'type_tool_known':True}
        state={'classID':'typeCreateOrEditTool','isModal':False,'sequence':1,'created_at_ms':3}
        controller.canvas_tick(sample,state)
        controller.ime.canvas_correct.assert_called_once_with(20,False,ANY)
        self.assertEqual(controller.canvas_timeouts,1)
        self.assertIsNone(controller.canvas_entry_at)
        controller.canvas_tick(sample,state)
        self.assertEqual(controller.ime.canvas_correct.call_count,1)

    def test_newer_modal_tool_state_prevents_the_timeout(self):
        controller=self.make();controller.modal_events_seen=1
        controller.canvas_state=True;controller.canvas_modal_seen=False
        controller.canvas_entry_at=time.monotonic()-1;controller.canvas_entry_tool_seq=3
        sample={'canvas_text_editing':True,'canvas_entry_pending':True,
                'type_tool_active':True,'type_tool_known':True}
        state={'classID':'typeCreateOrEditTool','isModal':True,'sequence':4,'created_at_ms':2}
        controller.canvas_tick(sample,state)
        controller.ime.canvas_correct.assert_not_called()
        self.assertTrue(controller.canvas_modal_seen)

    def test_missed_entry_restores_a_modal_type_edit_once(self):
        controller=self.make();controller.canvas_modal_state=True
        sample={'canvas_text_editing':False,'canvas_entry_pending':False,
                'type_tool_active':True,'type_tool_known':True}
        state={'classID':'typeCreateOrEditTool','isModal':True,'sequence':5,'created_at_ms':555}
        controller.canvas_tick(sample,state)
        controller.ime.canvas_correct.assert_called_once_with(20,True,555)
        controller.canvas_tick(sample,state)
        self.assertEqual(controller.ime.canvas_correct.call_count,1)

    def test_switch_to_non_text_tool_repairs_a_missing_modal_exit(self):
        controller=self.make();controller.canvas_modal_state=True;controller.canvas_modal_seen=True
        controller.canvas_state=True;controller.canvas_entry_at=time.monotonic()-1
        controller.canvas_entry_wall_ms=15;controller.canvas_modal_stamp=20;controller.canvas_entry_tool_seq=3
        sample={'canvas_text_editing':True,'canvas_entry_pending':False,'canvas_composition':True}
        state={'classID':'moveTool','isModal':False,'sequence':4,'created_at_ms':21}
        controller.canvas_tick(sample,state)
        sample['canvas_composition']=False
        controller.canvas_tick(sample,{**state,'created_at_ms':19})
        controller.ime.canvas_correct.assert_not_called()
        controller.canvas_tick(sample,state)
        controller.ime.canvas_correct.assert_called_once_with(20,False,21)
        self.assertFalse(controller.canvas_modal_state)

    def test_mouse_commit_in_same_tool_and_modal_snapshot_without_event(self):
        controller=self.make()
        tool={'classID':'typeVerticalMaskTool','sequence':4,'created_at_ms':200,'isModal':True}
        controller.canvas_tick({'canvas_text_editing':False},tool)
        controller.ime.canvas_correct.assert_called_once_with(20,True,200)
        sample={'canvas_text_editing':True,'canvas_entry_wall_ms':150}
        controller.canvas_tick(sample,tool)
        controller.canvas_tick(sample,{**tool,'sequence':5,'created_at_ms':300,'isModal':False})
        self.assertEqual(controller.ime.canvas_correct.call_args_list[-1].args,(20,False,300))

    def test_stale_tool_modal_after_exit_does_not_reopen_the_canvas(self):
        controller=self.make();controller.canvas_modal_state=False;controller.canvas_modal_stamp=901
        sample={'canvas_text_editing':False,'canvas_entry_pending':False,
                'type_tool_active':True,'type_tool_known':True}
        state={'classID':'typeCreateOrEditTool','isModal':True,'sequence':9,'created_at_ms':900}
        controller.canvas_tick(sample,state)
        controller.ime.canvas_correct.assert_not_called()

    def test_missing_events_and_unchanged_state_cannot_disable_an_edit(self):
        controller=self.make();controller.modal_events_seen=1
        controller.canvas_state=True;controller.canvas_modal_seen=False
        controller.canvas_entry_at=time.monotonic()-1
        sample={'canvas_text_editing':True,'canvas_entry_pending':True,
                'type_tool_active':True,'type_tool_known':True}
        controller.canvas_tick(sample,{'classID':'moveTool','isModal':False,'sequence':0,'created_at_ms':1})
        controller.canvas_tick(sample,None)
        controller.canvas_entry_wall_ms=2
        controller.canvas_tick(sample,{'classID':'moveTool','isModal':False,'sequence':1,'created_at_ms':1})
        controller.ime.canvas_correct.assert_not_called()

    def test_first_poll_after_fast_switch_uses_native_entry_timestamp(self):
        controller=self.make()
        sample={'canvas_text_editing':True,'canvas_entry_wall_ms':100}
        move={'sequence':7,'classID':'moveTool','created_at_ms':110,'isModal':False}
        controller.canvas_tick(sample,move)
        controller.ime.canvas_correct.assert_called_once_with(20,False,110)

    def test_pending_click_needs_fresh_modal_proof_for_all_text_tools(self):
        tools=('typeCreateOrEditTool','typeVerticalCreateOrEditTool','typeCreateMaskTool','typeVerticalCreateMaskTool','typeMaskTool','typeVerticalMaskTool')
        for tool in tools:
            with self.subTest(tool=tool):
                controller=self.make()
                sample={'canvas_text_editing':False,'canvas_entry_pending':True,'canvas_entry_wall_ms':100}
                old={'sequence':1,'classID':tool,'isModal':True,'created_at_ms':99}
                controller.canvas_tick(sample,old)
                controller.ime.canvas_correct.assert_not_called()
                self.assertFalse(controller.report['canvas_text_editing'])
                self.assertTrue(controller.report['canvas_entry_pending'])
                current={**old,'sequence':2,'created_at_ms':101}
                controller.canvas_tick(sample,current)
                controller.canvas_tick(sample,current)
                controller.ime.canvas_correct.assert_called_once_with(20,True,101)
                controller.ime.canvas_correct.reset_mock()
                controller.canvas_tick({**sample,'canvas_entry_wall_ms':200},current)
                self.assertFalse(controller.canvas_modal_seen)
                controller.ime.canvas_correct.assert_not_called()

    def test_plugin_session_restart_accepts_a_new_sequence(self):
        controller=self.make()
        controller.canvas_event({'session':'old','sequence':20,'state':'exit','created_at_ms':111}, {})
        controller.canvas_event({'session':'new','sequence':1,'state':'enter','created_at_ms':222}, {})
        self.assertEqual(controller.ime.canvas_correct.call_args_list[-1].args,(20,True,222))
        self.assertTrue(controller.canvas_modal_state)

    def test_failed_or_deferred_modal_exit_retries_until_native_clears(self):
        controller=self.make()
        controller.canvas_state=True;controller.canvas_modal_seen=True;controller.canvas_modal_state=True
        controller.canvas_entry_at=time.monotonic()-1;controller.canvas_entry_wall_ms=100;controller.canvas_entry_tool_seq=1
        sample={'canvas_text_editing':True,'canvas_entry_pending':False,'canvas_entry_wall_ms':100,'canvas_composition':False}
        # Timeout during modal exit (e.g. PS busy committing text layer) must NOT clear retry eligibility.
        controller.ime.canvas_correct.side_effect=RuntimeError('画布文字校正未确认')
        controller.canvas_event({'session':'s','sequence':2,'state':'exit','created_at_ms':150}, sample)
        self.assertTrue(controller.canvas_exit_retry_needed)
        # First retry returns still-editing (bit 32 set, e.g. compositionBusy): stay armed for retry.
        controller.canvas_exit_retry_after=0.0
        controller.ime.canvas_correct.side_effect=None
        controller.ime.canvas_correct.return_value=1|(1<<32)
        move={'classID':'moveTool','isModal':False,'sequence':2,'created_at_ms':160}
        controller.canvas_tick(sample,move)
        self.assertTrue(controller.canvas_exit_retry_needed)
        self.assertEqual(controller.canvas_timeouts,0)
        # Once native clears (bit 32 == 0), canvas_tick completes recovery cleanly.
        controller.canvas_exit_retry_after=0.0
        controller.ime.canvas_correct.return_value=1
        controller.canvas_tick(sample,move)
        self.assertFalse(controller.canvas_exit_retry_needed)
        self.assertEqual(controller.canvas_timeouts,1)
        self.assertIsNone(controller.canvas_entry_at)

    def test_diagnostics_merge_native_trace_and_counts(self):
        controller=self.make()
        controller.ime.command.return_value=0x1_00000001
        controller.ime.canvas_diagnostics.return_value={'available':True,'entry_trigger':1,'policy_trace':[{'action':1}]}
        row=controller.canvas_diagnostics()
        self.assertTrue(row['available']);self.assertEqual(row['entry_trigger'],1)
        self.assertEqual(row['modal_events'],0);self.assertEqual(row['timeouts'],0)
        controller.ime.command.side_effect=RuntimeError('gone')
        self.assertEqual(controller.canvas_diagnostics()['available'],False)


if __name__=='__main__':
    unittest.main()
