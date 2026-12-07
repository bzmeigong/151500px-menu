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

    def test_list_option_changes_require_explicit_trial_and_derive_metadata_from_the_saved_source(self):
        before=self.model['layer']['xmp']
        changed_options={**text_list.read(before),'start':12}
        authored=text_list.write(before,changed_options)
        app=self.application(self.assets['source.pdf'])
        params={**self.params,'list_xmp':authored}
        self.assertIsNone(update.candidate(app,self.folder,self.request,self.prepared,self.model,params))
        app.DoJavaScript.assert_not_called()
        with patch.object(update,'render_verified',return_value=self.assets['expected.pdf']) as proof:
            updated=update.candidate(app,self.folder,self.request,self.prepared,self.model,params,allow_list_change=True)
        self.assertIsNotNone(updated)
        model,pdf=updated
        self.assertEqual(model['schema'],1)
        self.assertEqual(model['layer']['text'],self.changed['layer']['text'])
        self.assertEqual(text_list.read(model['layer']['xmp']),changed_options)
        self.assertIsNotNone(text_list.layout(model['layer']['xmp']))
        self.assertTrue(text_list.legacy_vector(model))
        self.assertEqual(proof.call_args.args[:4],(self.assets['source.pdf'],self.model,model,DIGESTS[72][2]))
        self.assertEqual(pdf,self.assets['expected.pdf'])
        app.DoJavaScript.assert_called_once()

    def test_trial_rejects_foreign_metadata_without_reading_the_photoshop_document(self):
        xml=self.model['layer']['xmp']
        options={**text_list.read(xml),'start':12}
        authored=text_list.write(xml,options).replace('</rdf:RDF>',
            '<rdf:Description xmlns:foreign="urn:foreign"><foreign:owner>foreign</foreign:owner></rdf:Description></rdf:RDF>')
        self.assertEqual(text_list.read(authored),options)
        app=Mock()
        with patch.object(update,'render_verified') as proof:
            self.assertIsNone(update.candidate(app,self.folder,self.request,self.prepared,self.model,
                {**self.params,'list_xmp':authored},allow_list_change=True))
        app.DoJavaScript.assert_not_called()
        proof.assert_not_called()

    def test_trial_can_remove_list_metadata_from_an_already_migrated_source(self):
        from copy import deepcopy
        from backend.text_tools import prepare_list_update
        previous=deepcopy(self.model)
        authored_text=previous['layer']['text']['textKey']
        stable={'value':authored_text,'origins':list(range(len(authored_text.encode('utf-16-le'))//2+1)),'count':0}
        current=prepare_list_update({'object_source':previous,'list_xmp':previous['layer']['xmp']},stable,migrate_legacy=True)
        previous['schema']=1
        previous.pop('renderer')
        previous['layer']['xmp']=text_list.mark_vector(current['list_xmp'])
        self.assertIsNotNone(text_list.layout(previous['layer']['xmp']))
        authored=text_list.write(previous['layer']['xmp'],None)
        app=self.application(self.assets['source.pdf'])
        with patch.object(update,'render_verified',return_value=self.assets['expected.pdf']):
            result=update.candidate(app,self.folder,self.request,self.prepared,previous,
                {**self.params,'list_xmp':authored},allow_list_change=True)
        self.assertIsNotNone(result)
        xml=result[0]['layer']['xmp']
        self.assertIsNone(text_list.read(xml))
        self.assertIsNone(text_list.layout(xml))
        self.assertTrue(text_list.legacy_vector(result[0]))

    def test_trial_prepares_a_renumbered_page_using_already_proven_vector_glyphs(self):
        from io import BytesIO
        from pypdf import PdfReader
        from backend.legacy_list_pdf import _words_from_runs
        from tests.test_legacy_list_pdf import pdf,source

        data=pdf()
        previous=source('8.\tA B\r9.\tB A')
        final_text='9.\tB A'
        planned=source(final_text)
        planned['schema']=1
        planned.pop('renderer')
        options={**text_list.read(previous['layer']['xmp']),'start':9}
        authored=text_list.write(previous['layer']['xmp'],options)
        prepared={**self.prepared,'source':planned,'before_render':hashlib.sha256(data).hexdigest()}
        raw=previous['layer']['text']['textKey']
        params={'revision':'r','value':final_text,'count':1,'origins':list(range(raw.index('9.'),len(raw)+1)),
                'list_xmp':authored}
        app=self.application(data)
        with patch.object(update,'local_outlines',side_effect=AssertionError('every new glyph is already embedded')):
            model,result=update.candidate(app,self.folder,self.request,prepared,previous,params,allow_list_change=True)
        page=PdfReader(BytesIO(result),strict=True).pages[0]
        rows=_words_from_runs(page)[0]
        self.assertEqual([[(row['text'],row['x'],row['y']) for row in group] for group in rows],
                         [[('9.',10,140)],[('B A',34,140)]])
        self.assertEqual((page.mediabox.width,page.mediabox.height),(200,160))
        self.assertEqual(model['layer']['text']['textKey'],final_text)
        self.assertEqual(text_list.read(model['layer']['xmp']),options)
        self.assertTrue(text_list.legacy_vector(model))
        self.assertNotEqual(result,data)
        app.DoJavaScript.assert_called_once()
