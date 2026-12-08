import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from backend.gradient_map_diagnostic import COMMAND, EXECUTION_EXIT, permit, request_record
from backend.uxp_recovery import PendingUxp
from backend.uxp_bridge import UxpTransport, UxpResultUnknown


RAW = ('0003000047636c73000000180057004600360020005200470042002000730079006e00740068006500740069006300'
       '2000700072006f00620065000000020000000000000032000016162c2c60600000000000001000000000320000f4'
       'f3d8d78a89000000000002000000000000003200ff000010000000003200ff0002100000200000050f8284000000'
       '00000008000003000000000000000080008000800080000000')


class GradientMapDiagnosticTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.storage = root/'PHSP'
        self.folder = self.storage/'24'/'External'/'com.15100px.menu.offline-probe'/'PluginData'
        self.folder.mkdir(parents=True)
        self.path = root/'uxp-pending.json'
        self.pending = PendingUxp(self.path, self.storage)
        self.task = 'c'*32
        binding = dict(document_id=55, fixture_id='f'*32, grant_id='a'*32, history_id=28, layer_id=7,
                       original_document_id=63, original_history_id=62, original_layer_id=3, source_layer_id=6)
        self.request = dict(operation='set_label',command=COMMAND,id='b'*32,session='probe',expires_at_ms=1000,
                            target=dict(session='probe',document_id=55,active_layer_id=7,layer_ids=[7]),
                            gradient_map_write=dict(binding=binding,before_hex=RAW))

    def write_result(self, **result):
        value={key:self.request[key] for key in ('id','session','operation')}
        value.update(schema=1,**result)
        (self.folder/('result-'+self.request['id']+'.json')).write_text(json.dumps(value),encoding='utf-8')

    def proof(self, mode):
        commit=mode=='committed'
        return dict(verified=True,mode=mode,target=self.request['target'],grant_id='a'*32,before_hex=RAW,
                    after_hex=RAW[:144]+'dcdb'+RAW[148:] if commit else RAW,before_history=28,
                    after_history=29 if commit else 28,before_count=3,after_count=4 if commit else 3,
                    **({'previous_history':28} if commit else {}))

    def test_permit_matches_original_durable_identity(self):
        other = PendingUxp(self.path,self.storage)
        with self.assertRaises(ValueError):
            permit(self.request, self.pending.value)
        self.pending.begin(self.request,self.folder,self.task)
        value=PendingUxp(self.path,self.storage).value
        self.assertEqual(value['gradient_map_write'],request_record(self.request))
        self.assertEqual(permit(self.request,value)['before_hex'],RAW)
        with self.assertRaises(RuntimeError):
            other.begin(dict(self.request,id='d'*32),self.folder,self.task)
        self.assertEqual(PendingUxp(self.path,self.storage).value['id'],self.request['id'])

    def test_commit_needs_exact_bytes_and_one_preceding_history(self):
        self.pending.begin(self.request,self.folder,self.task)
        for changes in ({'after_hex':RAW},{'after_history':28},{'after_count':5},
                        {'target':dict(self.request['target'],active_layer_id=8)},{'previous_history':27}):
            bad = dict(self.proof('committed'),**changes)
            self.write_result(phase='completed',result=bad,execution_exit=EXECUTION_EXIT)
            self.assertIsNone(self.pending.read_result())
            self.assertTrue(self.pending.read_result(allow_unknown=True)['result_unknown'])
            self.assertTrue(self.path.exists())
        self.write_result(phase='completed',result=self.proof('committed'),execution_exit=EXECUTION_EXIT)
        self.assertTrue(self.pending.read_result()['result']['verified'])

    def test_rollback_or_confirmed_never_executed_is_required_on_failure(self):
        self.pending.begin(self.request,self.folder,self.task)
        proof=self.proof('rolled-back')
        self.write_result(phase='failed',error='test',result=proof,result_unknown=False)
        self.assertTrue(self.pending.read_result(allow_unknown=True)['result_unknown'])
        self.write_result(phase='failed',error='test',result=proof,execution_exit=EXECUTION_EXIT,result_unknown=True)
        self.assertIsNone(self.pending.read_result())
        self.write_result(phase='failed',error='test',result=proof,execution_exit=EXECUTION_EXIT,result_unknown=False)
        self.assertFalse(self.pending.read_result()['result_unknown'])
        self.write_result(phase='failed',error='请求在执行前已过期；未修改 Photoshop',not_executed=True,result_unknown=False)
        self.assertTrue(self.pending.read_result()['not_executed'])
        self.assertTrue(self.path.exists())

    def test_transport_publishes_private_permit_after_fsync_and_fences_already_running_transport(self):
        config=self.path.with_name('uxp-config.json')
        config.write_text('{"token":"test token"}',encoding='utf-8')
        transport,other=UxpTransport(config),UxpTransport(config)
        transport.pending=self.pending
        transport.task_id=self.task
        transport.response_timeout=.1
        other.pending=PendingUxp(self.path,self.storage)
        before_version={'session':'probe','probe_version':'0.3.195'}
        supported={'session':'probe','probe_version':'0.3.196'}
        args={key:self.request[key] for key in ('command','target','gradient_map_write')}
        with patch.object(transport,'_publication',return_value=(self.folder,before_version,'probe')), \
                patch.object(transport,'_publication_heartbeat',return_value=before_version):
            with self.assertRaisesRegex(ValueError,'isolated .196'):
                transport.call('set_label',expected_session='probe',**args)
        self.assertFalse(self.path.exists())

        def publish(source,destination):
            request=json.loads(source.read_text(encoding='utf-8'))
            durable=PendingUxp(self.path,self.storage).value
            self.assertEqual(durable['id'],request['id'])
            attestation=self.folder/('gradient-map-write-'+request['id']+'-permit.json')
            self.assertEqual(json.loads(attestation.read_text(encoding='utf-8')),permit(request,durable))
            self.assertNotIn('test token',attestation.read_text(encoding='utf-8'))
            source.replace(destination)

        with patch.object(transport,'_publication',return_value=(self.folder,supported,'probe')), \
                patch.object(transport,'_publication_heartbeat',return_value=supported), \
                patch('backend.uxp_bridge.publish_request',side_effect=publish) as published:
            with self.assertRaises(UxpResultUnknown):
                transport.call('set_label',expected_session='probe',**args)
            with patch.object(other,'_publication',return_value=(self.folder,supported,'probe')):
                with self.assertRaisesRegex(RuntimeError,'上一项'):
                    other.call('inspect',expected_session='probe')
            published.assert_called_once()
        self.assertTrue(self.path.exists())


if __name__ == '__main__':
    unittest.main()
