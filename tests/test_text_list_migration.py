import copy
import json
from runpy import run_path
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from backend import text_list
from backend.text_list_migration_acceptance import fixture_source
from backend.text_tools import prepare_list_update
from tests.test_text_list import FOREIGN, OPTIONS
from tests.test_text_object import SOURCE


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
        value=prepare_list_update(snapshot,params)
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

    def test_unknown_fixture_rejected_before_metadata_or_host_access(self):
        with TemporaryDirectory() as folder:
            f=Path(folder)/'low.psd';f.write_bytes(b'8BPS user file')
            with patch('backend.text_list_migration_acceptance.text_object.read') as reader:
                with self.assertRaisesRegex(ValueError,'哈希'):fixture_source(f,72)
                reader.assert_not_called()
