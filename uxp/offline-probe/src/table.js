// Keep the UXP preparation limits aligned with TableGrid and the schema-3 source validator.
const TABLE_MAX_ROWS=24;
const TABLE_MAX_COLUMNS=12;

function createTableTools(ps,session,{capture,historyRequest,descriptorCommands,batch,sameTarget,same,prepareTextObject}) {
  async function tableAnchor(target) {
    if(target.session!==session || target.layer_ids.length!==1)throw Error('请在画布中单选一个放置表格的图层');
    const doc=ps.app.activeDocument;
    if(doc.mode!==ps.constants.DocumentMode.RGB || doc.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT)throw Error('表格需要 RGB 8 位文档');
    const [before,metadata,after]=await batch([historyRequest(),descriptorCommands(target)[1],historyRequest()]);
    if(!Number.isSafeInteger(before.ID)||before.ID!==after.ID||!sameTarget(await capture(),target))throw Error('表格目标已改变');
    const xmp=metadata.XMPMetadataAsUTF8??'';
    if(typeof xmp!=='string'||xmp.length>2097152)throw Error('图层元数据无效');
    return {history:before.ID,XMPMetadataAsUTF8:xmp,document:[doc.width,doc.height,doc.resolution]};
  }

  async function prepareTable({request,params,row,proofBefore,doc,existing,tableOnly}) {
    const cells=params.cells;
    if(!Array.isArray(cells)||!cells.length||cells.length>TABLE_MAX_ROWS||
       !Array.isArray(cells[0])||!cells[0].length||cells[0].length>TABLE_MAX_COLUMNS||
       cells.some(r=>!Array.isArray(r)||r.length!==cells[0].length||r.some(c=>typeof c!=='string'||Array.from(c).length>128||/[\x00-\x09\x0b-\x1f]/.test(c))))throw Error('表格单元格无效');
    if(doc.mode!==ps.constants.DocumentMode.RGB||doc.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT)throw Error('表格需要 RGB 8 位文档');
    if(existing&&(!params.object_source||!/^[0-9a-f]{64}$/.test(params.object_render)))throw Error('对象源身份不完整');
    const updating=existing&&params.object_source.schema===3;
    const layout=params.layout,position=params.position;
    if(layout!==undefined && (!layout||typeof layout!=='object'||Array.isArray(layout)||!Object.keys(layout).length||
        Object.keys(layout).some(k=>!['width','height','align'].includes(k))||
        ['width','height'].some(k=>k in layout && (!Number.isInteger(layout[k])||layout[k]<1||layout[k]>30000))||
        ('align' in layout&&!['left','center','right'].includes(layout.align))))throw Error('表格宽高或对齐方式无效');
    if(position!==undefined && (updating||!Array.isArray(position)||position.length!==2||
        position.some(x=>!Number.isFinite(x)||x<0||x>1)))throw Error('表格放置位置无效');
    const canvas=updating?{...params.object_source.canvas}:{width:Math.min(doc.width,Math.max(1,Math.round(cells[0].length*110*doc.resolution/72))),height:Math.min(doc.height,Math.max(1,Math.round(cells.length*32*doc.resolution/72))),resolution:doc.resolution,mode:'RGB',depth:8,profile:doc.colorProfileName};
    if(layout?.width!==undefined)canvas.width=layout.width;
    if(layout?.height!==undefined)canvas.height=layout.height;
    if(!updating&&(canvas.width>doc.width||canvas.height>doc.height))throw Error('表格宽高超过 Photoshop 画布');
    const align=layout?.align||(updating?params.object_source.align:undefined)||'left';
    let textUpdate;
    if(params.text_edit){
      if(existing||request.object_proof||params.text_edit.revision!==params.revision)throw Error('文字和表格的合并目标已改变');
      const text=await prepareTextObject(request,params.text_edit,row,proofBefore,doc);
      if(text.kind!=='text'||!same(text.row,row))throw Error('文字目标在表格准备期间已改变');
      textUpdate=text.source.layer;
    }
    return {kind:updating?'smart-object':'new-table',row,proofBefore,...(textUpdate?{text_update:textUpdate}:{}),before_xmp:row.XMPMetadataAsUTF8,
      ...(existing?{before_render:params.object_render,transform:row.smartObjectMore?.transform}:{before_text:row.textKey}),
      ...(tableOnly?{anchor_history:row.history}:{}),...(position?{table_position:position}:{}),source:{schema:3,canvas,table:cells,...(align==='left'?{}:{align})}};
  }

  async function verifyTextUpdate(request,prepared,native,target) {
    try{
      const original=request.target;
      const [text,meta]=await batch(descriptorCommands(original));
      if(native.result.text_layer_id!==original.active_layer_id||target.active_layer_id===original.active_layer_id||
         text.layerKind!==3||text.layerID!==original.active_layer_id||text.textKey?.textKey!==prepared.text_update.text.textKey||
         (meta.XMPMetadataAsUTF8||'')!==prepared.text_update.xmp||!sameTarget(await capture(),target))
        throw Error('文字和表格图层读回不一致');
    }catch(error){error.resultUnknown=true;throw error;}
  }

  return {tableAnchor,prepareTable,verifyTextUpdate};
}

module.exports=createTableTools;
