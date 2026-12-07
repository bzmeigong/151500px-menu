const {nativeDocumentCount}=require('./layer-context.js');

function createLayerSearch(ps,session,capture) {
  const types=['all','pixel','text','group','shape','smart-object','adjustment','fill','other'];
  const property=(name,ref)=>({_obj:'get',_target:[{_ref:'property',_property:name},...ref],_options:{dialogOptions:'silent'}});
  const fields=['layerID','name','layerKind','layerSection','parentLayerID','itemIndex','hasVectorMask'];
  function type(row) {
    if(row.layerSection?._value==='layerSectionStart')return 'group';
    if(row.layerKind===4||row.layerKind===11)return row.hasVectorMask===true?'shape':'fill';
    return ({1:'pixel',2:'adjustment',3:'text',5:'smart-object',9:'fill',10:'fill'})[row.layerKind] || 'other';
  }
  async function batch(commands,checkpoint) {
    if(checkpoint)await checkpoint();
    const result=await ps.action.batchPlay(commands,{});
    if(checkpoint)await checkpoint();
    if(!Array.isArray(result)||result.length!==commands.length||result.some(r=>!r||r._obj==='error'))throw Error('图层读取失败，请重新搜索');
    return result;
  }
  const docRef=id=>[{_ref:'document',_id:id}];
  async function header(ref,checkpoint) {
    const rows=await batch(['documentID','title','numberOfLayers','hasBackgroundLayer'].map(key=>property(key,ref)),checkpoint);
    const id=rows[0].documentID,title=rows[1].title,count=rows[2].numberOfLayers,bg=rows[3].hasBackgroundLayer;
    if(!Number.isSafeInteger(id)||id<=0||typeof title!=='string'||title.length>2000||!Number.isSafeInteger(count)||count<0||count>100000||typeof bg!=='boolean')throw Error('文档读取不完整，请重新搜索');
    return {id,title,count,bg};
  }
  function validRow(row) {
    return Number.isSafeInteger(row?.layerID)&&row.layerID>0&&typeof row.name==='string'&&row.name.length<=2000&&Number.isSafeInteger(row.parentLayerID)&&Number.isInteger(row.layerKind)&&['layerSectionContent','layerSectionStart'].includes(row.layerSection?._value);
  }
  async function markTextSources(rows,checkpoint) {
    const candidates=rows.filter(row=>row.type==='smart-object');
    for(let offset=0;offset<candidates.length;offset+=24){
      const subset=candidates.slice(offset,offset+24);
      const items=await batch(subset.map(row=>({_obj:'multiGet',
        _target:{_ref:[{_ref:'layer',_id:row.layer_id},...docRef(row.document_id)]},
        extendedReference:[['layerID','smartObject','XMPMetadataAsUTF8']],
        options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}})),checkpoint);
      for(let index=0;index<subset.length;index++){
        const item=items[index],row=subset[index],smart=item.smartObject,xmp=item.XMPMetadataAsUTF8;
        // The search marker only controls the icon. Opening the editor verifies
        // the freshly selected layer and the complete editable source on the backend.
        if(item.layerID===row.layer_id&&smart?.placed?._value==='vectorData'&&smart.linked!==true&&
           typeof xmp==='string'&&xmp.length<=2097152&&xmp.includes('https://15100px.menu/ns/text-object/1.0/'))
          row.text_source=true;
      }
    }
  }
  async function search(query,checkpoint) {
    if(!query||typeof query.name!=='string'||query.name.length>200||typeof query.document!=='string'||query.document.length>200||!types.includes(query.type))throw Error('无效的搜索条件');
    const count=await nativeDocumentCount(ps,checkpoint);
    if(count>64)throw Error('打开的文档超过64个，请先关闭不需要的文档');
    const matches=[],documents=[],seen=new Set(),needle=query.name.toLowerCase(),file=query.document.toLowerCase();
    let scanned=0,truncated=false;
    for(let index=1;index<=count;index++) {
      const doc=await header([{_ref:'document',_index:index}],checkpoint);
      if(seen.has(doc.id))throw Error('打开的文档已改变，请重新搜索');
      seen.add(doc.id);documents.push(doc.id);
      if(!doc.title.toLowerCase().includes(file))continue;
      const total=doc.count+(doc.bg?1:0),ids=new Set();
      for(let offset=0;offset<total;offset+=128) {
        if(scanned>=20000){truncated=true;break;}
        const size=Math.min(128,total-offset,20000-scanned);
        const [value]=await batch([{_obj:'multiGet',_target:{_ref:docRef(doc.id)},extendedReference:[fields,{_obj:'layer',index:(doc.bg?0:1)+offset,count:size}],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}}],checkpoint);
        if(!Array.isArray(value.list)||value.list.length!==size)throw Error('图层列表已改变，请重新搜索');
        scanned+=size;
        for(const row of value.list) {
          if(row.layerSection?._value==='layerSectionEnd')continue;
          if(!validRow(row)||ids.has(row.layerID))throw Error('图层列表不完整，请重新搜索');
          ids.add(row.layerID);
          const kind=type(row);
          if((query.type==='all'||kind===query.type)&&row.name.toLowerCase().includes(needle)) {
            matches.push({document_id:doc.id,document_name:doc.title,layer_id:row.layerID,name:row.name,type:kind,layer_kind:row.layerKind,parent_id:row.parentLayerID});
            if(matches.length===500){truncated=true;break;}
          }
        }
        if(truncated)break;
      }
      const after=await header(docRef(doc.id),checkpoint);
      if(JSON.stringify(after)!==JSON.stringify(doc))throw Error('文档已改变，请重新搜索');
      if(truncated)break;
    }
    await markTextSources(matches,checkpoint);
    if(await nativeDocumentCount(ps,checkpoint)!==count)throw Error('打开的文档已改变，请重新搜索');
    return {session,items:matches,scanned,truncated,document_count:count};
  }
  async function focus(request) {
    const expected=request.target,row=request.destination;
    if(expected?.session!==session||!row||!Number.isSafeInteger(row.document_id)||row.document_id<=0||!Number.isSafeInteger(row.layer_id)||row.layer_id<=0||typeof row.name!=='string'||row.name.length>2000||typeof row.document_name!=='string'||row.document_name.length>2000||!types.includes(row.type)||!Number.isSafeInteger(row.parent_id)||!Number.isInteger(row.layer_kind))throw Error('搜索结果无效，请重新搜索');
    let uncertain=false;
    try {return await ps.core.executeAsModal(async context=>{
      const original=await capture();
      const sameTarget=(a,b)=>a.session===b.session&&a.document_id===b.document_id&&a.active_layer_id===b.active_layer_id&&a.layer_ids.join(',')===b.layer_ids.join(',');
      if(context.isCancelled||Date.now()>request.expires_at_ms||!sameTarget(original,expected))throw Error('当前选择已改变，定位已取消');
      const doc=await header(docRef(row.document_id));
      const [value]=await batch([{_obj:'multiGet',_target:{_ref:[{_ref:'layer',_id:row.layer_id},...docRef(row.document_id)]},extendedReference:[fields],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}}]);
      const actual=value;
      if(doc.title!==row.document_name||!validRow(actual)||actual.layerID!==row.layer_id||actual.name!==row.name||actual.layerKind!==row.layer_kind||actual.parentLayerID!==row.parent_id||type(actual)!==row.type)throw Error('搜索结果已改变，请重新搜索');
      if(context.isCancelled||Date.now()>request.expires_at_ms)throw Error('定位已取消');
      const chooseDoc=id=>batch([{_obj:'select',_target:docRef(id),_options:{dialogOptions:'silent'}}]);
      const chooseLayer=(id,add=false)=>batch([{_obj:'select',_target:[{_ref:'layer',_id:id}],makeVisible:false,...(add?{selectionModifier:{_enum:'selectionModifierType',_value:'addToSelection'}}:{}),_options:{dialogOptions:'silent'}}]);
      try {
        if(original.document_id!==row.document_id)await chooseDoc(row.document_id);
        await chooseLayer(row.layer_id);
        const selected=await capture();
        if(selected.document_id!==row.document_id||selected.layer_ids.join(',')!==String(row.layer_id)||selected.active_layer_id!==row.layer_id)throw Error('定位结果未确认');
        return {verified:true,count:1,destination:row};
      } catch(error) {
        try {
          await chooseDoc(original.document_id);
          const order=original.layer_ids.filter(id=>id!==original.active_layer_id).concat(original.active_layer_id);
          for(let i=0;i<order.length;i++)await chooseLayer(order[i],i>0);
          if(!sameTarget(await capture(),original))throw Error('Selection restore mismatch');
        } catch(_) {uncertain=true;}
        throw error;
      }
    },{commandName:'定位图层',timeOut:0});}
    catch(error){if(uncertain){const unknown=Error('定位恢复结果待核对');unknown.resultUnknown=true;throw unknown;}throw error;}
  }
  async function preview(row,checkpoint,verifyOnly=false) {
    if(!row||!Number.isSafeInteger(row.document_id)||row.document_id<=0||!Number.isSafeInteger(row.layer_id)||row.layer_id<=0||typeof row.name!=='string'||row.name.length>2000||typeof row.document_name!=='string'||row.document_name.length>2000||!types.includes(row.type)||!Number.isSafeInteger(row.parent_id)||!Number.isInteger(row.layer_kind))throw Error('预览目标无效，请重新搜索');
    if(!verifyOnly&&typeof ps.imaging?.getPixels!=='function')return {available:false,reason:'当前PS不支持图层像素预览'};
    async function verify() {
      const doc=await header(docRef(row.document_id),checkpoint);
      const [actual]=await batch([{_obj:'multiGet',_target:{_ref:[{_ref:'layer',_id:row.layer_id},...docRef(row.document_id)]},extendedReference:[fields],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}}],checkpoint);
      if(doc.title!==row.document_name||!validRow(actual)||actual.layerID!==row.layer_id||actual.name!==row.name||actual.layerKind!==row.layer_kind||actual.parentLayerID!==row.parent_id||type(actual)!==row.type)throw Error('预览目标已改变，请重新搜索');
    }
    if(verifyOnly){await verify();return;}
    let image;
    try {
      await verify();
      const [mode]=await batch([property('mode',docRef(row.document_id))],checkpoint);
      if(mode.mode?._value!=='RGBColor')return {available:false,reason:'当前仅支持RGB图层预览'};
      if(row.type==='group' || row.type==='adjustment')return {available:false,fallback:true,reason:'该图层类型不支持静默像素预览'};
      const [area]=await batch([{_obj:'get',_target:[{_ref:'property',_property:'boundsNoEffects'},{_ref:'layer',_id:row.layer_id},...docRef(row.document_id)],_options:{dialogOptions:'silent'}}],checkpoint);
      const bounds=area.boundsNoEffects,number=v=>typeof v==='number'?v:v?._value;
      const sourceWidth=number(bounds?.right)-number(bounds?.left),sourceHeight=number(bounds?.bottom)-number(bounds?.top);
      if(!Number.isFinite(sourceWidth)||!Number.isFinite(sourceHeight)||sourceWidth<=0||sourceHeight<=0)return {available:false,fallback:true,reason:'目标缺少直接像素边界'};
      const targetSize=sourceWidth>=sourceHeight?{width:Math.min(128,Math.ceil(sourceWidth))}:{height:Math.min(128,Math.ceil(sourceHeight))};
      try {
        image=await ps.imaging.getPixels({documentID:row.document_id,layerID:row.layer_id,targetSize,componentSize:8,colorSpace:'RGB',colorProfile:'sRGB IEC61966-2.1',applyAlpha:false});
      } catch(error){return {available:false,fallback:true,reason:'直接像素读取不可用：'+String(error.message||error).slice(0,120)};}
      if(checkpoint)await checkpoint();
      const data=image?.imageData,width=data?.width,height=data?.height,components=data?.components;
      if(!data||width===0||height===0)return {available:false,reason:'图层没有可显示的像素'};
      if(!Number.isInteger(width)||!Number.isInteger(height)||width<1||height<1||width>512||height>512||width*height>65536||![3,4].includes(components)||data.componentSize!==8)return {available:false,fallback:true,reason:'直接预览像素格式不支持'};
      let raw;
      try {raw=await data.getData({chunky:true});}
      catch(error){return {available:false,fallback:true,reason:'直接像素解码不可用：'+String(error.message||error).slice(0,120)};}
      if(raw.length!==width*height*components)throw Error('预览像素不完整');
      const factor=Math.min(1,128/Math.max(width,height)),w=Math.max(1,Math.round(width*factor)),h=Math.max(1,Math.round(height*factor)),pixels=[];
      for(let y=0;y<h;y++)for(let x=0;x<w;x++){
        const i=(Math.min(height-1,Math.floor(y/factor))*width+Math.min(width-1,Math.floor(x/factor)))*components;
        pixels.push(raw[i],raw[i+1],raw[i+2],components===4?raw[i+3]:255);
      }
      await verify();
      return {available:true,width:w,height:h,pixels};
    } finally {image?.imageData?.dispose();}
  }
  return {search,focus,preview};
}

module.exports=createLayerSearch;
