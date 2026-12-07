from copy import deepcopy
import io
import json
from pathlib import Path
from unittest import TestCase
from unittest.mock import patch

from pypdf import PdfReader
from backend import legacy_shaped_pdf
from backend.legacy_mixed_acceptance import locked_assets


class ShapedPageTests(TestCase):
    def setUp(self):
        self.assets=locked_assets(Path(__file__).resolve().parents[1]/'tools/fixtures/list-v1-mixed',72)
        self.previous=json.loads(self.assets['source.json'])
        self.changed=deepcopy(self.previous)
        self.root=Path('unused-in-mock')

    def edit(self,old,new):
        raw=self.changed['layer']['text']
        raw['textKey']=raw['textKey'].replace(old,new)

    def result(self):
        return legacy_shaped_pdf.substitute(self.assets['source.pdf'],self.previous,self.changed,self.root,self.root)

    def test_neutral_substitution_keeps_other_font_resources_and_exact_text_positions(self):
        self.edit('保留文字','保留字字')
        def face(parts,*_):
            family,(old,new)=next(iter(parts.items()))
            return {family:{'truetype':True,'positions':{old:[1000]*len(old),new:[1000]*len(new)}}}
        with patch('backend.legacy_mixed_pdf.directwrite',side_effect=face),patch('backend.windows_font_subset.verify_embedded_font'):
            output=self.result()
        before,after=(PdfReader(io.BytesIO(data)).pages[0] for data in (self.assets['source.pdf'],output))
        self.assertEqual(list(before['/Resources']['/Font']),list(after['/Resources']['/Font']))
        left,right=(page.get_contents().operations for page in (before,after))
        self.assertEqual(len(left),len(right))
        delta=[(a,b) for a,b in zip(left,right) if a!=b]
        self.assertEqual(len(delta),1)
        self.assertEqual(delta[0][0][1],b'Tj')
        self.assertIn('保留字字',after.extract_text().replace(' ','').replace('\n',''))

    def test_changed_layout_or_complex_cluster_never_uses_substitution(self):
        self.edit('保留文字','保留文字字')
        with self.assertRaises(ValueError):self.result()
        self.changed=deepcopy(self.previous);self.edit('保留文字','保留字字')
        self.changed['layer']['text']['textStyleRange'][0]['textStyle']['tracking']=20
        with self.assertRaises(ValueError):self.result()
        self.changed=deepcopy(self.previous);self.edit('保留文字','保留א字')
        with self.assertRaises(ValueError):self.result()
