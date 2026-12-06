import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from pypdf import PdfReader

from backend import table_pdf, text_object


class TablePdfTests(unittest.TestCase):
    def test_asymmetric_spacing_and_text_style_round_trip_as_separate_cells(self):
        style = {'margin_sides': [6, 10, 12, 20], 'padding_sides': [4, 8, 14, 12],
                 'font_family': 'Arial', 'font_size': 20, 'text_color': [255, 0, 128]}
        model = {'schema': 3, 'canvas': {'width': 200, 'height': 80, 'resolution': 72,
                 'mode': 'RGB', 'depth': 8, 'profile': 'sRGB IEC61966-2.1'},
                 'table': [['A', '']], 'align': 'left', 'style': style}
        self.assertEqual(text_object.read(text_object.write('', model)), model)
        glyph = {'bounds': [0, 0, 10, 10], 'path': '0 0 10 10 re f'}
        with tempfile.TemporaryDirectory() as folder, patch.object(table_pdf, '_glyphs', return_value=[glyph]) as shape:
            path = Path(folder) / 'separated.pdf'
            table_pdf.render(model, path)
            shape.assert_called_once_with(['A'], text_family='Arial')
            content = PdfReader(path).pages[0].get_contents().get_data()
            self.assertIn(b'20.5 6.5 69 61 re S', content)
            self.assertIn(b'120.5 6.5 69 61 re S', content)
            self.assertNotIn(b'99.5 0 1 80 re f', content)
            self.assertIn(b'q 1 0 0.501961 rg 0.2 0 0 0.2 32 10 cm /C0 Do Q', content)

    def test_zero_top_padding_and_explicit_vertical_alignment(self):
        model = {'schema': 3, 'canvas': {'width': 100, 'height': 60, 'resolution': 72,
                 'mode': 'RGB', 'depth': 8, 'profile': 'sRGB IEC61966-2.1'},
                 'table': [['A']], 'style': {'padding_sides': [0, 0, 0, 0], 'font_size': 20}}
        glyph = {'bounds': [0, 0, 10, 10], 'path': '0 0 10 10 re f'}
        with tempfile.TemporaryDirectory() as folder, patch.object(table_pdf, '_glyphs', return_value=[glyph]):
            for align, y in (('top', 1), ('center', 29), ('bottom', 57)):
                with self.subTest(align=align):
                    model['style']['vertical_align'] = align
                    self.assertEqual(text_object.read(text_object.write('', model)), model)
                    path = Path(folder) / (align + '.pdf')
                    table_pdf.render(model, path)
                    self.assertIn(f'0.2 0 0 0.2 1 {y} cm /C0 Do Q'.encode(),
                                  PdfReader(path).pages[0].get_contents().get_data())

    def test_spacing_modes_and_oversized_values(self):
        self.assertEqual(text_object.table_style({'padding': 0, 'margin': 0}, 2), {'padding': 0, 'margin': 0})
        for style in ({'padding': 1, 'padding_sides': [0] * 4}, {'margin_sides': [0, 0, 0]},
                      {'margin_sides': [0, 0, -1, 0]}, {'margin': True}, {'font_size': 0}):
            with self.subTest(style=style), self.assertRaises(ValueError):
                text_object.table_style(style, 2)
        margin, padding, _ = table_pdf._cell_insets({'margin': 15000, 'padding_sides': [0, 15000, 5000, 0]},
                                                   100, 40, 1, 1, False)
        self.assertEqual(margin, (16, 40, 16, 40))
        self.assertLess(padding[1] + padding[3], 20)
        self.assertLess(padding[0] + padding[2], 8)

    def test_page_size_layout_progress_and_repeated_cell_outline(self):
        model={'schema':3,'canvas':{'width':401,'height':186,'resolution':300,'mode':'RGB',
               'depth':8,'profile':'sRGB IEC61966-2.1'},'table':[['中文','\u200b\u3000\ufeff'],['中文','中文']],
               'align':'right','style':{'mode':'tags','weights':[1,2],'radius':7,'fill':[21,22,23]}}
        glyph={'bounds':[-2,5,10,15],'path':'-2 5 10 15 re f'}
        with tempfile.TemporaryDirectory() as folder, patch.object(table_pdf,'_glyphs',return_value=[glyph]) as shape:
            path=Path(folder)/'table.pdf'
            stages=[]
            table_pdf.render(model,path,stages.append)
            shape.assert_called_once_with(['中文'])
            self.assertEqual(stages[-2:],['表格已排版 1/2 行','表格已排版 2/2 行'])
            data=path.read_bytes()
            pdf=PdfReader(path)
            self.assertEqual(len(pdf.pages),1)
            page=pdf.pages[0]
            self.assertAlmostEqual(float(page.mediabox.width),96.24)
            self.assertAlmostEqual(float(page.mediabox.height),44.64)
            self.assertEqual(len(page['/Resources']['/XObject']),1)
            self.assertEqual(page.get_contents().get_data().count(b'/C0 Do'),3)
            with self.assertRaises(FileExistsError):
                table_pdf.render(model,path)
            self.assertEqual(path.read_bytes(),data)

    def test_warm_cache_requests_only_missing_cells_and_keeps_font_modes_separate(self):
        shapes=[{'path':'first'},{'path':'second'}]
        with patch.dict(table_pdf._glyph_cache,{},clear=True), patch.object(table_pdf,'_worker_glyphs',side_effect=[[shapes[0]], [shapes[1]], [shapes[0]]]) as native:
            first=table_pdf._glyphs(['𠀀','𠀀'])
            second=table_pdf._glyphs(['𠀀','new'])
            styled=table_pdf._glyphs(['𠀀'],text_family='Microsoft YaHei')
            self.assertEqual(first,[shapes[0],shapes[0]])
            self.assertEqual(second,shapes)
            self.assertEqual(styled,[shapes[0]])
            self.assertEqual([call.args[1:] for call in native.call_args_list],
                             [(['𠀀'],None),(['new'],None),(['𠀀'],'Microsoft YaHei')])
