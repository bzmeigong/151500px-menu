import copy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from pypdf import PdfReader

from backend import point_text_pdf


def point_source():
    text = '中文 A\r中文 A'
    style = dict(fontPostScriptName='MicrosoftYaHei', fontAvailable=True, fill=True, ligature=True,
                 horizontalScale=100, verticalScale=100, baseline='normal', fontCaps='normal',
                 otbaseline='normal', figureStyle='normal', strikethrough='strikethroughOff', underline='underlineOff',
                 autoKern='metricsKern', leftAki=-1, rightAki=-1, dirOverride='dirOverrideDefault',
                 japaneseAlternate='defaultForm', autoLeading=True, size={'_unit':'pointsUnit','_value':12},
                 color={'_obj':'RGBColor','red':0,'grain':0,'blue':0})
    raw = {'textKey':text, 'orientation':{'_value':'horizontal'}, 'textShape':[{'char':{'_value':'paint'}}],
           'textClickPoint':{k:{'_unit':'percentUnit','_value':20} for k in ('horizontal','vertical')},
           'textStyleRange':[{'from':0,'to':len(text)+1,'textStyle':style}],
           'paragraphStyleRange':[{'from':0,'to':len(text)+1,'paragraphStyle':{
               'align':{'_value':'left'},'directionType':{'_value':'dirLeftToRight'},'autoLeadingPercentage':1.5}}]}
    return {'schema':1,'canvas':{'width':500,'height':400,'resolution':300,'mode':'RGB','depth':8,
                                'profile':'sRGB IEC61966-2.1'},'layer':{'text':raw}}


class PointTextPdfTests(unittest.TestCase):
    def test_point_coordinates_leading_previous_frame_and_atomic_output(self):
        model = point_source()
        outline = dict(bounds=[0,20,80,70],advance=84,baseline=90,path='0 20 m 80 20 l 80 90 l h f')
        stages = []
        with tempfile.TemporaryDirectory() as folder, patch.object(point_text_pdf,'_glyphs',return_value=[outline]) as glyphs:
            path = Path(folder)/'text.pdf'
            plan = point_text_pdf.layout(model)
            self.assertEqual(point_text_pdf.render(model,plan,path,progress=stages.append),[98,43,142,157])
            glyphs.assert_called_once_with(['中文 A'],text_family='Microsoft YaHei')
            self.assertEqual(stages[-1],'文字已排版 2/2 行')
            reader = PdfReader(path)
            self.assertEqual(len(reader.pages),1)
            self.assertAlmostEqual(float(reader.pages[0].mediabox.width),44*72/300)
            self.assertEqual(reader.pages[0].get_contents().get_data().count(b'h f'),2)
            previous = [80,20,200,200]
            self.assertEqual(point_text_pdf.render(model,plan,Path(folder)/'edit.pdf',previous),previous)
            with self.assertRaises(FileExistsError):
                point_text_pdf.render(model,plan,path)

    def test_unavailable_glyph_leaves_no_partial_pdf(self):
        model = point_source()
        with tempfile.TemporaryDirectory() as folder, patch.object(point_text_pdf,'_glyphs',return_value=None):
            path = Path(folder)/'text.pdf'
            self.assertIsNone(point_text_pdf.render(model,point_text_pdf.layout(model),path))
            self.assertFalse(path.exists())

    def test_rich_styles_boxes_warp_and_unverified_fonts_keep_host_composition(self):
        for override in ({'tracking':20},{'syntheticBold':True},{'fontPostScriptName':'PrivateFont'},
                         {'futureTypographyFeature':1}):
            model = point_source()
            model['layer']['text']['textStyleRange'][0]['textStyle'].update(override)
            self.assertIsNone(point_text_pdf.layout(model))
        for override in ({'textKey':'مرحبا'},{'textKey':'😀'},{'textShape':[{'char':{'_value':'box'}}]},
                         {'transform':{'xy':.25}},{'warp':{'warpStyle':{'_value':'warpArc'}}}):
            model = point_source()
            model['layer']['text'].update(override)
            self.assertIsNone(point_text_pdf.layout(model))
        model = point_source()
        rows = model['layer']['text']['textStyleRange']
        second = copy.deepcopy(rows[0])
        second['textStyle']['size']['_value'] = 30
        rows.append(second)
        self.assertIsNone(point_text_pdf.layout(model))
