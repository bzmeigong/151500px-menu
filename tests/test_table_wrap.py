import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from pypdf import PdfReader

from backend import table_pdf, text_object


class TableWrapTests(unittest.TestCase):
    @staticmethod
    def model(dpi=72):
        density = dpi/72
        return {'schema': 3, 'canvas': {'width': round(120*density), 'height': round(96*density),
                'resolution': dpi, 'mode': 'RGB', 'depth': 8, 'profile': 'sRGB IEC61966-2.1'},
                'table': [['首行字宽变窄后自动折行'], ['A']],
                'style': {'wrap': True, 'font_size': 10, 'header': True, 'header_bold': True,
                          'header_fill': [255, 0, 0], 'alternate_fill': [0, 255, 0],
                          'border_style': 'horizontal', 'alignments': ['center'], 'padding': 0}}

    @staticmethod
    def outline(lines=1):
        height = lines*120
        return {'bounds': [0, 0, 25, height], 'path': '0 0 m\n25 0 l\n25 10 l\nh\nf\n',
                'height': height, 'line_count': lines, 'advance': 25, 'baseline': 85}

    def request(self, payload, *, missing_ok):
        self.assertTrue(missing_ok)
        return [self.outline(3 if len(cell)>1 else 1) for cell in payload['cells']]

    def test_content_changes_row_height_and_rule_positions_at_two_dpis(self):
        for dpi in (72, 300):
            with self.subTest(dpi=dpi), tempfile.TemporaryDirectory() as folder, \
                    patch.dict(table_pdf._glyph_cache, {}, clear=True), \
                    patch.object(table_pdf, '_request_outlines', side_effect=self.request) as shaper:
                model = self.model(dpi)
                preview, output = (Path(folder)/name for name in ('preview.pdf', 'output.pdf'))
                table_pdf.render(model, preview)
                table_pdf.render(model, output)
                page = PdfReader(output).pages[0]
                content = page.get_contents().get_data()
                self.assertEqual(content, PdfReader(preview).pages[0].get_contents().get_data())
                self.assertEqual(float(page.mediabox.height), 96)
                density = dpi/72
                self.assertIn((table_pdf._op(0,59.5*density,120*density,density,'re f')+'\n').encode(), content)
                self.assertIn((table_pdf._op(0,0,120*density,60*density,'re f')+'\n').encode(), content)
                self.assertIn((table_pdf._op(0,60*density,120*density,36*density,'re f')+'\n').encode(), content)
                self.assertEqual(content.count(b' Do Q'), 2)
                self.assertEqual(shaper.call_count, 2)
                for call, bold in zip(shaper.call_args_list, (False,True), strict=True):
                    payload = call.args[0]
                    self.assertEqual(payload.get('bold',False),bold)
                    self.assertEqual(payload['wraps'][0]['align'],'center')
                    self.assertAlmostEqual(payload['wraps'][0]['width'],1180)
                self.assertEqual(text_object.read(text_object.write('', model)), model)

    def test_missing_directwrite_never_silently_rebreaks_with_wpf(self):
        with tempfile.TemporaryDirectory() as folder, patch.dict(table_pdf._glyph_cache, {}, clear=True), \
                patch.object(table_pdf, '_request_outlines', return_value=None), \
                patch.object(table_pdf, '_request_wpf') as fallback:
            pdf = Path(folder)/'table.pdf'
            with self.assertRaisesRegex(ValueError,'自动换行'):
                table_pdf.render(self.model(),pdf)
            fallback.assert_not_called()
            self.assertFalse(pdf.exists())

    def test_content_exceeding_the_frame_is_rejected_before_writing(self):
        with tempfile.TemporaryDirectory() as folder, patch.dict(table_pdf._glyph_cache, {}, clear=True), \
                patch.object(table_pdf,'_request_outlines',return_value=[self.outline(12)]):
            pdf = Path(folder)/'table.pdf'
            with self.assertRaisesRegex(ValueError,'表格高度'):
                table_pdf.render(self.model(),pdf)
            self.assertFalse(pdf.exists())

    def test_wrap_flag_and_worker_acknowledgement_are_strict(self):
        with self.assertRaisesRegex(ValueError,'自动换行'):
            text_object.table_style({'wrap': 1},1)
        payload = {'cells': ['A'], 'family': None, 'wraps': [{'width': 1180, 'align': 'left'}]}
        reply = {'status': 0, 'outlines': [self.outline()]}
        with self.assertRaisesRegex(ValueError,'未确认'):
            table_pdf._read_glyph_response(json.dumps(reply),payload,missing_ok=True)
        reply['wraps'] = True
        self.assertEqual(table_pdf._read_glyph_response(json.dumps(reply),payload,missing_ok=True), reply['outlines'])
        reply['outlines'][0]['height'] = -1
        with self.assertRaisesRegex(ValueError,'行度量'):
            table_pdf._read_glyph_response(json.dumps(reply),payload,missing_ok=True)

    def test_no_opt_in_uses_original_manual_line_path(self):
        model = self.model()
        model['style']['wrap'] = False
        model['table'] = [['A\nB'], ['C']]
        with tempfile.TemporaryDirectory() as folder, patch.object(table_pdf, '_wrapped_outlines') as wrap, \
                patch.object(table_pdf, '_glyphs', side_effect=lambda cells, **kwargs: [self.outline()]*len(cells)):
            table_pdf.render(model,Path(folder)/'legacy.pdf')
        wrap.assert_not_called()


if __name__=='__main__':
    unittest.main()
