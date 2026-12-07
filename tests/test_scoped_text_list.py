import unittest
from unittest.mock import Mock

from backend import text_list
from backend.text_plan import normalize, units
from backend.text_tools import TextTools, prepare_list_update, replace_parameters


def arguments(text, kind='numbered', start=1):
    return {'revision': 'scope', 'draft': normalize(text), 'operation': 'list',
            'kind': kind, 'marker': 'disc', 'custom_marker': '', 'numbering': 'decimal', 'start': start}


def original_paragraphs(text):
    rows=[]
    start=0
    for i,line in enumerate(normalize(text).split('\n')):
        end=start+units(line)+1
        rows.append({'from':start,'to':end,'start':i+1,'first':-i})
        start=end
    return rows


class ScopedTextListTests(unittest.IsolatedAsyncioTestCase):
    async def test_selected_partial_phrase_formats_only_its_complete_paragraph(self):
        source='题名 😀\r1)\t原样标题\r目标字 😀\r结尾'
        selected=units('题名 😀\n1)\t原样标题\n目')
        tools=TextTools(Mock())
        tools.available=Mock()
        tools.snapshot={'revision':'scope','text':source,'list_xmp':'',
                        'list_paragraphs':original_paragraphs(source),'scoped_list_supported':True}
        result=await tools.preview({**arguments(source),'list_range':[selected,selected+2]})
        self.assertEqual(result['value'],'题名 😀\r1)\t原样标题\r1.\t目标字 😀\r结尾')
        prepared=prepare_list_update(tools.snapshot,tools.plan[1])
        layout=prepared['list_layout']
        self.assertEqual([row['apply'] for row in layout['paragraphs']],[False,False,True,False])
        self.assertEqual(layout['paragraphs'][2]['start'],3)
        self.assertEqual(layout['paragraphs'][2]['prefix']-layout['paragraphs'][2]['from'],3)
        self.assertEqual(set(text_list.scopes(prepared['list_xmp'],result['value'])),{2})
        self.assertEqual(replace_parameters(prepared,allow_xmp=True),prepared)

    def test_disjoint_saved_groups_and_partial_removal_preserve_other_prefixes(self):
        source='未选标题\r第一\r2)\t字面编号\r第三'
        xml='<rdf:RDF xmlns:rdf="'+text_list.RDF+'"><rdf:Description xmlns:a="urn:other" a:note="keep"/></rdf:RDF>'
        first_start=units('未选标题\n')
        first,xml,changes,enabled=text_list.scoped_plan(source,arguments(source),[first_start,first_start+1],xml)
        _,xml=text_list.formatting(first['value'],first['origins'],original_paragraphs(source),xml,enabled,changed=changes)
        start_last=units(normalize(first['value']).rsplit('\n',1)[0]+'\n')
        second,xml,changes,enabled=text_list.scoped_plan(first['value'],arguments(first['value'],start=9),[start_last,start_last+1],xml)
        _,xml=text_list.formatting(second['value'],second['origins'],original_paragraphs(first['value']),xml,enabled,changed=changes)
        self.assertEqual(second['value'],'未选标题\r1.\t第一\r2)\t字面编号\r9.\t第三')
        self.assertEqual(set(text_list.scopes(xml,second['value'])),{1,3})
        removal,xml,changes,enabled=text_list.scoped_plan(second['value'],arguments(second['value'],'remove'),
            [first_start,first_start+4],xml)
        layout,xml=text_list.formatting(removal['value'],removal['origins'],original_paragraphs(second['value']),xml,enabled,changed=changes)
        self.assertEqual(removal['value'],'未选标题\r第一\r2)\t字面编号\r9.\t第三')
        self.assertEqual(set(text_list.scopes(xml,removal['value'])),{3})
        self.assertEqual([row['apply'] for row in layout['paragraphs']],[False,True,False,False])
        self.assertEqual(layout['paragraphs'][1]['start'],2)
        self.assertIn('a:note="keep"',xml)
        with self.assertRaisesRegex(ValueError,'当前正文不符'):
            text_list.scopes(xml,removal['value']+'变')
        literal=units('未选标题\n第一\n')
        with self.assertRaisesRegex(ValueError,'没有可修改'):
            text_list.scoped_plan(removal['value'],arguments(removal['value'],'remove'),[literal,literal+1],xml)

    def test_exclusive_paragraph_end_and_surrogate_validation(self):
        source='😀第一\n第二'
        next_row=units('😀第一\n')
        self.assertEqual(text_list.selected_paragraphs(source,[0,next_row]),{0})
        self.assertEqual(text_list.selected_paragraphs(source,[next_row,next_row+1]),{1})
        with self.assertRaisesRegex(ValueError,'切断'):
            text_list.selected_paragraphs(source,[1,next_row])
        with self.assertRaisesRegex(ValueError,'重新读取'):
            text_list.scoped_plan(source,arguments(source+'改'),[0,next_row],'')
        legacy=text_list.write('',{key:value for key,value in arguments(source).items() if key in text_list.KEYS})
        with self.assertRaisesRegex(ValueError,'旧版整层列表'):
            text_list.scoped_plan(source,arguments(source),[0,next_row],legacy)
