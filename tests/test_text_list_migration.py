import asyncio
import copy
import json
from runpy import run_path
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import AsyncMock,Mock,patch

from backend import legacy_mixed_acceptance, text_list, text_plan
from backend.text_list_migration_acceptance import apply_editor_body,editor_body_draft,fixture_source
from backend.text_tools import prepare_list_update
from tests.test_text_list import FOREIGN, OPTIONS
from tests.test_text_object import SOURCE


class OwnedEditorFixtureTests(unittest.IsolatedAsyncioTestCase):
    async def test_changed_body_uses_public_apply_and_one_reserved_native_commit(self):
        root=Path(__file__).resolve().parents[1]/'tools/fixtures/list-v1-mixed'
        assets=legacy_mixed_acceptance.locked_assets(root,72)
        model=json.loads(assets['source.json'])
        xmp=legacy_mixed_acceptance.layer_xmp(model,legacy_mixed_acceptance.HOST_FIXTURES[72][1])
        target={'session':'host','document_id':7,'active_layer_id':12,'layer_ids':[12]}
        observed={'session':'host','text':{'target':target,'revision':'r','name':'List','object_xmp':xmp}}
        draft=editor_body_draft(model)
        self.assertIn('保留字字',draft)
        lock=asyncio.Lock()
        write=AsyncMock(return_value={'task_id':'verified'})
        app=SimpleNamespace(operation_lock=lock,require_uxp_enabled=Mock(),
                            bridge=SimpleNamespace(busy=False,layer_context={},execute_text_object=write))
        test=SimpleNamespace(app=app,active=True)
        guard=Mock()
        with self.assertRaisesRegex(RuntimeError,'隔离测试锁'):
            await apply_editor_body(test,observed,draft,guard)
        write.assert_not_awaited()
        async with lock:
            with patch('backend.text_tools.evaluate',side_effect=text_plan.compute):
                self.assertEqual(await apply_editor_body(test,observed,draft,guard),{'task_id':'verified'})
            self.assertTrue(lock.locked())
        write.assert_awaited_once()
        actual,payload=write.await_args.args
        self.assertEqual(actual,target)
        self.assertEqual(payload['value'],draft)
        self.assertEqual(payload['object_source'],model)
        self.assertTrue(write.await_args.kwargs['_require_native_list'])
        self.assertGreater(guard.call_count,3)


class LegacyMigrationTests(unittest.TestCase):
    def test_literal_replace_projects_case_sensitive_utf16_origins_for_old_list(self):
        model=copy.deepcopy(SOURCE)
        model.update(schema=2,renderer='list-v1')
        raw=model['layer']['text']
        raw['textKey']='9.\tA😀a'
        raw['textStyleRange'][0]['to']=8
        raw['paragraphStyleRange'][0]['to']=8
        model['layer']['xmp']=text_list.write(FOREIGN,OPTIONS)
        snapshot={'object_source':model,'list_xmp':model['layer']['xmp']}
        params={'revision':'r','find':'A','replacement':'中😀'}
        self.assertEqual(prepare_list_update(snapshot,params),params)
        value=prepare_list_update(snapshot,params,migrate_legacy=True)
        self.assertEqual(value['value'],'9.\t中😀😀a')
        self.assertEqual(value['origins'],[0,1,2,3,3,3,4,5,6,7])
        self.assertEqual(value['count'],1)
        self.assertEqual(value['list_layout']['paragraphs'][0]['prefix'],3)
        self.assertEqual(text_list.read(value['list_xmp']),OPTIONS)
        self.assertEqual(prepare_list_update(snapshot,params,proof=True),params)
        new_table={'revision':'r','cells':[['表格']]}
        self.assertEqual(prepare_list_update(snapshot,new_table),new_table)
        self.assertEqual(raw['textKey'],'9.\tA😀a')

    def test_low_then_normal_run_both_dpis_with_separate_restoration(self):
        driver=run_path(str(Path(__file__).resolve().parents[1]/'tools/verify-list-v1-migration.py'))
        self.assertEqual(driver['PROFILES'],[('low',72),('low',300),('normal',72),('normal',300)])
        baseline=[15,32]
        state=list(baseline);calls=[]
        def outer(action):
            calls.append(action)
            if action=='low':state[:]=[12,0x4000]
            if action=='restore':state[:]=baseline
            return list(state)
        with TemporaryDirectory() as tmp:
            for mode,dpi in driver['PROFILES']:
                path=Path(tmp)/mode/str(dpi)/'resources.json'
                with driver['resource_profile'](mode,baseline,path,outer) as verify:
                    verify()
                    self.assertEqual(state,[12,0x4000] if mode=='low' else baseline)
                self.assertEqual(json.loads(path.read_text('utf-8'))['final'],baseline)
            self.assertEqual(calls.count('low'),2)
            self.assertEqual(calls.count('restore'),2)
            path=Path(tmp)/'interrupted.json'
            with self.assertRaisesRegex(RuntimeError,'fixture failed'):
                with driver['resource_profile']('low',baseline,path,outer):raise RuntimeError('fixture failed')
            self.assertEqual(state,baseline)
            self.assertEqual(json.loads(path.read_text('utf-8'))['state'],'restored')
            with self.assertRaisesRegex(RuntimeError,'Original normal resources changed'):
                with driver['resource_profile']('normal',[127,32],path,outer):self.fail('Stale baseline accepted')

    def test_completed_migration_needs_explicit_no_pending_and_confirmed_cleanup(self):
        verify=run_path(str(Path(__file__).resolve().parents[1]/'tools/verify-list-v1-migration.py'))['require_completed']
        report={'phase':'completed','cleanup':'verified-closed-and-original-restored'}
        for pending in ({},{'original_request_pending':True},{'original_request_pending':None},
                        {'original_request_pending':0},{'original_request_pending':False,'read_request_pending':True}):
            with self.subTest(pending=pending),self.assertRaises(RuntimeError):
                verify({**report,**pending})
        verify({**report,'original_request_pending':False})

    def test_traced_start_uses_recorded_id_and_ignores_other_responses(self):
        request=run_path(str(Path(__file__).resolve().parents[1]/'tools/run-quiet-acceptance.py'))['request']
        ident='1'*32
        wire=AsyncMock()
        wire.read_message.side_effect=[
            json.dumps({'id':'2'*32,'ok':True,'data':{'run_id':'someone-else'}}),
            json.dumps({'id':ident,'ok':True,'data':{'run_id':'ours'}})]
        reply=asyncio.run(request(wire,'stability.start',_request_id=ident,profile='text-object-list-v1-72'))
        self.assertEqual(reply,{'run_id':'ours'})
        sent=json.loads(wire.write_message.call_args.args[0])
        self.assertEqual(sent,{'id':ident,'action':'stability.start','args':{'profile':'text-object-list-v1-72'}})
        wire.write_message.assert_awaited_once()

    def test_saved_state_and_target_mismatch_remain_independent_undo_failures(self):
        from backend.text_list_migration_acceptance import undo_differences
        before={'history':777,'history_count':2,'saved':True,'layer':7,'selected':[7],'layers':'same tree'}
        undone={**before,'history_count':3,'saved':False,'layer':8,'selected':[8]}
        diff=undo_differences(before,undone)
        self.assertEqual(diff,{'saved':{'before':True,'after':False},'layer':{'before':7,'after':8},
                               'selected':{'before':[7],'after':[8]}})
        self.assertEqual(undo_differences(before,{**before,'history_count':3}),{})

    def test_pre_render_control_binds_prepared_model_prior_pdf_and_immutable_input(self):
        from hashlib import sha256
        from backend import text_object
        from backend.text_list_migration_acceptance import PublishedListControl,PUBLISHED
        source=copy.deepcopy(SOURCE)
        source.update(schema=2,renderer='list-v1')
        source['canvas']['resolution']=72
        pins=PUBLISHED[72]
        pins=(sha256(text_object.source(source)).hexdigest(),*pins[1:])
        assets=Path(__file__).resolve().parents[1]/'tools/fixtures/list-v1'
        for dpi,row in PUBLISHED.items():
            data=(assets/f'published-{dpi}.pdf').read_bytes()
            self.assertEqual((sha256(data).hexdigest(),len(data)),row[2:])
        with patch.dict(PUBLISHED,{72:pins}),TemporaryDirectory() as folder:
            control=PublishedListControl(assets,72,source,pins[1]);out=Path(folder)/'output.pdf'
            for edited,prior in (({**source,'layer':{**source['layer'],'name':'new'}},pins[1]),(source,'a'*64)):
                with self.assertRaises(ValueError):control.write(out,edited,prior)
                self.assertFalse(out.exists())
            self.assertEqual(control.write(out,source,pins[1]),pins[2])
            self.assertEqual(sha256(out.read_bytes()).hexdigest(),pins[2])
            with self.assertRaises(FileExistsError):control.write(out,source,pins[1])
            copy_name=source['layer']['name']+' copy'
            bound=PublishedListControl(assets,72,source,pins[1],layer_name=copy_name)
            duplicate={**source,'layer':{**source['layer'],'name':copy_name}}
            bound.verify_prepared(duplicate,pins[1])
            with self.assertRaises(ValueError):bound.verify_prepared(source,pins[1])
            with self.assertRaises(ValueError):bound.verify(duplicate,pins[1])
            with self.assertRaises(ValueError):
                bound.verify_prepared({**duplicate,'canvas':{**source['canvas'],'width':10}},pins[1])
            swapped=Path(folder)/'published-72.pdf'
            swapped.write_bytes((assets/'published-300.pdf').read_bytes())
            with self.assertRaises(ValueError):PublishedListControl(swapped.parent,72,source,pins[1])

    def test_undo_sample_cannot_export_or_duplicate_before_the_single_command(self):
        from types import SimpleNamespace
        from backend import text_object,text_list_migration_acceptance as acceptance
        model=copy.deepcopy(SOURCE);model.update(schema=2,renderer='list-v1')
        xml=text_object.write('',model).replace('</rdf:Description>',
            f'<pxText:render xmlns:pxText="{text_object.NAMESPACE}">{"a"*64}</pxText:render></rdf:Description>')
        target={'session':'fixture','document_id':7,'layer_ids':[3],'active_layer_id':3}
        snapshot={'text':{'revision':'r','object_xmp':xml,'target':target}}
        history={'history':2,'saved':True,'layer':3,'selected':[3],'layers':'tree','history_count':2}
        with TemporaryDirectory() as temp:
            root=Path(temp);fixed=root/'acceptance-fixtures/list-v1/low.psd'
            fixed.parent.mkdir(parents=True);fixed.write_bytes(b'fixture')
            for purpose in ('undo','appearance'):
                stages=[]
                async def step(label,action):
                    stages.append(label)
                    if label=='legacy-fixture':return {'document_id':7,'layer_id':3,'documents':[]}
                    if label=='legacy-native-update':return {'task_id':'test-write','result':json.dumps({'verified':True,'count':1,'layer_id':3})}
                    if label=='legacy-single-undo':
                        return {'before':history,'restored':history,'restored_xmp':xml,'one_undo':True}
                    return {}
                profile='text-object-list-v1-control-'+('appearance-' if purpose=='appearance' else '')+'72'
                test=SimpleNamespace(app=SimpleNamespace(runtime=root),report={'profile':profile,'versions':{'session':'fixture'},
                    'run_id':'1'*32},test_read=AsyncMock(return_value=snapshot),save=AsyncMock(),step=step)
                work=root/purpose;work.mkdir()
                with patch.object(acceptance,'fixture_source',return_value=(model,'a'*64)), \
                     patch.object(acceptance,'native_test_files',return_value=work), \
                     patch.object(acceptance,'native',new=AsyncMock(return_value=history)), \
                     patch.object(acceptance,'prepare_list_update',return_value={}):
                    asyncio.run(acceptance.run(test))
                self.assertEqual(test.report['legacy_sample']['purpose'],purpose)
                if purpose=='undo':
                    self.assertEqual(stages,['legacy-fixture','legacy-native-update','legacy-single-undo','legacy-cleanup'])
                    self.assertEqual(test.test_read.await_count,3)
                else:
                    self.assertEqual(stages,['legacy-fixture','legacy-before-png','legacy-native-update','legacy-after-png','legacy-cleanup'])
                    self.assertEqual(test.test_read.await_count,2)

    def test_control_profiles_have_disjoint_evidence_and_native_undo(self):
        from backend.stability import TEXT_OBJECT_PROFILES
        from backend.text_list_migration_acceptance import undo_migration
        root=Path(__file__).resolve().parents[1]
        evidence=run_path(str(root/'tools/verify-list-v1-migration.py'))['evidence_root']
        native=evidence(root,False,native_route=True)
        self.assertEqual(native.name,root.name+'-native-route')
        self.assertEqual(len({evidence(root,False),evidence(root,True),evidence(root,False,True),native}),4)
        for dpi in (72,300):
            self.assertIn(f'text-object-list-v1-prerender-{dpi}',TEXT_OBJECT_PROFILES)
            self.assertIn(f'text-object-list-v1-native-{dpi}',TEXT_OBJECT_PROFILES)
            self.assertIn(f'text-object-list-v1-native-appearance-{dpi}',TEXT_OBJECT_PROFILES)
        action=undo_migration('',{},2)
        self.assertEqual(action.count("executeAction(stringIDToTypeID('undoEvent')"),1)
        self.assertNotIn('d.activeHistoryState=',action)

    def test_unknown_fixture_rejected_before_metadata_or_host_access(self):
        with TemporaryDirectory() as folder:
            f=Path(folder)/'low.psd';f.write_bytes(b'8BPS user file')
            with patch('backend.text_list_migration_acceptance.text_object.read') as reader:
                with self.assertRaisesRegex(ValueError,'哈希'):fixture_source(f,72)
                reader.assert_not_called()
