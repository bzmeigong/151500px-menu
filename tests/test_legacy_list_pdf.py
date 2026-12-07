from copy import deepcopy
from io import BytesIO
import hashlib
import unittest
from unittest.mock import Mock

from pypdf import PdfReader,PdfWriter
from pypdf.generic import ArrayObject,DecodedStreamObject,DictionaryObject,FloatObject,NameObject,NumberObject

from backend import legacy_list_pdf,text_list


def source(value):
    end=len(value)+1
    lines=value.split('\r');ranges=[];at=0
    for line in lines:
        ranges.append({'from':at,'to':at+len(line)+1,'paragraphStyle':{}})
        at+=len(line)+1
    return {'schema':2,'renderer':'list-v1','canvas':{'resolution':72,'width':200,'height':160},
            'layer':{'xmp':text_list.write('',{'kind':'numbered','numbering':'decimal','marker':'auto','custom_marker':'','start':8}),
                     'text':{'textKey':value,'textClickPoint':{'horizontal':{'_value':5},'vertical':{'_value':5}},
                             'textShape':[{'char':{'_value':'box'},'bounds':{'left':0,'right':185,'top':0,'bottom':150}}],
                             'textStyleRange':[{'from':0,'to':end,'textStyle':{'fontPostScriptName':'Example'}}],
                             'paragraphStyleRange':ranges}}}


def pdf():
    writer=PdfWriter();page=writer.add_blank_page(200,160)
    def stream(data):
        obj=DecodedStreamObject();obj.set_data(data)
        return writer._add_object(obj)
    chars=' .89AB'
    cmap=(f'{len(chars)} beginbfchar\n'+''.join(f'<{i:02x}> <{ord(c):04x}>\n' for i,c in enumerate(chars,1))+'endbfchar').encode()
    glyph=stream(b'500 0 0 -400 300 0 d1\n0 0 m\n300 0 l\n0 -400 l\n0 0 l\nh\nf\n')
    font=DictionaryObject({NameObject('/Type'):NameObject('/Font'),NameObject('/Subtype'):NameObject('/Type3'),
        NameObject('/CharProcs'):DictionaryObject({NameObject('/letter'):glyph}),NameObject('/ToUnicode'):stream(cmap),
        NameObject('/FontBBox'):ArrayObject(map(NumberObject,[0,-400,300,0])),
        NameObject('/FontMatrix'):ArrayObject(map(FloatObject,[.001,0,0,-.001,0,0])),
        NameObject('/Encoding'):DictionaryObject({NameObject('/Differences'):ArrayObject([NumberObject(1)]+[NameObject('/letter')]*len(chars))}),
        NameObject('/FirstChar'):NumberObject(1),NameObject('/Widths'):ArrayObject([NumberObject(500)]*len(chars))})
    page[NameObject('/Resources')]=DictionaryObject({NameObject('/Font'):DictionaryObject({NameObject('/List'):writer._add_object(font)})})
    ops=['q BT /List 12 Tf']
    for i,(text,x,y) in enumerate([('8.',10,140),('A B',34,140),('9.',10,120),('B A',34,120)]):
        encoded=bytes(chars.index(c)+1 for c in text).hex()
        ops.append(f'/NonStruct <</MCID {i}>> BDC 1 0 0 1 {x} {y} Tm <{encoded}> Tj EMC')
    page[NameObject('/Contents')]=stream(('\n'.join(ops)+' ET Q').encode())
    result=BytesIO();writer.write(result)
    return result.getvalue()


class LegacyVectorListTests(unittest.TestCase):
    def test_exact_noop_and_edit_with_the_original_outlines(self):
        data=pdf();original=source('8.\tA B\r9.\tB A')
        self.assertEqual(legacy_list_pdf.reflow(data,original,original),data)
        changed=source('8.\tB A B\r9.\tA B A')
        updated=legacy_list_pdf.reflow(data,original,changed)
        page=PdfReader(BytesIO(updated)).pages[0]
        rows=legacy_list_pdf._words_from_runs(page)[0]
        self.assertEqual([[r['text'] for r in g] for g in rows],[['8.'],['B A B'],['9.'],['A B A']])
        self.assertEqual([(g[0]['x'],g[0]['y']) for g in rows],[(10,140),(34,140),(10,120),(34,120)])
        self.assertEqual(legacy_list_pdf.reflow(updated,changed,changed),updated)

    def test_only_identical_mixed_source_and_identified_pdf_bypass_reflow(self):
        data=pdf();digest=hashlib.sha256(data).hexdigest()
        original=source('8.\t中文 Mixed\r9.\t层级')
        original['layer']['name']='已核验的原对象'
        raw=original['layer']['text']
        raw['textStyleRange']=[{'from':0,'to':6,'textStyle':{'fontPostScriptName':'Chinese'}},
                              {'from':6,'to':16,'textStyle':{'fontPostScriptName':'Example'}}]
        raw['paragraphStyleRange'][0]['paragraphStyle']={'spaceAfter':12}
        changed=deepcopy(original);changed.pop('renderer');changed['schema']=1
        changed['layer']['xmp']=text_list.mark_vector(original['layer']['xmp'])
        reader=Mock(side_effect=AssertionError('Unchanged bytes do not require fonts'))
        self.assertEqual(legacy_list_pdf.render_verified(data,original,changed,digest,reader),data)
        with self.assertRaises(ValueError):legacy_list_pdf.render_verified(data,original,changed,'0'*64,reader)
        changed['layer']['text']['textStyleRange'][0]['textStyle']['size']=24
        with self.assertRaises(ValueError):legacy_list_pdf.render_verified(data,original,changed,digest,reader)
        reader.assert_not_called()

    def test_added_outline_requires_matching_original_advances_and_pair_positions(self):
        original=source('8.\tA B\r9.\tB A')
        changed=source('8.\tAQ AB\r9.\tB A')
        def physical(font,letters,pairs):
            self.assertEqual(font,'Example')
            return {'glyphs':{c:{'width':500,'box':[0,-400,300,0],'path':'0 0 m\n300 0 l\n0 -400 l\nh\nf\n'} for c in letters},
                    'pairs':dict.fromkeys(pairs,0)}
        data=legacy_list_pdf.reflow(pdf(),original,changed,physical)
        page=PdfReader(BytesIO(data)).pages[0]
        vector=page['/Resources']['/Font']['/List']
        self.assertTrue(any(str(key).startswith('/extra') for key in vector['/CharProcs']))
        self.assertEqual(legacy_list_pdf._words_from_runs(page)[0][1][0]['text'],'AQ AB')
        self.assertEqual(legacy_list_pdf.reflow(data,changed,changed),data)
        for mismatch in ('width','pair','outline'):
            def different(font,letters,pairs):
                obtained=physical(font,letters,pairs)
                if mismatch=='width':obtained['glyphs']['A']['width']+=1
                elif mismatch=='pair':obtained['pairs']['8.']+=1
                else:obtained['glyphs']['A']['path']=obtained['glyphs']['A']['path'].replace('300 0 l','290 0 l')
                return obtained
            with self.subTest(mismatch=mismatch),self.assertRaises(ValueError):
                legacy_list_pdf.reflow(pdf(),original,changed,different)

    def test_unverified_source_style_pair_and_new_glyph_are_rejected(self):
        data=pdf();original=source('8.\tA B\r9.\tB A')
        for changed in (source('8.\tA Q\r9.\tA'),source('8.\tAB\r9.\tA')):
            with self.assertRaises(ValueError):legacy_list_pdf.reflow(data,original,changed)
        changed=deepcopy(original)
        changed['layer']['text']['textStyleRange'][0]['textStyle']['fontPostScriptName']='Other'
        with self.assertRaises(ValueError):legacy_list_pdf.reflow(data,original,changed)
        different=source('8.\tA A\r9.\tB A')
        with self.assertRaises(ValueError):legacy_list_pdf.reflow(data,different,different)

    def test_migrated_layout_marker_preserves_options_and_foreign_fields(self):
        original=source('8.\tA B\r9.\tB A')
        self.assertFalse(text_list.legacy_vector(original))
        migrated=deepcopy(original);migrated.pop('renderer');migrated['schema']=1
        original_xml=migrated['layer']['xmp'];migrated['layer']['xmp']=text_list.mark_vector(original_xml)
        self.assertTrue(text_list.legacy_vector(migrated))
        self.assertEqual(text_list.read(migrated['layer']['xmp']),text_list.read(original_xml))
