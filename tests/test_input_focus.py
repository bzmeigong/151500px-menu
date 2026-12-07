import ctypes
import inspect
import threading
import time
import unittest
from types import SimpleNamespace
from unittest.mock import Mock,patch
from backend.input_focus import InputFocus
from tests import test_input_language as fixtures


class InputFocusTests(unittest.TestCase):
    def test_recent_authenticated_tool_state_precedes_pending_request(self):
        desktop=SimpleNamespace(input_tool_state=Mock(),input_language_tool=Mock())
        guard=InputFocus(desktop)
        recent={'classID':'typeCreateOrEditTool','isModal':True,'created_at_ms':time.time()*1000}
        desktop.input_tool_state.return_value=recent
        self.assertEqual(guard.read_tool([1]),recent)
        desktop.input_language_tool.assert_not_called()
        recent['created_at_ms']-=3000
        guard.read_tool([1])
        desktop.input_language_tool.assert_called_once_with(identity=[1])

    def start(self):
        self.desktop=SimpleNamespace(stop=threading.Event(),visible=False,
            input_language_tool=Mock(return_value={'classID':'moveTool','isModal':False}),
            input_language_busy=lambda:False,_is_menu_window=lambda _:self.menu,
            _is_photoshop=lambda _:not self.foreign,input_language=Mock())
        self.menu=False;self.foreign=False;self.kind=50033
        self.guard=InputFocus(self.desktop)
        self.guard.sample=lambda:{'root':10,'identity':[10,20,'created',30],'focus':11,'layout':1,
            'state':'unknown','workspace':True,'pid':20,'class':'PSViewC',
            'accessibility':fixtures.FocusAccessibilityTests().row(self.kind,**{'30002':20,'30020':11})}
        self.guard.native_sample=lambda:self.guard.sample()
        user=Mock();user.GetAsyncKeyState.return_value=0;user.GetTickCount64.side_effect=lambda:int(time.monotonic()*1000)
        self.dll=Mock(return_value=user)
        for p in (patch('backend.input_focus.ctypes.WinDLL',self.dll),
                  patch('backend.input_focus.FocusAccessibility',return_value=object()),
                  patch('win32gui.GetForegroundWindow',return_value=10)):
            p.start();self.addCleanup(p.stop)
        self.guard.thread.start()
        def stop():
            self.desktop.stop.set();self.guard.wake.set();self.guard.thread.join(2)
            self.assertFalse(self.guard.thread.is_alive())
        self.addCleanup(stop)

    def wait(self,test):
        end=time.monotonic()+2
        while not test():self.assertLess(time.monotonic(),end,self.guard.report);time.sleep(.005)

    def test_guard_does_not_depend_on_ime_or_expire_during_tool_keys(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        first=self.guard.shortcut_context()
        self.desktop.input_language.report={'pending':True,'state':'request-not-confirmed'}
        for _ in range(1000):self.assertEqual(self.guard.shortcut_context(),first)
        time.sleep(.12);self.assertEqual(self.guard.shortcut_context(),first)
        self.assertEqual(self.desktop.input_language_tool.call_count,1)
        self.assertIn('kernel32',[call.args[0] for call in self.dll.call_args_list])
        self.assertNotIn('input_method',inspect.getsource(__import__('backend.input_focus',fromlist=['x'])))

    def test_text_and_hard_intent_protect_immediately_and_return_can_be_reobserved(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.guard.protect();self.assertEqual(self.guard.shortcut_context()['state'],'unknown')
        self.desktop.input_language_tool.return_value={'classID':'typeCreateOrEditTool','isModal':True}
        self.guard.refresh();self.wait(lambda:self.guard.shortcut_context()['state']=='input')
        self.desktop.input_language_tool.return_value={'classID':'typeCreateOrEditTool','isModal':False}
        self.guard.edit_end();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.kind=50004;self.guard.wake.set();self.wait(lambda:self.guard.shortcut_context()['state']=='input')
        self.kind=50033;self.guard.wake.set();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')

    def test_own_menu_and_same_focus_notification_preserve_guard_but_foreign_clears_it(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        first=self.guard.shortcut_context();self.menu=True;self.desktop.visible=True
        self.guard.focus_changed(11);time.sleep(.08);self.assertEqual(self.guard.shortcut_context(),first)
        self.menu=False;self.desktop.visible=False;self.guard.focus_changed(11)
        self.wait(lambda:self.desktop.input_language_tool.call_count>=2)
        self.assertEqual(self.guard.shortcut_context(),first)
        self.foreign=True;self.guard.focus_changed(99)
        self.assertEqual(self.guard.shortcut_context()['state'],'unknown')

    def test_late_read_cannot_overwrite_an_edit_intent(self):
        guard=InputFocus(SimpleNamespace());guard.publish('non-input',{'root':10,'focus':11},0)
        guard.protect();guard.publish('non-input',{'root':10,'focus':11},0)
        self.assertEqual(guard.shortcut_context()['state'],'unknown')

    def test_held_mouse_masks_shortcuts_but_records_live_uia_for_layer_move(self):
        self.start()
        self.desktop.layer_move_active=True
        self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.dll.return_value.GetAsyncKeyState.return_value=0x8000
        self.guard.wake.set()
        self.wait(lambda:self.guard.mouse_focus is not None)
        self.assertEqual(self.guard.shortcut_context()['state'],'unknown')
        self.kind=50004
        self.guard.wake.set()
        self.wait(lambda:self.guard.mouse_focus is None)
        self.assertEqual(self.guard.shortcut_context()['state'],'unknown')

    def test_reused_tool_older_than_its_authenticated_limit_does_not_back_a_click(self):
        self.start()
        self.desktop.layer_move_active=True
        tool={'classID':'moveTool','isModal':False,'created_at_ms':time.time()*1000}
        self.desktop.input_language_tool.return_value=tool
        self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.guard.refresh()
        self.wait(lambda:self.desktop.input_language_tool.call_count>=2)
        tool['created_at_ms']-=5000
        self.dll.return_value.GetAsyncKeyState.return_value=0x8000
        self.guard.wake.set()
        self.wait(lambda:self.guard.shortcut_context()['state']=='unknown')
        self.assertIsNone(self.guard.mouse_focus)

    def test_mouse_focus_requires_the_exact_scoped_fresh_capture_and_is_single_use(self):
        guard=InputFocus(SimpleNamespace())
        guard.user=Mock();guard.user.GetAsyncKeyState.return_value=0
        guard.tick=lambda:1062
        native={'root':10,'identity':[10,20,'started',30],'focus':11,'layout':1}
        verify=guard.layer_move_mouse_focus
        self.assertIsNone(verify(native,(0,0),1000,1060))
        guard.publish('unknown',native,0,mouse_tick=1042)
        for other in ({**native,'focus':12},{**native,'layout':2},{**native,'identity':[10,20,'recycled',30]}):
            self.assertIsNone(verify(other,(0,0),1000,1060))
        for epoch,serial in ((1,0),(0,1)):
            self.assertIsNone(verify(native,(epoch,serial),1000,1060))
        for pressed,released in ((1043,1060),(1000,1041),(1000,1063),(1042,1042)):
            self.assertIsNone(verify(native,(0,0),pressed,released))
        guard.user.GetAsyncKeyState.return_value=0x8000
        self.assertIsNone(verify(native,(0,0),1000,1060))
        guard.user.GetAsyncKeyState.return_value=0
        self.assertEqual(verify(native,(0,0),1000,1060),{'state':'non-input','root':10,'focus':11,'epoch':0})
        self.assertIsNone(verify(native,(0,0),1000,1060))
        guard.publish('unknown',native,0,mouse_tick=1042)
        guard.tick=lambda:1243
        self.assertIsNone(verify(native,(0,0),1000,1060))
        guard.tick=lambda:1062
        guard.click(100,10,1)
        self.assertIsNone(verify(native,(1,1),1000,1060))

    def request(self,need_ime=False,**changes):
        return {'verify_id':1,'root':10,'hwnd':11,'input_epoch':self.guard.native_epoch,
                'expires_tick_ms':int(time.monotonic()*1000)+1000,'need_ime':need_ime,**changes}

    def test_first_f_verification_is_fresh_and_never_waits_for_ime(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        first=self.desktop.input_language_tool.call_count;reply=Mock()
        self.desktop.input_language.report={'pending':True}
        self.guard.verify(self.request(),reply);self.wait(lambda:reply.called)
        self.assertEqual(reply.call_args.args[1],2)
        self.assertGreater(self.desktop.input_language_tool.call_count,first)
        self.desktop.input_language.verify.assert_not_called()

    def test_input_guard_returns_letter_state_without_touching_ime(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        letter=Mock();self.guard.verify(self.request(True),letter)
        self.wait(lambda:letter.called);self.assertEqual(letter.call_args.args[1],2)
        self.desktop.input_language.verify.assert_not_called()
        search=Mock();self.guard.verify(self.request(verify_id=2),search);self.wait(lambda:search.called)
        self.assertEqual(search.call_args.args[1],2)

    def test_shared_accessibility_expires_on_focus_or_epoch_change(self):
        import threading
        from unittest.mock import patch
        guard=InputFocus.__new__(InputFocus);guard.lock=threading.Lock();guard.serial=7
        with patch('backend.input_focus.time.monotonic',return_value=10):
            guard.publish_accessibility((1,2),{30003:42},7)
            self.assertEqual(guard.cached_accessibility((1,2)),{30003:42})
            self.assertEqual(guard.cached_accessibility((1,3)),{})
        with patch('backend.input_focus.time.monotonic',return_value=10.1):self.assertEqual(guard.cached_accessibility((1,2)),{})
        guard.serial+=1
        with patch('backend.input_focus.time.monotonic',return_value=10.01):self.assertEqual(guard.cached_accessibility((1,2)),{})

    def test_changed_or_expired_verification_never_gets_permission(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        for changes in ({'hwnd':99},{'input_epoch':99},{'expires_tick_ms':0}):
            reply=Mock();self.guard.verify(self.request(**changes),reply);self.wait(lambda:reply.called)
            self.assertEqual(reply.call_args.args[1],0)

    def test_read_started_before_first_key_cannot_approve_it(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        started=threading.Event();release=threading.Event();self.addCleanup(release.set)
        calls=[]
        def read(**_):
            calls.append(1)
            if len(calls)==1:started.set();release.wait(1);return {'classID':'moveTool','isModal':False}
            return {'classID':'typeCreateOrEditTool','isModal':True}
        self.desktop.input_language_tool.side_effect=read;self.guard.refresh();self.assertTrue(started.wait(1))
        reply=Mock();self.guard.verify(self.request(),reply)
        self.assertEqual(self.guard.shortcut_context()['state'],'unknown')
        release.set();self.wait(lambda:reply.called)
        self.assertEqual(reply.call_args.args[1],1);self.assertGreaterEqual(len(calls),2)

    def test_host_exit_event_discards_modal_cache_without_a_key_or_focus_change(self):
        self.start()
        self.desktop.input_language_tool.return_value={'classID':'typeCreateOrEditTool','isModal':True}
        self.guard.protect();self.wait(lambda:self.guard.shortcut_context()['state']=='input')
        self.desktop.input_language_tool.return_value={'classID':'typeCreateOrEditTool','isModal':False}
        self.desktop.input_tool_event=lambda:('session',2,'exit')
        self.guard.wake.set();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.assertEqual(self.guard.report['tool_events'],1)
        count=self.desktop.input_language_tool.call_count
        time.sleep(.1);self.assertEqual(self.desktop.input_language_tool.call_count,count)

    def test_unavailable_tool_remains_unknown_without_repeated_reads_until_reconciled(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.desktop.input_language_tool.side_effect=RuntimeError('UXP not ready')
        self.guard.refresh();self.wait(lambda:self.guard.report.get('tool_error_type')=='RuntimeError')
        calls=self.desktop.input_language_tool.call_count
        time.sleep(.16);self.assertEqual(self.desktop.input_language_tool.call_count,calls)
        self.assertEqual(self.guard.shortcut_context()['state'],'unknown')
        self.desktop.input_language_tool.side_effect=None
        self.desktop.input_focus_reconcile=Mock(side_effect=lambda:True)
        self.guard.wake.set();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.assertEqual(self.desktop.input_language_tool.call_count,calls+1)
        self.assertNotIn('tool_error_type',self.guard.report)

    def test_uia_unavailable_canvas_path_reads_tool_and_still_requires_current_click(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        original=self.guard.sample
        self.guard.sample=lambda:{**original(),'accessibility':{}}
        self.desktop.panel_context=SimpleNamespace(describe=lambda hwnd,root:'canvas')
        self.guard.accessibility=None
        self.guard.click(11,10)
        self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.assertGreater(self.desktop.input_language_tool.call_count,1)
        self.desktop.input_language_tool.return_value={'classID':'typeCreateOrEditTool','isModal':True}
        self.guard.refresh();self.wait(lambda:self.guard.shortcut_context()['state']=='input')
        self.guard.protect();self.assertIsNone(self.guard.snapshot()[3])
        self.wait(lambda:self.guard.shortcut_context()['state']=='unknown')

    def test_uia_initialization_recovers_without_a_new_key_or_focus_notification(self):
        self.start();self.wait(lambda:self.guard.shortcut_context()['state']=='non-input')
        self.guard.accessibility=None;self.guard.report['uia_error_type']='COMError'
        self.guard.wake.set()
        self.wait(lambda:self.guard.accessibility is not None)
        self.assertNotIn('uia_error_type',self.guard.report)

    def test_native_generation_change_and_hook_restart_require_new_observation(self):
        guard=InputFocus(SimpleNamespace())
        guard.publish('non-input',{'root':10,'focus':11},0)
        guard.protect(5)
        self.assertEqual(guard.shortcut_context(),{'state':'unknown','root':0,'focus':0,'epoch':5})
        guard.publish('non-input',{'root':10,'focus':11},0)
        self.assertEqual(guard.shortcut_context()['state'],'unknown')
        guard.publish('non-input',{'root':10,'focus':11},guard.snapshot()[0])
        self.assertEqual(guard.shortcut_context()['epoch'],5)
        guard.reconcile_epoch(0)
        self.assertEqual(guard.shortcut_context(),{'state':'unknown','root':0,'focus':0,'epoch':0})

    def test_search_origin_survives_only_same_context_return_and_never_a_new_edit(self):
        guard=InputFocus(SimpleNamespace());guard.publish('non-input',{'root':10,'focus':11},0)
        guard.menu_open('search')
        self.assertTrue(guard.menu_return({'root':10,'focus':11,'state':'unknown'},0))
        self.assertFalse(guard.menu_return({'root':10,'focus':12,'state':'unknown'},0))
        self.assertFalse(guard.menu_return({'root':10,'focus':11,'state':'input'},0))
        guard.protect(1)
        self.assertFalse(guard.menu_return({'root':10,'focus':11,'state':'unknown'},guard.snapshot()[0]))
        guard.publish('non-input',{'root':10,'focus':11},guard.snapshot()[0]);guard.menu_open('split')
        self.assertFalse(guard.menu_return({'root':10,'focus':11,'state':'unknown'},guard.snapshot()[0]))

    def test_search_return_publishes_before_a_late_worker_and_keeps_input_protection(self):
        desktop=SimpleNamespace(_is_photoshop=lambda hwnd:hwnd==10,_is_menu_window=lambda hwnd:False)
        guard=InputFocus(desktop)
        guard.native_sample=Mock(return_value={'root':10,'focus':11,'state':'unknown'})
        guard.publish('non-input',{'root':10,'focus':11},0);guard.menu_open('search')
        guard.publish('unknown',{},0)
        guard.focus_changed(10,0)
        self.assertEqual(guard.shortcut_context(),{'state':'non-input','root':10,'focus':11,'epoch':0})
        guard.publish('unknown',{},0)
        self.assertEqual(guard.shortcut_context()['state'],'non-input')
        guard.native_sample.return_value={'root':10,'focus':11,'state':'input'}
        guard.publish('unknown',{},guard.snapshot()[0]);guard.focus_changed(10,0)
        self.assertEqual(guard.shortcut_context()['state'],'unknown')
        guard.native_sample.return_value={'root':10,'focus':12,'state':'unknown'}
        guard.focus_changed(10,0)
        self.assertEqual(guard.shortcut_context()['state'],'unknown')
        guard.native_sample.return_value={'root':10,'focus':11,'state':'unknown'}
        guard.focus_changed(10,1)
        self.assertEqual(guard.shortcut_context()['state'],'unknown')
