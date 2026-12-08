import json
import tempfile
import unittest
from dataclasses import replace
from pathlib import Path
from unittest.mock import AsyncMock, Mock, patch

from pypdf import PdfReader

from backend import table_pdf, text_object
from backend.text_tools import TextTools


class TableLayoutProtocolTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.tools=TextTools(Mock())
        self.tools.available=Mock()
        self.tools.snapshot={'revision':'table-revision','table_only':True,'table_document':[600,400,72],
                             'table_color_profile':'sRGB IEC61966-2.1'}
        self.tools._apply=AsyncMock(return_value={'message':'worked'})
        self.args={'revision':'table-revision','cells':[['标题\n两行'],['尾']],
                   'layout':{'width':120,'height':96,'align':'center'},'position':[.2,.4],
                   'style':{'wrap':True,'font_size':10,'padding':0,'border_style':'horizontal'}}
        glyphs=patch.dict(table_pdf._glyph_cache,{},clear=True)
        worker=patch.object(table_pdf,'_request_outlines',side_effect=self.outlines)
        glyphs.start()
        self.worker=worker.start()
        self.addCleanup(glyphs.stop)
        self.addCleanup(worker.stop)

    @staticmethod
    def outlines(payload, *, missing_ok):
        result=[]
        for cell in payload['cells']:
            lines=cell.count('\n')+1
            result.append({'bounds':[4,-1,26,120*lines+1],'advance':26,'baseline':85,
                           'line_count':lines,'height':120*lines,
                           'path':'4 -1 m\n30 10 l\n30 27 l\nh\nf\n'})
        return result

    async def test_preview_and_export_replay_the_same_paths_and_geometry(self):
        response=await self.tools.table_layout(self.args)
        self.tools._apply.assert_not_called()
        self.assertEqual(response['revision'],self.args['revision'])
        self.assertEqual(response['layout']['cells'][0][0]['lines'],2)
        self.assertEqual(response['layout']['cells'][1][0]['lines'],1)
        self.assertGreater(response['layout']['row_edges'][1],48)
        self.assertEqual(response['layout']['row_edges'][-1],96)
        self.assertEqual(response['layout']['column_edges'],(0,120))
        json.dumps(response,allow_nan=False)
        self.assertEqual(self.worker.call_count,1)
        self.worker.side_effect=RuntimeError('fonts changed after preview')
        await self.tools.table({**self.args,'layout_id':response['layout_id']})
        compiled=self.tools._apply.await_args.kwargs['table_layout']
        self.assertEqual(compiled.preview(),response['layout'])
        model=self.tools._table_layout_model(self.tools.snapshot,self.args)
        with tempfile.TemporaryDirectory() as folder:
            pdf=Path(folder)/'actual.pdf'
            table_pdf.render(model,pdf,table_layout=compiled)
            page=PdfReader(pdf).pages[0]
            paint=page.get_contents().get_data().decode('ascii').splitlines()
            self.assertEqual(paint[1:],list(response['layout']['commands']))
            for form in response['layout']['forms']:
                self.assertEqual(page['/Resources']['/XObject'][form['name']].get_data().decode('ascii'),form['path'])
            changed=Path(folder)/'wrong.pdf'
            model['canvas']['profile']='Adobe RGB (1998)'
            with self.assertRaisesRegex(ValueError,'不一致'):
                table_pdf.render(model,changed,table_layout=compiled)
            self.assertFalse(changed.exists())
        self.assertEqual(self.worker.call_count,1)
        with self.assertRaisesRegex(ValueError,'最新预览'):
            await self.tools.table({**self.args,'layout_id':response['layout_id']})

    async def test_native_preview_and_pdf_share_the_frozen_outline_and_clips(self):
        args={**self.args,'preview_renderer':'direct2d'}
        response=await self.tools.table_layout(args)
        drawing=response['layout']['drawing']
        paths=drawing['paths']
        glyphs=[paint for paint in drawing['draws'] if len(paint['clip'])==2]
        self.assertEqual(len(glyphs),2)
        for paint in glyphs:
            self.assertEqual(paths[paint['path']]['segments'],
                             (('m',4.,-1.),('l',30.,10.),('l',30.,27.),('h',)))
            self.assertEqual(paint['at'][0],.1)
            self.assertEqual(paint['clip'][0][1],(1.,0.,0.))
            self.assertEqual(paint['clip'][1][1],paint['at'])
        await self.tools.table({**self.args,'layout_id':response['layout_id']})
        compiled=self.tools._apply.await_args.kwargs['table_layout']
        self.assertEqual(compiled.preview(renderer='direct2d'),response['layout'])
        self.assertEqual(self.worker.call_count,1)

    async def test_custom_row_heights_are_bound_to_the_exact_native_preview_and_pdf(self):
        args={**self.args,'preview_renderer':'direct2d'}
        original=await self.tools.table_layout(args)
        new_style={**args['style'],'row_weights':[1,3]}
        custom={**args,'style':new_style}
        preview=await self.tools.table_layout(custom)
        old,layout=original['layout'],preview['layout']
        self.assertEqual(layout['row_extra'],old['row_extra'])
        self.assertAlmostEqual(layout['row_edges'][1],old['row_edges'][1]-.25*layout['row_extra'])
        self.assertEqual(layout['column_edges'],old['column_edges'])
        self.assertEqual(layout['row_edges'][-1],96)
        self.assertEqual([row[0]['lines'] for row in layout['cells']],[2,1])
        self.assertNotEqual(old['drawing'],layout['drawing'])
        self.tools._apply.assert_not_called()
        args.pop('preview_renderer')
        for mismatch in ({**args,'layout_id':preview['layout_id']},
                         {**args,'style':new_style,'layout_id':original['layout_id']}):
            with self.assertRaisesRegex(ValueError,'最新预览'):
                await self.tools.table(mismatch)
        self.tools._apply.assert_not_called()
        await self.tools.table({**args,'style':new_style,'layout_id':preview['layout_id']})
        compiled=self.tools._apply.await_args.kwargs['table_layout']
        self.assertEqual(compiled.preview(renderer='direct2d'),layout)
        model=self.tools._table_layout_model(self.tools.snapshot,{**args,'style':new_style})
        self.assertEqual(text_object.read(text_object.write('',model)),model)
        with tempfile.TemporaryDirectory() as folder:
            pdf=Path(folder)/'table.pdf'
            table_pdf.render(model,pdf,table_layout=compiled)
            content=PdfReader(pdf).pages[0].get_contents().get_data().decode('ascii').splitlines()
            self.assertEqual(content[1:],list(compiled.preview()['commands']))
            model['style']={**new_style,'row_weights':[3,1]}
            rejected=Path(folder)/'wrong.pdf'
            with self.assertRaisesRegex(ValueError,'不一致'):
                table_pdf.render(model,rejected,table_layout=compiled)
            self.assertFalse(rejected.exists())
        self.assertEqual(self.worker.call_count,1,'Only different break widths or text need new shaping')

    async def test_maximum_grid_fits_the_native_preview_and_preserves_the_commit_ticket(self):
        self.tools.snapshot['table_document']=[1400,1100,72]
        cells=[[f'{row}:{column}' for column in range(12)] for row in range(24)]
        cells[-1][-1]+='\nLast line'
        style={**self.args['style'],'row_weights':list(range(1,25)),'weights':list(range(1,13))}
        args={**self.args,'cells':cells,'style':style,'layout':{'width':1200,'height':960}}
        response=await self.tools.table_layout({**args,'preview_renderer':'direct2d'})
        layout=response['layout']
        self.assertEqual((len(layout['row_edges']),len(layout['column_edges'])),(25,13))
        self.assertEqual(layout['cells'][-1][-1]['lines'],2)
        self.assertEqual([len(call.args[0]['cells']) for call in self.worker.call_args_list],[16]*18)
        self.tools._apply.assert_not_called()
        await self.tools.table({**args,'layout_id':response['layout_id']})
        compiled=self.tools._apply.await_args.kwargs['table_layout']
        self.assertEqual(compiled.preview(renderer='direct2d'),layout)
        self.assertEqual(self.worker.call_count,18)

    async def test_native_drawing_keeps_even_odd_glyphs_and_rejects_unknown_ops(self):
        model=self.tools._table_layout_model(self.tools.snapshot,self.args)
        compiled=table_pdf.prepare_wrap(model)
        first,*others=compiled.forms
        first=replace(first,path=first.path.removesuffix('f\n')+'f*\n')
        drawing=replace(compiled,forms=(first,*others)).preview(renderer='direct2d')['drawing']
        self.assertTrue(any(path['alternate'] for path in drawing['paths']))
        with self.assertRaisesRegex(ValueError,'无法核对'):
            replace(compiled,commands=(*compiled.commands,'/unexpected Do')).preview(renderer='direct2d')
        with self.assertRaisesRegex(ValueError,'几何变换'):
            replace(compiled,commands=(*compiled.commands,'1 1 0 1 0 0 cm')).preview(renderer='direct2d')

    async def test_native_preview_never_guesses_color_for_an_unverified_profile(self):
        self.tools.snapshot['table_color_profile']='Adobe RGB (1998)'
        with self.assertRaisesRegex(ValueError,'sRGB'):
            await self.tools.table_layout({**self.args,'preview_renderer':'direct2d'})
        self.worker.assert_not_called()
        self.tools._apply.assert_not_called()
        # The existing caller and PDF output are still allowed to retain that profile.
        self.assertIn('commands',(await self.tools.table_layout(self.args))['layout'])

    async def test_stale_input_and_stale_text_target_never_enter_the_write_path(self):
        response=await self.tools.table_layout(self.args)
        for changed in ({'cells':[['另一段'],['尾']]},{'position':[.3,.4]},
                        {'layout':{'width':121,'height':96,'align':'center'}},
                        {'style':{**self.args['style'],'font_family':'Arial'}},
                        {'plan_id':'unexpected'}):
            with self.subTest(changed=changed),self.assertRaisesRegex(ValueError,'最新预览'):
                await self.tools.table({**self.args,**changed,'layout_id':response['layout_id']})
        self.tools.snapshot=dict(self.tools.snapshot)
        with self.assertRaisesRegex(ValueError,'最新预览'):
            await self.tools.table({**self.args,'layout_id':response['layout_id']})
        self.tools._apply.assert_not_called()

    async def test_missing_stable_geometry_and_oversized_preview_are_read_only_failures(self):
        for layout in ({'width':120}, {'width':900,'height':96}):
            with self.subTest(layout=layout),self.assertRaises(ValueError):
                await self.tools.table_layout({**self.args,'layout':layout})
        with patch.object(table_pdf,'_MAX_TABLE_PREVIEW_BYTES',16),self.assertRaisesRegex(ValueError,'大小限制'):
            await self.tools.table_layout(self.args)
        self.assertIsNone(self.tools.table_layout_plan)
        self.tools._apply.assert_not_called()

    async def test_invalid_row_shapes_never_reach_the_worker_or_transaction(self):
        for style in ({'row_weights':[1,2]}, {'wrap':True,'row_weights':[1]},
                      {'wrap':True,'row_weights':[1,False]}, {'wrap':True,'row_weights':[0,1]},
                      {'wrap':True,'row_weights':[1,100001]}, {'wrap':True,'row_weights':''}):
            candidate={**self.args,'style':style}
            with self.subTest(style=style),self.assertRaisesRegex(ValueError,'自定义行高'):
                await self.tools.table_layout(candidate)
        self.worker.assert_not_called()
        self.tools._apply.assert_not_called()

    async def test_original_table_commit_uses_existing_path(self):
        ordinary={**self.args,'style':{'font_size':10}}
        await self.tools.table(ordinary)
        self.assertNotIn('table_layout',self.tools._apply.await_args.kwargs)
        self.worker.assert_not_called()
        with self.assertRaisesRegex(ValueError,'最新预览'):
            await self.tools.table(self.args)
        self.tools._apply.assert_awaited_once()
