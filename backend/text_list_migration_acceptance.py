"""Fixed real list-v1 PSD acceptance through the normal UXP reservation and native COM apartment."""
import hashlib
import json
import re
from contextlib import asynccontextmanager
from pathlib import Path
from types import SimpleNamespace
from . import text_list, text_object
from .text_object_acceptance import FIXTURE_LAYER_STATE, cleanup, native, native_test_files, owned_document
from .text_tools import TextTools, prepare_list_update

FIXTURES={
    72:('low.psd','1d138ce2769edd291a86df49af29b1178b6af6b6f5eca48c046ebc565188885b'),
    300:('normal.psd','c745c57cc807e64d3ce802193994c2eab4261a9f53253924ee4375378611423d'),
}


# Canonical source, historical embedded PDF, published PDF and its length.
# Published list-v1 renderer Git blob 1694fe8491925a34a270e3f82bdd0a707d634858.
PUBLISHED = {
    72: ('5475951c0dc7f1d0c4260fbad587204b36c12a3e419e09647915f5ff2466c063',
         'e4f98cf12f2f013d2fff83b1ee61eb2aca0116bc1770894badd5872e30796e7a',
         '36b890c917867c09b14c0fb2e177299881829aa42548f32a6a1bcc702dfe9489',12881),
    300: ('02a1efe693abb38a07ce8d4ba28234a61d7849fe4ed5d2155db3b2c2b3c66263',
          '339f8376d2e10d59d1c5da098dcf9d577d85faa3034a18f32bdd68fe49fed7c2',
          'afb1d44cb3de08a366574636d73e71792621a119bb8229e7c86faf6bc762da1a',12862),
}


class PublishedListControl:
    def __init__(self,directory,dpi,source,prior,*,layer_name=None):
        self.dpi=dpi
        self.verify(source,prior)
        # A duplicated PS layer keeps its own display name in the prepared source.
        # Bind that one field to the selected fixture layer; pin all other bytes.
        prepared=source if layer_name is None else {**source,'layer':{**source['layer'],'name':layer_name}}
        self.prepared_sha256=hashlib.sha256(text_object.source(prepared)).hexdigest()
        size=PUBLISHED[dpi][3]
        with (directory/f'published-{dpi}.pdf').open('rb') as handle:
            self.pdf=handle.read(size+1)
        if len(self.pdf)!=size or hashlib.sha256(self.pdf).hexdigest()!=PUBLISHED[dpi][2]:
            raise ValueError('预渲染对照 PDF 与已发布样本不符')

    def verify(self,source,prior):
        digest=hashlib.sha256(text_object.source(source)).hexdigest()
        if source['canvas']['resolution']!=self.dpi or (digest,prior)!=PUBLISHED[self.dpi][:2]:
            raise ValueError('预渲染对照的排版源或原 PDF 身份不一致')

    def verify_prepared(self,source,prior):
        if (prior!=PUBLISHED[self.dpi][1] or
                hashlib.sha256(text_object.source(source)).hexdigest()!=self.prepared_sha256):
            raise ValueError('预渲染对照的目标图层或排版源发生变化')

    def write(self,output,source,prior):
        self.verify_prepared(source,prior)
        with output.open('xb') as handle:handle.write(self.pdf)
        return PUBLISHED[self.dpi][2]


def fixture_source(path,dpi):
    """Only the two pinned 0.4.290 fixtures are parsed or opened."""
    data=Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest()!=FIXTURES[dpi][1]:raise ValueError('历史 PSD 哈希不一致')
    start='<x:xmpmeta'.encode('utf-16-le');end='</x:xmpmeta>'.encode('utf-16-le')
    payloads=set()
    for marker in re.finditer(b'%PDF-',data):
        stop=data.index(b'%%EOF',marker.start())+5
        for pad in range(3):
            payloads.add(hashlib.sha256(data[marker.start():stop+pad]).hexdigest())
    for hit in re.finditer(re.escape(start),data):
        xml=data[hit.start():data.index(end,hit.start())+len(end)].decode('utf-16-le')
        if 'pxText:source' not in xml:continue
        model=text_object.read(xml)
        if not model.get('layer',{}).get('text',{}).get('textKey','').startswith('9.\tFirst item'):continue
        digest=text_object.render_hash(xml)
        if (model.get('renderer')!='list-v1' or model.get('schema')!=2 or model['canvas']['resolution']!=dpi
                or digest not in payloads or not text_list.read(model['layer']['xmp'])):
            raise ValueError('历史文字源、列表或嵌入 PDF 身份不一致')
        return model,digest
    raise ValueError('找不到历史首项对象')


def render_layer(owned,path):
    return owned+"""
    var original=d.activeLayer,work=null;
    if(original.kind!==LayerKind.SMARTOBJECT)throw Error('Expected a vector layer');
    try{
        work=d.duplicate('151500px migration appearance',false);
        if(work.id===d.id||app.activeDocument.id!==work.id)throw Error('Unowned copy');
        var chosen=work.activeLayer;
        if(chosen.kind!==LayerKind.SMARTOBJECT||chosen.name!==original.name||chosen.parent.typename!=='Document')
            throw Error('Unable to isolate legacy list');
        for(var i=0;i<work.layers.length;i++)work.layers[i].visible=work.layers[i].id===chosen.id;
        var output=new File("""+json.dumps(str(path))+""");
        if(output.exists)throw Error('Appearance evidence already exists');
        work.saveAs(output,new PNGSaveOptions(),true,Extension.LOWERCASE);
        return {path:output.fsName};
    }finally{
        if(work&&work.id!==d.id)work.close(SaveOptions.DONOTSAVECHANGES);
        app.activeDocument=d;
    }"""


HISTORY = '''
    function traceHistory(d) {
        var s=stringIDToTypeID,rows=[];
        for(var i=0;i<d.historyStates.length;i++) {
            var r=new ActionReference();r.putIndex(s('historyState'),i+1);
            var item=executeActionGet(r);
            rows.push({id:item.getInteger(s('ID')),name:d.historyStates[i].name,snapshot:d.historyStates[i].snapshot});
        }
        return rows;
    }
'''


def undo_migration(owned,baseline,layer_id):
    return owned+FIXTURE_LAYER_STATE+HISTORY+'''
        var before='''+json.dumps(baseline)+''',current=fixtureState(d),rows=traceHistory(d);
        if(current.layer!=='''+str(layer_id)+'''||current.saved||rows.length!==before.history_count+1||
            rows.length<2||rows[rows.length-1].id!==current.history||rows[rows.length-1].name!=='Vector text object'||
            rows[rows.length-2].id!==before.history)throw Error('No single adjacent migration history state');
        executeAction(stringIDToTypeID('undoEvent'),new ActionDescriptor(),DialogModes.NO);
        var restored=fixtureState(d);
        var xmp=null;
        for(var j=0;j<d.layers.length;j++)if(d.layers[j].id===before.layer)xmp=d.layers[j].xmpMetadata.rawData;
        return {one_undo:true,before:before,after_write:rows,after_undo:traceHistory(d),restored:restored,restored_xmp:xmp};
    '''


def undo_differences(previous,restored):
    # Compare the active state; the full historical rows on both sides remain in the report.
    keys=('history','saved','layer','selected','layers')
    return {key:{'before':previous[key],'after':restored[key]} for key in keys if previous[key]!=restored[key]}


def editor_body_draft(source):
    value=source['layer']['text']['textKey']
    if value.count('保留文字')!=1:
        raise ValueError('旧列表编辑样本的正文锚点不唯一')
    return value.replace('保留文字','保留字字',1)


async def apply_editor_body(test, observed, draft, guard):
    """Share the public text plan and apply method under the owned stability slot."""
    app=test.app

    def reserved(*_args,**_kwargs):
        guard()
        if not app.operation_lock.locked() or not test.active:
            raise RuntimeError('旧列表编辑验收失去隔离测试锁')

    @asynccontextmanager
    async def existing_lock():
        # Stability already holds the actual application lock for this run.
        reserved()
        yield

    async def menu_guard(_=None):
        reserved()

    consumed=False
    def read_observation(operation, **params):
        nonlocal consumed
        reserved()
        if consumed or operation!='inspect' or params!={'text_inspect':True}:
            raise RuntimeError('旧列表编辑验收只使用已核验的原始文字读取')
        consumed=True
        return observed

    async def place(target,params,**kwargs):
        reserved()
        if target!=observed['text']['target'] or params.get('value')!=draft:
            raise RuntimeError('旧列表编辑草稿或目标已改变')
        return await app.bridge.execute_text_object(target,params,
            _fixture_guard=reserved,_require_native_list=True,**kwargs)

    async def broadcast(_event):
        # The enclosing stability run owns the public busy state.
        pass

    class OwnedTextTools(TextTools):
        def available(self):
            reserved()
            app.require_uxp_enabled()
            if app.bridge.busy:raise RuntimeError('旧列表编辑之前仍有操作待核对')

    class OwnedBridge:
        transport=SimpleNamespace(call=read_observation)
        execute_text_object=staticmethod(place)

        @property
        def busy(self):
            return app.bridge.busy

        @property
        def layer_context(self):
            return app.bridge.layer_context

    bridge=OwnedBridge()
    desktop=SimpleNamespace(focus_search_result=reserved)
    editor=OwnedTextTools(SimpleNamespace(bridge=bridge,desktop=desktop,
                                         operation_lock=existing_lock(),broadcast=broadcast))
    model=await editor.read({})
    preview=await editor.preview({'revision':model['revision'],'draft':draft,'operation':'edit'})
    if not model.get('vector_object') or not preview['changed'] or preview['value']!=draft:
        raise RuntimeError('旧列表正文编辑未生成有变更的矢量文字草稿')
    return await editor.apply({'revision':model['revision'],'plan_id':preview['plan_id']},menu_guard=menu_guard)


async def run(test):
    profile=test.report['profile']
    dpi=int(profile.rsplit('-',1)[-1]);prerender='-prerender-' in profile
    control=prerender or '-control-' in profile
    native_route='-native-' in profile
    editor_body='-editor-native-' in profile
    appearance='-appearance-' in profile
    test.report['round']=1 if dpi==72 else 2
    name='151500px text acceptance '+test.report['run_id']+' '+str(dpi)
    work=native_test_files(test.report['run_id']);psd=work/(name+'.psd')
    mixed='-mixed-' in profile
    mixed_fixture=mixed or editor_body
    if mixed_fixture:
        from . import legacy_mixed_acceptance as mixed_gate
        assets=mixed_gate.locked_assets(test.app.runtime/'acceptance-fixtures'/'list-v1-mixed',dpi)
        previous=json.loads(assets['source.json']);expected=json.loads(assets['expected.json'])
        digest=mixed_gate.HOST_FIXTURES[dpi][1];input_digest=mixed_gate.HOST_FIXTURES[dpi][0]
    else:
        fixed=test.app.runtime/'acceptance-fixtures'/'list-v1'/FIXTURES[dpi][0]
        if fixed.stat().st_size>2000000:raise ValueError('Unexpected fixture size')
        previous,digest=fixture_source(fixed,dpi)
        input_digest=FIXTURES[dpi][1]
        reopen=not control or prerender
        input_copy=work/'source-selection.psd' if reopen else psd
        with input_copy.open('xb') as handle:handle.write(fixed.read_bytes())
        if fixture_source(input_copy,dpi)!=(previous,digest):raise ValueError('Isolated PSD differs')
    test.report.update(native_test_files=str(work),cleanup='retained-text-object-fixture',
                       text_fixture={'creation_unconfirmed':True,'name':name})
    await test.save()
    if mixed_fixture:
        fixture=await mixed_gate.create_fixture(test,name,work,assets,dpi)
    else:
        fixture=await test.step('legacy-fixture',lambda:native(test,"""
            var s=stringIDToTypeID,r=new ActionReference();r.putProperty(s('property'),s('modalToolLevel'));
            r.putEnumerated(s('application'),s('ordinal'),s('targetEnum'));
            if(executeActionGet(r).getInteger(s('modalToolLevel'))!==0)throw Error('Active modal edit');
            var ids=[],original=app.documents.length?app.activeDocument.id:null,tool=app.currentTool;
            for(var i=0;i<app.documents.length;i++)ids.push(app.documents[i].id);
            var file=new File("""+json.dumps(str(input_copy))+"""),dest=new File("""+json.dumps(str(psd))+""");
            var d=null,initialLayer=null,chosenId=null,reopen="""+json.dumps(reopen)+""";
            if(reopen&&dest.exists)throw Error('Derived fixture already exists');
            try{
                d=app.open(file);
                for(var i=0;i<ids.length;i++)if(ids[i]===d.id)throw Error('Preexisting document');
                initialLayer=d.activeLayer.id;var found=null;
                if(d.fullName.fsName!==file.fsName||app.activeDocument.id!==d.id)throw Error('Wrong fixture file');
                for(var j=0;j<d.layers.length;j++){
                    var layer=d.layers[j];if(layer.kind!==LayerKind.SMARTOBJECT)continue;
                    var meta=layer.xmpMetadata.rawData;
                    if(meta.indexOf("""+json.dumps(digest)+""")>=0){
                        if(found)throw Error('Ambiguous legacy source');found=layer;
                    }
                }
                if(!found)throw Error('Legacy layer not found');d.activeLayer=found;
                chosenId=found.id;
                if(reopen){
                    var opts=new PhotoshopSaveOptions();opts.layers=true;opts.embedColorProfile=true;
                    d.saveAs(dest,opts,false,Extension.LOWERCASE);
                    if(d.fullName.fsName!==dest.fsName||d.activeLayer.id!==chosenId)throw Error('Derived file mismatch');
                    d.close(SaveOptions.DONOTSAVECHANGES);d=null;
                    d=app.open(dest);
                    if(d.fullName.fsName!==dest.fsName||app.activeDocument.id!==d.id||!d.saved||d.activeLayer.id!==chosenId)
                        throw Error('Saved fixture selection was not preserved on reopen');
                }
                return {document_id:d.id,layer_id:chosenId,layer_name:d.activeLayer.name,original:original,documents:ids,tool:tool,
                    opened_layer:initialLayer,reopened:reopen,saved_at_start:d.saved};
            }catch(e){
                if(d&&app.documents.length&&d.id===app.activeDocument.id){
                    var own=d.fullName.fsName===file.fsName||d.fullName.fsName===dest.fsName;
                    for(var k=0;k<ids.length;k++)if(d.id===ids[k])own=false;
                    if(own)d.close(SaveOptions.DONOTSAVECHANGES);
                }
                throw e;
            }"""))
    test.report['text_fixture']=fixture;await test.save()
    published=PublishedListControl(fixed.parent,dpi,previous,digest,layer_name=fixture['layer_name']) if prerender else None
    owned=owned_document(fixture['document_id'],[name+'.psd'])
    async def read():return (await test.test_read(text_inspect=True))['text']
    observed=await test.test_read(text_inspect=True)
    before=observed['text']
    if (before['target']['session']!=test.report['versions']['session'] or
        before['target']['document_id']!=fixture['document_id'] or before['target']['layer_ids']!=[fixture['layer_id']] or
        text_object.read(before['object_xmp'])!=previous or text_object.render_hash(before['object_xmp'])!=digest):
        raise ValueError('Verified source and real UXP selection differ')
    original_png=work/'before.png';updated_png=work/'after.png'
    test.report['legacy_sample']={'purpose':'appearance' if appearance else 'undo','dpi':dpi,
        'profile':profile,'session':before['target']['session'],'document_id':fixture['document_id'],
        'layer_id':fixture['layer_id'],'input_sha256':input_digest,'original_render':digest,
        'original_source_sha256':hashlib.sha256(text_object.source(previous)).hexdigest()}
    if editor_body:
        test.report['legacy_sample'].update(source_kind='synthetic-list-v1-body-edit',
            edit_method='TextTools.apply',expected_text=editor_body_draft(previous))
    if mixed:
        test.report['legacy_sample'].update(source_kind='synthetic-list-v1-mixed-edit',
            expected_source=mixed_gate.DIGESTS[dpi][1],expected_pdf=mixed_gate.DIGESTS[dpi][3])
        if appearance:
            await native(test,mixed_gate.select_layer(owned,fixture['reference_id']))
            await test.step('mixed-published-reference-png',lambda:native(test,render_layer(owned,work/'expected.png')))
            await native(test,mixed_gate.select_layer(owned,fixture['layer_id']))
    if appearance:await test.step('legacy-before-png',lambda:native(test,render_layer(owned,original_png)))
    baseline=await native(test,owned+FIXTURE_LAYER_STATE+'return fixtureState(d);')
    test.report['legacy_history_before']=await native(test,owned+HISTORY+'return traceHistory(d);')
    await test.save()
    raw=previous['layer']['text'];length=len(raw['textKey'].encode('utf-16-le'))//2
    edit=(mixed_gate.edit_parameters(previous,before['revision']) if mixed else
          {'value':raw['textKey'],'count':0,'origins':list(range(length+1))})
    params=prepare_list_update({'object_source':previous,'list_xmp':previous['layer']['xmp']},
        {**edit,'revision':before['revision'],
         'object_source':previous,'object_render':digest},migrate_legacy=not (control or native_route))
    def guard():
        test.check()
        if test.report['text_fixture']!=fixture:raise ValueError('Wrong migration owner')
    if editor_body:
        draft=test.report['legacy_sample']['expected_text']
        write=await test.step('legacy-editor-apply',lambda:apply_editor_body(test,observed,draft,guard))
    else:
        write=await test.step('legacy-native-update',lambda:test.app.bridge.execute_text_object(
            before['target'],params,before_dispatch=test.before_dispatch,_fixture_guard=guard,
            _migrate_legacy=not (control or native_route),_published_list_control=published,
            _require_native_list=native_route))
    test.report['legacy_sample']['task_id']=write['task_id']
    result=json.loads(write['result'])
    if not result.get('verified') or result.get('count')!=1:raise RuntimeError('Missing native confirmation')
    if native_route and result.get('legacy_list_route')!='native-list-v1':
        raise RuntimeError('Missing the verified native list route')
    if editor_body and result.get('layer_id')!=fixture['layer_id']:
        raise RuntimeError('旧列表编辑改变了原智能对象图层')
    after=await read()
    if (after['target']['document_id']!=fixture['document_id'] or after['target']['session']!=before['target']['session'] or
            after['target']['layer_ids']!=[result['layer_id']]):raise ValueError('Changed migration target')
    migrated=text_object.read(after['object_xmp'])
    render_after=text_object.render_hash(after['object_xmp'])
    mode='native-editor' if editor_body else 'native-only' if native_route else 'published-prerender' if prerender else 'published-control' if control else 'migration'
    test.report['legacy_source_comparison']={'mode':mode,'route':result.get('legacy_list_route'),
        'before_schema':previous['schema'],'after_schema':migrated['schema'],'before_render':digest,'after_render':render_after}
    if editor_body:
        expected_body={**previous,'layer':{**previous['layer'],'text':{**raw,'textKey':draft}}}
        if (not text_list.legacy_vector(migrated) or render_after==digest or
                text_list.read(migrated['layer']['xmp'])!=text_list.read(previous['layer']['xmp']) or
                mixed_gate.style_signature(migrated)!=mixed_gate.style_signature(expected_body)):
            raise RuntimeError('旧列表正文、样式、列表选项或嵌入 PDF 未按预期写回')
        test.report['legacy_source_comparison']['edited_source_verified']=True
    if published:
        published.verify_prepared(migrated,digest)
        test.report['legacy_source_comparison'].update(canonical_source_sha256=PUBLISHED[dpi][0],locked_input_sha256=PUBLISHED[dpi][2])
    if published and appearance:
        # Photoshop can re-encode an embedded PDF. Compare XMP with a fresh export of the
        # actual layer and keep the separately locked renderer input digest in the receipt.
        output=work/'control-embedded.pdf'
        script=owned+"""
            var file=new File("""+json.dumps(str(output))+""");
            if(file.exists||d.activeLayer.id!=="""+str(result['layer_id'])+"""||d.activeLayer.kind!==LayerKind.SMARTOBJECT)
                throw Error('Wrong vector layer or existing export');
            var descriptor=new ActionDescriptor();descriptor.putPath(charIDToTypeID('null'),file);
            executeAction(stringIDToTypeID('placedLayerExportContents'),descriptor,DialogModes.NO);
            return {size:file.length};
        """
        exported=await test.step('legacy-control-embedded-readback',lambda:native(test,script))
        size=exported['size']
        if type(size) is not int or not 100<=size<=16777216 or output.stat().st_size!=size:
            raise ValueError('预渲染对照图层 PDF 读回长度不符')
        if hashlib.sha256(output.read_bytes()).hexdigest()!=render_after:
            raise ValueError('预渲染对照图层的实际读回与 XMP 不符')
        test.report['legacy_source_comparison'].update(embedded_readback_sha256=render_after,embedded_size=size)
    if (migrated['schema']!=(2 if control else 1) or migrated['canvas']!=previous['canvas'] or
            migrated['layer']['text']['textKey']!=(draft if editor_body else edit['value']) or not render_after or
            text_list.read(migrated['layer']['xmp'])!=text_list.read(previous['layer']['xmp']) or
            (control and migrated.get('renderer')!='list-v1') or
            (not control and (not text_list.legacy_vector(migrated) or text_list.layout(migrated['layer']['xmp']) is None))):
        raise ValueError('Migrated source or hanging-indent metadata differs')
    if mixed:
        if mixed_gate.style_signature(migrated)!=mixed_gate.style_signature(expected):
            raise ValueError('混排源字符、段落范围或样式未按固定编辑保留')
        test.report['legacy_source_comparison'].update(edited_source_verified=True,
            expected_text=edit['value'],requested_styles=edit['typography_runs'])
    if appearance:
        await test.step('legacy-after-png',lambda:native(test,render_layer(owned,updated_png)))
        test.report['legacy_layout']={'dpi':dpi,'input_sha256':input_digest,'original_render':digest,
            'before_png':str(original_png),'after_png':str(updated_png),'visual_comparison':'pending-driver'}
        if mixed:test.report['legacy_layout']['expected_png']=str(work/'expected.png')
    else:
        test.report['legacy_single_undo']=await test.step('legacy-single-undo',
            lambda:native(test,undo_migration(owned,baseline,result['layer_id'])))
        undo=test.report['legacy_single_undo']
        previous_state=undo['before'];restored_state=undo['restored']
        xml=undo.pop('restored_xmp',None)
        undo['source_and_render_restored']=bool(xml and text_object.read(xml)==previous and text_object.render_hash(xml)==digest)
        differences=undo_differences(previous_state,restored_state)
        undo['differences']=differences
        await test.save()
        if differences or not undo['source_and_render_restored']:
            raise RuntimeError('Single previous history state did not restore the original document: '+json.dumps(differences))
        restored=await read()
        if restored['object_xmp']!=before['object_xmp'] or restored['target']!=before['target']:
            raise ValueError('Undo did not restore original schema 2 source')
    await test.step('legacy-cleanup',lambda:cleanup(test))
    test.report['cleanup']='verified-closed-and-original-restored'
    await test.save()
