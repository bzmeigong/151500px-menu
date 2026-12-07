import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock,patch

from backend import legacy_list_update as update
from backend import text_list
from backend.legacy_mixed_acceptance import DIGESTS,edit_parameters,locked_assets


class HistoricalPublicUpdateTests(unittest.TestCase):
    def setUp(self):
        packages=Path(__file__).resolve().parents[1]/'tools/fixtures/list-v1-mixed'
        self.assets=locked_assets(packages,72)
        self.model=json.loads(self.assets['source.json'])
        self.changed=json.loads(self.assets['expected.json'])
        self.changed.pop('renderer');self.changed['schema']=1
        self.prepared={'kind':'smart-object','before_xmp':'checked','before_render':DIGESTS[72][2],
                       'source':self.changed}
        self.request={'id':'a'*32,'command':'text.object','expires_at_ms':2000,
                      'target':{'document_id':2,'active_layer_id':7,'layer_ids':[7]}}
        self.params={**edit_parameters(self.model,'r'),'revision':'r'}
        self.directory=tempfile.TemporaryDirectory();self.addCleanup(self.directory.cleanup)
        self.folder=Path(self.directory.name)
        self.output=self.folder/('text-object-native-source-'+self.request['id']+'.pdf')

    def application(self,data):
        app=Mock();app.Path='temporary'
        def run(script):
            self.assertIn('placedLayerExportContents',script)
            self.assertNotIn('placedLayerReplaceContents',script)
            self.assertIn('targetLayersIDs',script)
            self.assertIn('doc.saved!==saved',script)
            self.output.write_bytes(data)
            return self.request['id']+'|'+str(len(data))
        app.DoJavaScript.side_effect=run
        return app

    def test_authenticated_edited_model_and_single_read(self):
        app=self.application(self.assets['source.pdf'])
        with patch.object(update,'render_verified',return_value=self.assets['expected.pdf']) as verified:
            output=update.candidate(app,self.folder,self.request,self.prepared,self.model,self.params)
        app.DoJavaScript.assert_called_once()
        self.assertFalse(self.output.exists())
        self.assertEqual(output[1],self.assets['expected.pdf'])
        self.assertTrue(text_list.legacy_vector(output[0]))
        self.assertTrue(text_list.layout(output[0]['layer']['xmp']))
        self.assertEqual(verified.call_args.args[:2],(self.assets['source.pdf'],self.model))

    def test_unsupported_layout_falls_back_after_read_but_prior_mismatch_never_does(self):
        app=self.application(self.assets['source.pdf'])
        with patch.object(update,'render_verified',side_effect=ValueError('unsupported')):
            self.assertIsNone(update.candidate(app,self.folder,self.request,self.prepared,self.model,self.params))
        app=self.application(self.assets['expected.pdf'])
        with patch.object(update,'render_verified') as verify:
            with self.assertRaisesRegex(ValueError,'嵌入 PDF'):
                update.candidate(app,self.folder,self.request,self.prepared,self.model,self.params)
            verify.assert_not_called()
        self.assertTrue(self.output.is_file())

    def test_preexisting_or_unconfirmed_read_is_never_resent(self):
        app=Mock();app.DoJavaScript.return_value='unknown'
        with self.assertRaisesRegex(RuntimeError,'未确认'):
            update.embedded_page(app,self.folder,self.request,self.prepared)
        app.DoJavaScript.assert_called_once()
        self.output.write_bytes(b'evidence')
        with self.assertRaises(FileExistsError):update.embedded_page(app,self.folder,self.request,self.prepared)
        app.DoJavaScript.assert_called_once()

    def test_unmodified_reencoded_objects_can_reuse_bytes_for_point_and_complex_runs(self):
        from copy import deepcopy
        from backend.legacy_list_pdf import render_verified
        before=deepcopy(self.model)
        before['layer']['name']='Original'
        raw=before['layer']['text'];raw['textShape'][0]['char']['_value']='paint'
        raw['textStyleRange'][0]['textStyle'].update(tracking=27,syntheticItalic=True)
        source=deepcopy(before)
        source.update(schema=1);source.pop('renderer');source['layer']['name']='Original copy'
        source['layer']['xmp']=text_list.mark_vector(before['layer']['xmp'])
        self.assertEqual(text_list.mark_vector(source['layer']['xmp']),source['layer']['xmp'])
        data=self.assets['source.pdf']
        self.assertEqual(render_verified(data,source,source,hashlib.sha256(data).hexdigest()),data)
        self.assertEqual(render_verified(data,before,source,hashlib.sha256(data).hexdigest()),data)
