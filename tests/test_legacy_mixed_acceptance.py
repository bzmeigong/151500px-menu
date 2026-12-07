"""Offline checks for independently identified mixed-layout undo and appearance samples."""
import json
import shutil
import tempfile
import unittest
from pathlib import Path
from runpy import run_path

from backend import legacy_mixed_acceptance as gate
from backend import text_object
from backend.stability import TEXT_OBJECT_PROFILES
from backend.text_tools import prepare_list_update

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/'tools/fixtures/list-v1-mixed'


class MixedGateTests(unittest.TestCase):
    def test_pinned_edit_and_source_styles_at_both_resolutions(self):
        for dpi in (72,300):
            with self.subTest(dpi=dpi):
                assets=gate.locked_assets(ASSETS,dpi)
                self.assertEqual(assets['fixture.psd'].count(assets['embedded.pdf']),1)
                self.assertNotEqual(assets['embedded.pdf'],assets['source.pdf'])
                before,after=(json.loads(assets[key]) for key in ('source.json','expected.json'))
                actual=gate.edit_parameters(before,'test')
                self.assertEqual(actual['value'],after['layer']['text']['textKey'])
                raw,style,paragraph=gate.style_signature(after)
                mark=raw.index('A')
                self.assertEqual(style[mark],('MyriadPro-Regular',23,(42,121,84),24))
                self.assertEqual(style[mark-1],style[mark+1])
                self.assertEqual(style[mark-1][0],'MicrosoftYaHei')
                self.assertEqual(actual['typography_runs'][0]['range'],[mark,mark+1])
                self.assertEqual(len(actual['origins']),len(raw)+1)
                self.assertNotEqual(paragraph[0],paragraph[raw.index('第二段')])
                params=prepare_list_update({'object_source':before,'list_xmp':before['layer']['xmp']},
                    {**actual,'revision':'test','object_source':before,'object_render':gate.HOST_FIXTURES[dpi][1]},
                    migrate_legacy=True)
                self.assertEqual(params['typography_runs'],actual['typography_runs'])
                self.assertEqual(len(params['list_layout']['paragraphs']),3)
                xmp=gate.layer_xmp(before,gate.HOST_FIXTURES[dpi][1])
                self.assertEqual(text_object.read(xmp),before)
                self.assertEqual(text_object.render_hash(xmp),gate.HOST_FIXTURES[dpi][1])
                for part in ('','appearance-'):
                    self.assertIn(f'text-object-list-v1-mixed-{part}{dpi}',TEXT_OBJECT_PROFILES)

    def test_dispatch_requires_exact_owned_model_render_and_edit(self):
        assets=gate.locked_assets(ASSETS,72);model=json.loads(assets['source.json'])
        params={**gate.edit_parameters(model,'revision'),'revision':'revision'}
        digest=gate.HOST_FIXTURES[72][1]
        gate.verify_dispatch(model,digest,params)
        with self.assertRaisesRegex(ValueError,'隔离样本'):gate.verify_dispatch(model,'f'*64,params)
        changed={**model,'layer':{**model['layer'],'name':'unrelated'}}
        with self.assertRaisesRegex(ValueError,'隔离样本'):gate.verify_dispatch(changed,digest,params)
        with self.assertRaisesRegex(ValueError,'编辑'):gate.verify_dispatch(model,digest,{**params,'value':'different'})

    def test_corrupt_or_swapped_assets_fail_preflight(self):
        with tempfile.TemporaryDirectory() as name:
            area=Path(name);shutil.copytree(ASSETS/'72',area/'72')
            shutil.copyfile(area/'72/source.pdf',area/'72/expected.pdf')
            with self.assertRaisesRegex(ValueError,'expected.pdf'):gate.locked_assets(area,72)

    def test_scope_guard_binds_both_layer_ids_and_owned_files(self):
        assets=gate.locked_assets(ASSETS,72);model=json.loads(assets['source.json'])
        js=gate.creation_script('new-fixture',Path('fixture-only'),model)
        self.assertIn('encode(source.frame)!==encode(expected.frame)',js)
        self.assertIn('placedLayerExportContents',js)
        self.assertIn('if(owned())d.close',js)
        with tempfile.TemporaryDirectory() as name:
            work=Path(name);gate.prepare_files(work,assets)
            with self.assertRaises(FileExistsError):gate.prepare_files(work,assets)
            self.assertEqual((work/'source.pdf').read_bytes(),assets['source.pdf'])

    def test_compares_to_visible_published_edit_and_rejects_noop(self):
        from PIL import Image
        runner=run_path(str(ROOT/'tools/verify-list-v1-migration.py'))
        with tempfile.TemporaryDirectory() as name:
            tmp=Path(name);src=tmp/'owned';src.mkdir()
            for label,color in (('before','red'),('after','green'),('expected','green')):
                im=Image.new('RGBA',(2,2));im.putpixel((0,0),{'red':(240,0,0,255),'green':(0,130,0,255)}[color])
                im.save(src/(label+'.png'))
            detail={'native_test_files':str(src),'profile':'text-object-list-v1-mixed-appearance-72'}
            out=tmp/'first';out.mkdir()
            result=runner['collect_visual'](out,detail,72)
            self.assertTrue(result['pass'])
            self.assertEqual(result['reference'],'edited-published-pdf')
            shutil.copyfile(src/'before.png',src/'after.png')
            out=tmp/'second';out.mkdir()
            self.assertFalse(runner['collect_visual'](out,detail,72)['pass'])
            shutil.copyfile(src/'before.png',src/'expected.png')
            out=tmp/'third';out.mkdir()
            self.assertFalse(runner['collect_visual'](out,detail,72)['pass'])
