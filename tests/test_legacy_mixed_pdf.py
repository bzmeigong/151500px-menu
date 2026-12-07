import io
from unittest import TestCase
from unittest.mock import patch

from pypdf import PdfReader
from pypdf.generic import DecodedStreamObject, NameObject
from backend import legacy_mixed_pdf as mixed
from tests.test_legacy_list_pdf import pdf


class HistoricalMixedListTests(TestCase):
    def test_ideograph_breaks_and_position_preserve_inline_advance(self):
        ref=mixed.Style('Test',20,24,(0,0,0))
        color=mixed.Style('Test',20,24,(1,0,0))
        cells=[mixed.Cell(ch,20,ref) for ch in '中文，中文']
        with patch.object(mixed,'line_breaks',return_value={1,3,4,5}):
            result=mixed.wrap(cells,41)
        self.assertEqual([''.join(c.ch for c in line) for line in result],['中','文，','中文'])
        model={'canvas':{'resolution':96,'width':480,'height':300},'layer':{'text':{
            'textClickPoint':{'horizontal':{'_unit':'percentUnit','_value':0},'vertical':{'_unit':'percentUnit','_value':0}},
            'textShape':[{'bounds':{'top':0,'left':0,'right':480,'bottom':300}}]}}}
        face={'ascent':870,'descent':230,'em':1000,'positions':{'1.':[400,200],'中':[502.3],'A':[550]}}
        spans=[mixed.Span('中',ref),mixed.Span('A',color)]
        rows=[(0,mixed.Span('1.',ref),spans,0,4),(0,mixed.Span('1.',ref),spans,7,0)]
        with patch.object(mixed,'line_breaks',return_value={1,2}):
            pos=mixed.position(model,rows,{'Test':face},face)
        self.assertAlmostEqual(pos[3][2]-pos[2][2],10.046875)
        self.assertEqual(pos[4][3]-pos[0][3],31)

    def test_original_page_rejects_partial_clip_and_text_position_change(self):
        reader=PdfReader(io.BytesIO(pdf()))
        page=reader.pages[0]
        raw=page.get_contents().get_data()
        stream=DecodedStreamObject()
        stream.set_data(b'q 0 0 2 3 re W n\n'+raw+b'\nQ')
        page[NameObject('/Contents')]=stream
        from pypdf import PdfWriter
        writer=PdfWriter();writer.add_page(page);buf=io.BytesIO();writer.write(buf)
        with self.assertRaises(ValueError):mixed.read_page(buf.getvalue())
        style=mixed.Style('Example',12,14,(0,0,0))
        with self.assertRaises(ValueError):
            mixed.source_faces([('A',style,30,50)],[('A','/F1',12,(0,0,0),32,50)],page,{})
