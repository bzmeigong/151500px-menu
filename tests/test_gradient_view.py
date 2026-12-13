from types import SimpleNamespace
import unittest

from backend.uxp_bridge import gradient_view_candidate


class GradientViewTests(unittest.TestCase):
    def test_host_and_target_fences(self):
        heartbeat = dict(photoshop_version='24.0.1', probe_version='0.3.220',
                         document_redraw_available=False, legacy_preview_available=True)
        view = dict(matrix=[2, 0, 0, 2, -50, 25], document=[600, 450])
        preview = SimpleNamespace(gradient_overlay=True, gradient_view=view)
        paint = {'fill': {'kind': 'gradient'}}
        self.assertTrue(gradient_view_candidate(heartbeat, preview, paint))
        for change in [dict(photoshop_version='24.1.0'), dict(probe_version='0.3.219'),
                       dict(legacy_preview_available=False), dict(document_redraw_available=True)]:
            self.assertFalse(gradient_view_candidate({**heartbeat, **change}, preview, paint))
        for bad in [dict(mask_batch=True, **paint), {'fill': {'kind': 'solid'}}]:
            self.assertFalse(gradient_view_candidate(heartbeat, preview, bad))
        for invalid in [None, {}, dict(view, matrix=[0, 1, -1, 0, 0, 0]),
                        dict(view, matrix=[1, 0, 0, 2, 0, 0]), dict(view, document=[4096, 4096])]:
            preview.gradient_view = invalid
            self.assertFalse(gradient_view_candidate(heartbeat, preview, paint))
        preview.gradient_view = view
        preview.gradient_overlay = False
        self.assertFalse(gradient_view_candidate(heartbeat, preview, paint))
