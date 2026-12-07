"""Synthetic, pinned list-v1 CJK edit and published-renderer appearance references."""
import hashlib
import json
from pathlib import Path

from . import text_object
from .text_plan import compute
from .text_tools import typography_runs

FILES = ('source.json','expected.json','source.pdf','expected.pdf')
DIGESTS = {
    72: ('9331450931e51715eeee9e925341aceff3f5d8a0abd5a2ebedcd9a82de6833fc',
         'c993bb9b05423fb1b7f40b49d67441ee9624935f3ced0588b1a0404671799f70',
         'f094b220b4e8bf24ab4a87ba2a631f64d97d365cf06d80ffe662052eecfe4be4',
         'ed3aed8f80d742632685b5199a787558bb746463b14db39512fa39e1c1b48553'),
    300: ('9920cafc67b6b6bad75abd371ffa5b80932baa4f909771e129f3d00e6bedd0f7',
          '113fe5ac96426e917e85186967b643be1ca4fb53c93136692d4a6a728d6923e3',
          '725394c9080f7cd1c2e9c9aff6c8cda527187983dda809d43dba5685a8058ab8',
          '67759f8ee80d3a23ee5c4788bd8ae55c7b16451c6fd8a281151419912c2ae794'),
}


# Photoshop PDFL rewrites browser PDFs on placement. These are the saved PSD and its actual embedded bytes.
HOST_FIXTURES = {
    72: ('13da067a6d599a7684e587c84711b960ba7c8693d6cadfde59b52f0d7043eb31',
          'af6782f84697093defe6f9a3cca3d43154ee14c6d88e993a1d7b41b2c8ab26cc'),
    300: ('54a12b77052957b56fbb9fb483f47826c5ff8db202abb24a92da2cd5d47694f3',
          'c1b797f85097f6f6ad315ccda201cf08bc643c65263277298c66a28e7d2a415b'),
}


def locked_assets(directory,dpi):
    assets={}
    for name,digest in zip((*FILES,'fixture.psd','embedded.pdf'),(*DIGESTS[dpi],*HOST_FIXTURES[dpi])):
        limit=32*1024*1024 if name=='fixture.psd' else 262144
        with (Path(directory)/str(dpi)/name).open('rb') as handle:
            value=handle.read(limit+1)
        if len(value)>limit or hashlib.sha256(value).hexdigest()!=digest:
            raise ValueError('混排验收样本签名不符 '+name)
        assets[name]=value
    return assets


def edit_parameters(original,revision):
    value=original['layer']['text']['textKey']
    planned=compute(value,{'draft':value,'revision':revision,'operation':'replace','regex':False,
        'ignore_case':False,'find':'正在编辑','replacement':'正在编辑新增常用中文字'})
    if planned['count']!=1:raise ValueError('混排编辑锚点不唯一')
    start=len(planned['value'].split('A',1)[0].encode('utf-16-le'))//2
    return {**{key:planned[key] for key in ('value','origins','count')},
        'typography_runs':typography_runs([{'range':[start,start+1],'size':23,'color':[42,121,84],'leading':24}])}


def verify_dispatch(model,prior,params):
    dpi=model['canvas']['resolution']
    if (dpi not in DIGESTS or prior!=HOST_FIXTURES[dpi][1] or
            hashlib.sha256(text_object.source(model)).hexdigest()!=DIGESTS[dpi][0]):
        raise ValueError('混排试验仅允许已核对的隔离样本')
    required=edit_parameters(model,params['revision'])
    if any(params.get(key)!=value for key,value in required.items()) or 'typography' in params:
        raise ValueError('混排试验编辑与签名样本不符')


def style_signature(model):
    raw=model['layer']['text'];dpi=model['canvas']['resolution']
    def points(value):
        return round(value['_value']*(72/dpi if value['_unit']=='pixelsUnit' else 1),5)
    def effective(style):
        base=style.get('baseParentStyle',{})
        return {**(effective(base) if base else {}),**style}
    def paint(style):
        fg=style.get('color',{})
        return (style['fontPostScriptName'],points(style['size']),
                tuple(round(fg.get(key,0),4) for key in ('red','grain','blue')),
                None if style.get('autoLeading',True) else points(style['leading']))
    def paragraph(style):
        return tuple(points(style[key]) for key in ('spaceBefore','spaceAfter'))+(round(style['autoLeadingPercentage'],5),)
    length=len(raw['textKey'].encode('utf-16-le'))//2
    def values(field,describe):
        result=[]
        for row in raw[field+'Range']:
            end=min(length,row['to'])
            if row['from']!=len(result) or end<row['from']:raise ValueError('编辑源样式范围不连续')
            result.extend([describe(effective(row[field]))]*(end-row['from']))
        if len(result)!=length:raise ValueError('编辑源样式范围不完整')
        return result
    return raw['textKey'],values('textStyle',paint),values('paragraphStyle',paragraph)


def layer_xmp(model,digest):
    from xml.dom.minidom import parseString
    doc=parseString(text_object.write('',model))
    desc=doc.getElementsByTagNameNS(text_object.RDF,'Description')[-1]
    child=doc.createElementNS(text_object.NAMESPACE,'pxText:render')
    child.setAttribute('xmlns:pxText',text_object.NAMESPACE);child.appendChild(doc.createTextNode(digest))
    desc.appendChild(child)
    return doc.toxml()


def prepare_files(work,assets):
    for name in ('source.pdf','expected.pdf'):
        with (work/name).open('xb') as handle:handle.write(assets[name])


def creation_script(name,work,model):
    # Only these two bytes-locked PDF files are placed. The saved PSD starts on
    # its source layer and contains an independently rendered appearance reference.
    canvas=model['canvas']
    return """
    var s=stringIDToTypeID,c=charIDToTypeID,r=new ActionReference();r.putProperty(s('property'),s('modalToolLevel'));
    r.putEnumerated(s('application'),s('ordinal'),s('targetEnum'));
    if(executeActionGet(r).getInteger(s('modalToolLevel'))!==0)throw Error('Active modal edit');
    var prior=[],original=app.documents.length?app.activeDocument.id:null,tool=app.currentTool;
    for(var i=0;i<app.documents.length;i++)prior.push(app.documents[i].id);
    var name="""+json.dumps(name)+""",cfg="""+json.dumps(canvas)+""";
    var parent=new Folder("""+json.dumps(str(work))+"""),d=null;
    var dest=new File(parent.fsName+'/'+name+'.psd');
    if(dest.exists)throw Error('Fixture destination occupied');
    function owned() {
        if(!d||app.activeDocument.id!==d.id||(d.name!==name&&d.name!==name+'.psd'))return false;
        for(var k=0;k<prior.length;k++)if(d.id===prior[k])return false;
        return true;
    }
    function place(label) {
        var file=new File(parent.fsName+'/'+label+'.pdf'),a=new ActionDescriptor();
        a.putPath(c('null'),file);a.putEnumerated(c('FTcs'),c('QCSt'),c('Qcsa'));a.putInteger(s('crop'),2);
        executeAction(c('Plc '),a,DialogModes.NO);
        if(d.activeLayer.kind!==LayerKind.SMARTOBJECT)throw Error('Expected embedded PDF');
        d.activeLayer.name=label;
        var ref=new ActionReference();ref.putProperty(s('property'),s('smartObjectMore'));
        ref.putIdentifier(s('layer'),d.activeLayer.id);
        var frame=executeActionGet(ref).getObjectValue(s('smartObjectMore')).getList(s('transform')),points=[];
        if(frame.count!==8)throw Error('Expected eight PDF frame coordinates');
        for(var k=0;k<8;k++)points.push(frame.getDouble(k));
        return {id:d.activeLayer.id,frame:points};
    }
    try {
        d=app.documents.add(UnitValue(cfg.width,'px'),UnitValue(cfg.height,'px'),cfg.resolution,name,
            NewDocumentMode.RGB,DocumentFill.TRANSPARENT,1,BitsPerChannelType.EIGHT,cfg.profile);
        if(!owned())throw Error('New document owner mismatch');
        var expected=place('expected');d.activeLayer.visible=false;
        var source=place('source');
        if(expected.id===source.id||encode(source.frame)!==encode(expected.frame))throw Error('Unequal reference frames');
        var pdf=new File(parent.fsName+'/source-readback.pdf'),a=new ActionDescriptor();
        if(pdf.exists)throw Error('Export already exists');
        a.putPath(c('null'),pdf);executeAction(s('placedLayerExportContents'),a,DialogModes.NO);
        return {document_id:d.id,layer_id:source.id,reference_id:expected.id,frame:source.frame,
            documents:prior,original:original,tool:tool};
    } catch(e) {
        if(owned())d.close(SaveOptions.DONOTSAVECHANGES);
        throw e;
    }"""


async def create_fixture(test,name,work,assets,dpi):
    from .text_object_acceptance import native
    path=work/(name+'.psd')
    with path.open('xb') as stream:stream.write(assets['fixture.psd'])
    # Open only a byte-verified copy. Both placed layers and the selected source were
    # saved together, so this sample has no Place, selection change or export before Undo.
    script="""
        var sid=stringIDToTypeID,r=new ActionReference();
        r.putProperty(sid('property'),sid('modalToolLevel'));r.putEnumerated(sid('application'),sid('ordinal'),sid('targetEnum'));
        if(executeActionGet(r).getInteger(sid('modalToolLevel'))!==0)throw Error('Active modal edit');
        var prior=[],original=app.documents.length?app.activeDocument.id:null,tool=app.currentTool;
        for(var i=0;i<app.documents.length;i++)prior.push(app.documents[i].id);
        var f=new File("""+json.dumps(str(path))+"""),d=app.open(f);
        for(var i=0;i<prior.length;i++)if(d.id===prior[i])throw Error('Preexisting document');
        if(app.activeDocument.id!==d.id||d.fullName.fsName!==f.fsName)throw Error('Unexpected fixture owner');
        try{
            var source=d.activeLayer,expected=d.layers.getByName('expected');
            if(!d.saved||source.name!=='source'||!source.visible||expected.visible||source.id===expected.id||
                    source.kind!==LayerKind.SMARTOBJECT||expected.kind!==LayerKind.SMARTOBJECT||
                    source.xmpMetadata.rawData.indexOf("""+json.dumps(HOST_FIXTURES[dpi][1])+""")<0)
                throw Error('Stored mixed fixture identity differs');
            return {document_id:d.id,layer_id:source.id,reference_id:expected.id,original:original,
                documents:prior,tool:tool,reopened:true,saved_at_start:d.saved};
        }catch(e){d.close(SaveOptions.DONOTSAVECHANGES);throw e;}
    """
    return await test.step('mixed-open-verified-fixture',lambda:native(test,script))


def select_layer(owned,layer_id):
    return owned+"""
        var found=null;
        for(var i=0;i<d.layers.length;i++)if(d.layers[i].id==="""+str(layer_id)+""")found=d.layers[i];
        if(!found||found.kind!==LayerKind.SMARTOBJECT)throw Error('Missing reference layer');d.activeLayer=found;
        if(d.activeLayer.id!==found.id)throw Error('Reference selection changed');
        return {layer_id:found.id};
    """
