import re
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from pypdf import PdfReader

from backend import table_pdf, text_object


class TableMultilineTests(unittest.TestCase):
    @staticmethod
    def model(rows, style=None):
        return {'schema': 3, 'canvas': {'width': 124, 'height': 96, 'resolution': 72,
                'mode': 'RGB', 'depth': 8, 'profile': 'sRGB IEC61966-2.1'},
                'table': rows, 'style': style or {}}

    @staticmethod
    def glyphs(cells, **_kwargs):
        return [{'bounds': [0, 0, 18 if value == 'Top' else 24, 10], 'baseline': 80,
                 'advance': 18 if value == 'Top' else 24, 'path': '0 0 18 10 re f'} for value in cells]

    def draw(self, model):
        with tempfile.TemporaryDirectory() as folder, patch.object(table_pdf, '_glyphs', side_effect=self.glyphs) as glyphs:
            path = Path(folder) / 'table.pdf'
            table_pdf.render(model,path)
            page = PdfReader(path).pages[0]
            return page.get_contents().get_data().decode('ascii'),glyphs

    def test_blank_middle_and_trailing_lines_reserve_space_in_the_pdf(self):
        for alignment, positions in (('top', [.5, 24.5]), ('center', [24.5, 48.5]), ('bottom', [48.5, 72.5])):
            with self.subTest(alignment=alignment):
                model = self.model([['Top\n\nBottom\n']], {'font_size': 10, 'border_style': 'none',
                     'vertical_align': alignment, 'padding': 0, 'alignments': ['center']})
                content,glyphs = self.draw(model)
                glyphs.assert_called_once_with(['Top', 'Bottom'])
                matrices = re.findall(r'0\.1 0 0 0\.1 ([-.\d]+) ([-.\d]+) cm /C\d+ Do Q', content)
                self.assertEqual([float(matrix[0]) for matrix in matrices],[61.1,60.8])
                self.assertEqual([float(matrix[1]) for matrix in matrices],positions)
                self.assertEqual(text_object.read(text_object.write('',model)),model)

    def test_too_many_distinct_lines_are_batched_without_changing_cell_data(self):
        rows = [[ '\n'.join(str(r * 32 + line) for line in range(32)) ] for r in range(4)]
        content,glyphs = self.draw(self.model(rows))
        self.assertEqual([len(call.args[0]) for call in glyphs.call_args_list], [96,32])
        self.assertEqual(content.count(' Do Q'), 128)
        self.assertTrue(all(len(row[0])<=128 for row in rows))

    def test_maximum_grid_round_trips_schema_three_and_batches_pdf_glyphs(self):
        rows = [[f'R{row}C{column}' for column in range(12)] for row in range(24)]
        rows[-1][-1] += '\nLast line'
        model = self.model(rows, {'weights': list(range(1,13)), 'alignments': ['left']*12})
        model['canvas'].update(width=1200, height=960)
        self.assertEqual(text_object.read(text_object.write('',model)),model)
        content,glyphs = self.draw(model)
        self.assertEqual([len(call.args[0]) for call in glyphs.call_args_list], [96,96,96,1])
        self.assertEqual(content.count(' Do Q'), 24*12+1)
        for overflow in (rows+[rows[0]], [row+['Extra'] for row in rows], rows[:-1]+[rows[-1][:-1]]):
            with self.assertRaises(ValueError):
                text_object.source({**model,'table':overflow})

    def test_blank_lines_do_not_create_tag_fill_or_outline_in_an_empty_cell(self):
        content,glyphs = self.draw(self.model([['\n\n', '文字\n更多']], {'mode':'tags','fill':[0,255,0]}))
        glyphs.assert_called_once_with(['文字','更多'])
        self.assertEqual(content.count('0 1 0 rg'),1)
        self.assertEqual(content.count(' re S'),1)
        self.assertEqual(content.count(' Do Q'),2)


if __name__=='__main__':
    unittest.main()
