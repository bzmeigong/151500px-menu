"""Prepare a native list-v1 PDF inside the same UXP reservation as its sole placement."""
import hashlib
import json
import re
from pathlib import Path

from pypdf.errors import PyPdfError
from . import text_list
from .legacy_list_pdf import local_outlines,render_verified
from .legacy_mixed_pdf import reflow
from .text_tools import prepare_list_update


def embedded_page(application,folder,request,prepared):
    target=request['target'];ident=request['id']
    if (not re.fullmatch('[a-f0-9]{32}',ident) or request['command']!='text.object' or
            target['layer_ids']!=[target['active_layer_id']] or prepared['kind']!='smart-object'):
        raise ValueError('无法核实历史文字对象的只读目标')
    output=folder/('text-object-native-source-'+ident+'.pdf')
    if output.exists():raise FileExistsError('历史导出身份已存在；保留原回执')
    # Exporting the selected embedded layer does not alter history. Placement
    # independently checks its bytes and XMP again immediately before the write.
    script="""(function(){
        var path=new File("""+json.dumps(str(output))+"""),s=stringIDToTypeID;
        if(path.exists||new Date().getTime()>"""+str(request['expires_at_ms'])+""")throw Error('Expired historical source read');
        if(!app.documents.length||app.activeDocument.id!=="""+str(target['document_id'])+""")throw Error('Wrong document');
        var doc=app.activeDocument,id="""+str(target['active_layer_id'])+""",xml="""+json.dumps(prepared['before_xmp'])+""";
        function history(){
            var ref=new ActionReference();ref.putEnumerated(s('historyState'),s('ordinal'),s('targetEnum'));
            return executeActionGet(ref).getInteger(s('ID'));
        }
        function check(){
            if(app.activeDocument.id!==doc.id||doc.activeLayer.id!==id||doc.activeLayer.kind!==LayerKind.SMARTOBJECT)
                throw Error('Historical layer changed');
            var ref=new ActionReference();ref.putProperty(s('property'),s('targetLayersIDs'));ref.putIdentifier(s('document'),doc.id);
            var list=executeActionGet(ref).getList(s('targetLayersIDs'));
            if(list.count!==1||list.getReference(0).getIdentifier()!==id)throw Error('Historical selection changed');
            var meta=new ActionReference();meta.putProperty(s('property'),s('XMPMetadataAsUTF8'));meta.putIdentifier(s('layer'),id);
            if(executeActionGet(meta).getString(s('XMPMetadataAsUTF8'))!==xml)throw Error('Historical source changed');
        }
        check();var before=history(),saved=doc.saved;
        var a=new ActionDescriptor();a.putPath(charIDToTypeID('null'),path);
        executeAction(s('placedLayerExportContents'),a,DialogModes.NO);
        check();if(before!==history()||doc.saved!==saved)throw Error('Historical read changed the document');
        return '"""+ident+"""|'+String(path.length);
    })()"""
    receipt=application.DoJavaScript(script)
    match=re.fullmatch(re.escape(ident)+r'\|([0-9]{1,8})',str(receipt))
    if not match:raise RuntimeError('历史 PDF 读取状态未确认')
    size=int(match[1])
    if not 100<=size<=16777216 or output.stat().st_size!=size:raise ValueError('历史 PDF 长度已改变')
    with output.open('rb') as f:data=f.read(size+1)
    if len(data)!=size or hashlib.sha256(data).hexdigest()!=prepared['before_render']:
        raise ValueError('嵌入 PDF 与文字对象原始校验不一致')
    output.unlink()
    return data


def candidate(application,folder,request,prepared,previous,params,*,allow_list_change=False):
    raw=previous['layer']
    authored=params.get('list_xmp',raw['xmp'])
    options_changed=authored!=raw['xmp']
    if options_changed and not allow_list_change:return None
    changed=prepared['source']
    # The ordinary UXP text plan and original XML remain authoritative. If the
    # original list cannot supply hanging indent metadata, retain the old renderer.
    try:
        if options_changed:
            options=text_list.read(authored)
            if authored!=text_list.write(raw['xmp'],options):return None
            # The bridge has already mapped the authored text and validated
            # origins. Rebuild only the saved list metadata from that draft.
            params={**params,'list_options':options}
        plan=prepare_list_update({'object_source':previous,'list_xmp':raw['xmp']},params,migrate_legacy=True)
        xml=text_list.mark_vector(plan.get('list_xmp',raw['xmp']))
        model={**changed,'layer':{**changed['layer'],'xmp':xml}}
    except (ValueError,KeyError,TypeError):
        return None
    data=embedded_page(application,folder,request,prepared)
    try:
        def outlines(font,letters,pairs):
            return local_outlines(font,letters,pairs,Path(application.Path)/'Required/PDFL/Resource/Fonts')
        def mixed(original,source,updated):
            return reflow(original,source,updated,Path(application.Path)/'Required/PDFL/Resource/Fonts')
        result=render_verified(data,previous,model,prepared['before_render'],outlines,mixed)
    except (ValueError,PyPdfError):
        return None
    return model,result
