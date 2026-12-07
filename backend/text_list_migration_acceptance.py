"""Fixed real list-v1 PSD acceptance through the normal UXP reservation and native COM apartment."""
import hashlib
import json
import re
from pathlib import Path
from . import text_list, text_object
from .text_object_acceptance import FIXTURE_LAYER_STATE, cleanup, native, native_test_files, owned_document
from .text_tools import prepare_list_update

FIXTURES={
    72:('low.psd','1d138ce2769edd291a86df49af29b1178b6af6b6f5eca48c046ebc565188885b'),
    300:('normal.psd','c745c57cc807e64d3ce802193994c2eab4261a9f53253924ee4375378611423d'),
}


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
        // DOM history selection addresses this document even with Photoshop in the background.
        d.activeHistoryState=d.historyStates[rows.length-2];
        var restored=fixtureState(d);
        if(restored.history!==before.history||restored.saved!==before.saved||restored.layer!==before.layer||
            encode(restored.selected)!==encode(before.selected)||restored.layers!==before.layers)
            throw Error('Single previous history state did not restore the original document');
        return {one_undo:true,after_write:rows,after_undo:traceHistory(d),restored:restored};
    '''


async def run(test):
    dpi=int(test.report['profile'].rsplit('-',1)[-1])
    test.report['round']=1 if dpi==72 else 2
    fixed=test.app.runtime/'acceptance-fixtures'/'list-v1'/FIXTURES[dpi][0]
    if fixed.stat().st_size>2000000:raise ValueError('Unexpected fixture size')
    previous,digest=fixture_source(fixed,dpi)
    name='151500px text acceptance '+test.report['run_id']+' '+str(dpi)
    work=native_test_files(test.report['run_id']);psd=work/(name+'.psd')
    with psd.open('xb') as handle:handle.write(fixed.read_bytes())
    if fixture_source(psd,dpi)!=(previous,digest):raise ValueError('Isolated PSD differs')
    test.report.update(native_test_files=str(work),cleanup='retained-text-object-fixture',
                       text_fixture={'creation_unconfirmed':True,'name':name})
    await test.save()
    fixture=await test.step('legacy-fixture',lambda:native(test,"""
        var s=stringIDToTypeID,r=new ActionReference();r.putProperty(s('property'),s('modalToolLevel'));
        r.putEnumerated(s('application'),s('ordinal'),s('targetEnum'));
        if(executeActionGet(r).getInteger(s('modalToolLevel'))!==0)throw Error('Active modal edit');
        var ids=[],original=app.documents.length?app.activeDocument.id:null,tool=app.currentTool;
        for(var i=0;i<app.documents.length;i++)ids.push(app.documents[i].id);
        var file=new File("""+json.dumps(str(psd))+"""),d=app.open(file),found=null;
        if(d.fullName.fsName!==file.fsName||app.activeDocument.id!==d.id)throw Error('Wrong fixture file');
        for(var j=0;j<d.layers.length;j++){
            var layer=d.layers[j];if(layer.kind!==LayerKind.SMARTOBJECT)continue;
            var meta=layer.xmpMetadata.rawData;
            if(meta.indexOf("""+json.dumps(digest)+""")>=0){
                if(found)throw Error('Ambiguous legacy source');found=layer;
            }
        }
        if(!found)throw Error('Legacy layer not found');d.activeLayer=found;
        return {document_id:d.id,layer_id:found.id,original:original,documents:ids,tool:tool};"""))
    test.report['text_fixture']=fixture;await test.save()
    owned=owned_document(fixture['document_id'],[name+'.psd'])
    async def read():return (await test.test_read(text_inspect=True))['text']
    before=await read()
    if (before['target']['session']!=test.report['versions']['session'] or
        before['target']['document_id']!=fixture['document_id'] or before['target']['layer_ids']!=[fixture['layer_id']] or
        text_object.read(before['object_xmp'])!=previous or text_object.render_hash(before['object_xmp'])!=digest):
        raise ValueError('Verified source and real UXP selection differ')
    original_png=work/'before.png';updated_png=work/'after.png'
    await test.step('legacy-before-png',lambda:native(test,render_layer(owned,original_png)))
    baseline=await native(test,owned+FIXTURE_LAYER_STATE+'return fixtureState(d);')
    test.report['legacy_history_before']=await native(test,owned+HISTORY+'return traceHistory(d);')
    await test.save()
    raw=previous['layer']['text'];length=len(raw['textKey'].encode('utf-16-le'))//2
    params=prepare_list_update({'object_source':previous,'list_xmp':previous['layer']['xmp']},
        {'revision':before['revision'],'value':raw['textKey'],'count':0,'origins':list(range(length+1)),
         'object_source':previous,'object_render':digest},migrate_legacy=True)
    def guard():
        test.check()
        if test.report['text_fixture']!=fixture:raise ValueError('Wrong migration owner')
    write=await test.step('legacy-native-update',lambda:test.app.bridge.execute_text_object(
        before['target'],params,before_dispatch=test.before_dispatch,_fixture_guard=guard,_migrate_legacy=True))
    result=json.loads(write['result'])
    if not result.get('verified') or result.get('count')!=1:raise RuntimeError('Missing native confirmation')
    after=await read()
    if (after['target']['document_id']!=fixture['document_id'] or after['target']['session']!=before['target']['session'] or
            after['target']['layer_ids']!=[result['layer_id']]):raise ValueError('Changed migration target')
    migrated=text_object.read(after['object_xmp'])
    if (migrated['schema']!=1 or migrated['canvas']!=previous['canvas'] or migrated['layer']['text']['textKey']!=raw['textKey']
            or text_list.read(migrated['layer']['xmp'])!=text_list.read(previous['layer']['xmp'])
            or not text_list.legacy_vector(migrated) or text_list.layout(migrated['layer']['xmp']) is None or not text_object.render_hash(after['object_xmp'])):
        raise ValueError('Migrated source or hanging-indent metadata differs')
    await test.step('legacy-after-png',lambda:native(test,render_layer(owned,updated_png)))
    test.report['legacy_single_undo']=await test.step('legacy-single-undo',
        lambda:native(test,undo_migration(owned,baseline,result['layer_id'])))
    await test.save()
    restored=await read()
    if restored['object_xmp']!=before['object_xmp'] or restored['target']!=before['target']:
        raise ValueError('Undo did not restore original schema 2 source')
    await test.step('legacy-cleanup',lambda:cleanup(test))
    test.report['cleanup']='verified-closed-and-original-restored'
    test.report['legacy_layout']={'dpi':dpi,'input_sha256':FIXTURES[dpi][1],'original_render':digest,
        'before_png':str(original_png),'after_png':str(updated_png),'visual_comparison':'pending-driver'}
    await test.save()
