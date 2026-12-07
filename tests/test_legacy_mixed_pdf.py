import io
from pathlib import Path
from unittest import TestCase
from unittest.mock import patch

from pypdf import PdfReader
from pypdf.generic import DecodedStreamObject, NameObject
from backend import legacy_mixed_pdf as mixed
from tests.test_legacy_list_pdf import pdf


class HistoricalMixedListTests(TestCase):
    def test_pdfl_source_color_uses_its_exact_three_decimal_encoding(self):
        planned=tuple(value/255 for value in (140,30,100))
        published=(.549,.1176,.3922)
        embedded=(.549,.118,.392)
        self.assertTrue(mixed.source_color_matches(planned,published,False))
        self.assertTrue(mixed.source_color_matches(planned,embedded,True))
        self.assertFalse(mixed.source_color_matches(planned,embedded,False))
        self.assertFalse(mixed.source_color_matches(planned,(.549,.119,.392),True))
        self.assertFalse(mixed.source_color_matches((140/255,31/255,100/255),embedded,True))

    def test_point_text_nonlist_whitespace_and_tracking_keep_authored_content(self):
        import json
        model=json.loads((Path(__file__).resolve().parents[1]/'tools/fixtures/list-v1-mixed/72/source.json').read_bytes())
        model['layer']['xmp']=''
        raw=model['layer']['text'];raw['textShape'][0]['char']['_value']='paint'
        raw['textKey']=raw['textKey'].replace('\t',' ')
        raw['textStyleRange'][0]['textStyle']['tracking']=35
        paragraphs=mixed.rows(model)
        self.assertEqual(''.join(span.text for span in paragraphs[-1][2]),'    1. 缩进后的项目')
        self.assertEqual(paragraphs[0][1].text,'')
        self.assertAlmostEqual(paragraphs[0][2][0].style.tracking,20*96/72*.035)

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

    def test_empty_paragraph_keeps_its_strut_and_bullets_use_symbol_font(self):
        from tests.test_text_object import SOURCE
        from tests.test_text_list import OPTIONS
        from backend import text_list
        from copy import deepcopy
        model=deepcopy(SOURCE)
        raw=model['layer']['text'];value='•\t正文\r\r    ◦\t子项'
        model['layer']['xmp']=text_list.write('',OPTIONS)
        raw.update(textKey=value,orientation={'_value':'horizontal'},warp={'warpStyle':{'_value':'warpNone'}},
            textShape=[{'char':{'_value':'box'}}],paragraphStyleRange=[],textStyleRange=[{
                'from':0,'to':len(value)+1,'textStyle':{'fontPostScriptName':'Body','size':{'_value':20,'_unit':'pointsUnit'}}}])
        at=0
        for line in value.split('\r'):
            raw['paragraphStyleRange'].append({'from':at,'to':at+len(line)+1,'paragraphStyle':{}})
            at+=len(line)+1
        groups=mixed.rows(model)
        self.assertEqual([g[1].text for g in groups],['•','','◦'])
        self.assertEqual([g[0] for g in groups],[0,0,1])
        self.assertEqual(groups[0][1].style.font,'SegoeUISymbol')
        self.assertEqual(groups[1][2][0].text,'')
        self.assertEqual(groups[1][2][0].style.font,'Body')

    def test_synthetic_glyphs_keep_original_outline_and_require_covered_characters(self):
        page=PdfReader(io.BytesIO(pdf())).pages[0]
        font_key=next(iter(page['/Resources']['/Font']))
        style=mixed.Style('Test',16,20,(0,0,0),bold=True,italic=True)
        faces={'Test':{'truetype':False,'glyphs':{}}}
        original=page['/Resources']['/Font'][font_key]['/CharProcs']['/letter'].get_data()
        data=mixed.write_page(page,[('A',style,10,20)],faces,{('Test',True):font_key})
        edited=PdfReader(io.BytesIO(data)).pages[0]
        self.assertEqual(edited['/Resources']['/Font']['/L0']['/CharProcs']['/letter'].get_data(),original)
        self.assertEqual(mixed.read_page(data)[1][0][-1],.25)
        with self.assertRaises(ValueError):
            mixed.write_page(page,[('Z',style,10,20)],faces,{('Test',True):font_key})

    def test_reflow_preserves_the_published_page_clip_and_font_stem_width(self):
        path = Path(__file__).resolve().parents[1] / 'tools/fixtures/list-v1-mixed/72/embedded.pdf'
        page = PdfReader(path).pages[0]
        fonts = page['/Resources']['/Font']
        font_key = next(key for key in fonts if fonts[key]['/Subtype'] == '/Type0')
        descriptor = fonts[font_key]['/DescendantFonts'][0].get_object()['/FontDescriptor']
        style = mixed.Style('MicrosoftYaHei', 20, 24, (0, 0, 0))
        face = {'truetype': True, 'font': style.font, 'glyphs': {str(ord('文')): {'width': 1000}},
                'verified_subset': descriptor['/FontFile2'].get_data(), 'em': 2048,
                'ascent': 2167, 'descent': 536, 'cap_height': 1549}
        data = mixed.write_page(page, [('文', style, 10, 20)], {style.font: face}, {(style.font, False): font_key})
        output, glyphs = mixed.read_page(data)
        font = output['/Resources']['/Font']['/L0']['/DescendantFonts'][0].get_object()['/FontDescriptor']
        self.assertEqual(font['/StemV'], descriptor['/StemV'])
        ops = output.get_contents().operations
        self.assertEqual([op for _, op in ops[:6]], [b'q', b'cm', b're', b'W*', b'n', b'cm'])
        _, _, clip_width, clip_height = ops[2][0]
        self.assertAlmostEqual(float(clip_width) * float(ops[1][0][0]), float(page.mediabox.width))
        self.assertAlmostEqual(float(clip_height) * float(ops[1][0][0]), float(page.mediabox.height))
        self.assertEqual([glyph[0] for glyph in glyphs], ['文'])

    def test_authored_latin_clusters_are_line_break_units(self):
        self.assertEqual(mixed.latin_clusters('Cafe\u0301 a\u0300'),['C','a','f','e\u0301',' ','a\u0300'])
        self.assertEqual(mixed.display('〈e\u0301〉'),'〈é〉')
        for unsupported in ('\u0301a','e\u0301\u0301','x\u0301','中\u0301'):
            with self.subTest(text=unsupported),self.assertRaises(ValueError):
                mixed.latin_clusters(unsupported)
        face=mixed.Style('Example',12,14,(0,0,0))
        cells=[mixed.Cell(c,10,face) for c in mixed.latin_clusters('e\u0301 中')]
        with patch.object(mixed,'line_breaks',return_value={2,3}) as breaks:
            lines=mixed.wrap(cells,20)
        breaks.assert_called_once_with('é 中')
        self.assertEqual([[v.ch for v in line] for line in lines],[['e\u0301',' '],['中']])

    def test_marked_pdf_cluster_requires_exactly_one_matching_drawn_glyph(self):
        from pypdf import PdfWriter
        from pypdf.generic import ByteStringObject, ContentStream, TextStringObject
        for logical,count in [('e\u0301',1),('a\u0301',1),('e\u0301',2)]:
            reader=PdfReader(io.BytesIO(pdf()))
            writer=PdfWriter(clone_from=reader);page=writer.pages[0]
            f=next(iter(page['/Resources']['/Font'].values())).get_object()
            chars=f['/ToUnicode'];replacement=DecodedStreamObject()
            replacement.set_data(chars.get_data().replace(b'<0041>',b'<00E9>'))
            f[NameObject('/ToUnicode')]=writer._add_object(replacement)
            content=ContentStream(page.get_contents(),writer)
            ops=content.operations
            i=next(i for i,(_,op) in enumerate(ops) if op==b'Tj')
            args=[ByteStringObject(bytes([5]))];op=b'Tj';props=mixed.DictionaryObject({NameObject('/ActualText'):TextStringObject(logical)})
            ops[i:i+1]=[([NameObject('/Span'),props],b'BDC')]+[(args,op)]*count+[([],b'EMC')]
            content.operations=ops;page.replace_contents(content)
            data=io.BytesIO();writer.write(data)
            if logical=='e\u0301' and count==1:
                self.assertEqual(mixed.read_page(data.getvalue())[1][0][0],logical)
            else:
                with self.assertRaises(ValueError):mixed.read_page(data.getvalue())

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
            mixed.source_faces([('A',style,30,50)],[('A','/F1',12,(0,0,0),32,50,0)],page,{})
