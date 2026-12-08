import unittest
from unittest.mock import patch

from backend import table_pdf, text_object


class TableCellFillsTests(unittest.TestCase):
    def _model(self, style=None):
        model = {
            'schema': 3,
            'canvas': {'width': 800, 'height': 600, 'resolution': 72, 'mode': 'RGB', 'depth': 8, 'profile': 'sRGB'},
            'table': [['A1', 'B1'], ['A2', 'B2']],
            'align': 'left',
        }
        if style is not None:
            model['style'] = style
        return model

    def test_cell_fills_schema_validation_and_legacy_compatibility(self):
        # Legacy schema without cell_fills stays valid and omits cell_fills
        raw_legacy = text_object.source(self._model({'fill': [255, 255, 255]}))
        self.assertNotIn(b'cell_fills', raw_legacy)

        # Valid sparse per-cell fills
        valid = self._model({'fill': [255, 255, 255], 'cell_fills': {'0,1': [255, 240, 184], '1,0': [20, 30, 40]}})
        raw = text_object.source(valid)
        self.assertIn(b'cell_fills', raw)

        # Reject out-of-bounds, bad coordinate formats, bad colors
        for bad in (
            {'2,0': [1, 2, 3]},
            {'0,2': [1, 2, 3]},
            {'01,0': [1, 2, 3]},
            {'bad': [1, 2, 3]},
            {'0,0': [256, 0, 0]},
            {'0,0': [1, 2]},
            {'0,0': 'red'},
            'not-a-dict',
        ):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                text_object.table_style({'cell_fills': bad}, columns=2, rows=2)

    def test_table_pdf_renders_per_cell_fills_in_grid_and_separated_modes_with_contrast(self):
        fake_outline = {'bounds': [0.0, 0.0, 10.0, 10.0], 'path': '0 0 10 10 re f', 'baseline': 8.0, 'advance': 10.0}
        def fake_outlines(rows, family, bold_header):
            seen = {}
            for r, row in enumerate(rows):
                for v in row:
                    seen[(v, r == 0 and bold_header)] = fake_outline
            return list(seen.items())

        with patch('backend.table_pdf._table_outlines', side_effect=fake_outlines):
            import tempfile
            from pathlib import Path
            with tempfile.TemporaryDirectory() as td:
                # Grid mode: cell (1,0) has dark fill [10,20,30] -> auto white text ink ("1 g")
                grid_model = self._model({
                    'fill': [255, 255, 255],
                    'cell_fills': {'1,0': [10, 20, 30], '0,1': [255, 240, 180]},
                })
                layout_grid = table_pdf._compose(grid_model)
                ops_grid = '\n'.join(layout_grid.commands)
                self.assertIn('0.039216 0.078431 0.117647 rg', ops_grid)
                self.assertIn('1 0.941176 0.705882 rg', ops_grid)
                self.assertIn('1 g', ops_grid)
                grid_pdf = Path(td) / 'grid.pdf'
                table_pdf.render(grid_model, grid_pdf)
                self.assertTrue(grid_pdf.read_bytes().startswith(b'%PDF-'))

                # Separated / tags mode: per-cell fill overrides row fill cleanly
                sep_model = self._model({
                    'mode': 'tags',
                    'margin': 6,
                    'radius': 8,
                    'fill': [240, 240, 240],
                    'cell_fills': {'0,0': [12, 24, 36]},
                })
                layout_sep = table_pdf._compose(sep_model)
                ops_sep = '\n'.join(layout_sep.commands)
                self.assertIn('0.047059 0.094118 0.141176 rg', ops_sep)
                self.assertIn('1 g', ops_sep)
                sep_pdf = Path(td) / 'sep.pdf'
                table_pdf.render(sep_model, sep_pdf)
                self.assertTrue(sep_pdf.read_bytes().startswith(b'%PDF-'))


if __name__ == '__main__':
    unittest.main()
