// Local diagnostic for a fresh, independently created WF6 raster fixture.
const armFile='gradient-map-inspect-arm.json';
const armLifetime=30000;
const maxBytes=8192;
const idPattern=/^[0-9a-f]{32}$/;
const bindingKeys='document_id,fixture_id,grant_id,history_id,layer_id,original_document_id,original_history_id,original_layer_id,source_layer_id';

function keys(value) {
  return value && typeof value==='object' && !Array.isArray(value)?Object.keys(value).sort().join(','):'';
}

function validBinding(binding) {
  return keys(binding)===bindingKeys && typeof binding.grant_id==='string' && idPattern.test(binding.grant_id) &&
    typeof binding.fixture_id==='string' && idPattern.test(binding.fixture_id) &&
    ['document_id','history_id','layer_id','original_document_id','original_history_id','original_layer_id','source_layer_id']
      .every(key=>Number.isSafeInteger(binding[key]) && binding[key]>0) && binding.document_id!==binding.original_document_id &&
    binding.layer_id!==binding.source_layer_id;
}

function keyNames(value) {
  if(!value || typeof value!=='object' || Array.isArray(value))return [];
  return Object.keys(value).filter(key=>/^[A-Za-z_][A-Za-z0-9_]{0,39}$/.test(key)).sort().slice(0,24);
}

function rawBytes(value) {
  if(value===undefined)return {type:'missing',state:'unavailable'};
  if(value===null)return {type:'null',state:'unavailable'};
  const tag=Object.prototype.toString.call(value).slice(8,-1);
  let view;
  if(tag==='ArrayBuffer' && Number.isSafeInteger(value.byteLength)) {
    if(value.byteLength===0 || value.byteLength>maxBytes)return {type:tag,state:'length-out-of-range',byte_length:value.byteLength};
    view=new Uint8Array(value);
  }else if(typeof ArrayBuffer.isView==='function' && ArrayBuffer.isView(value)) {
    if(value.byteLength===0 || value.byteLength>maxBytes)return {type:tag,state:'length-out-of-range',byte_length:value.byteLength};
    view=new Uint8Array(value.buffer,value.byteOffset,value.byteLength);
  }else {
    // Do not infer a binary encoding from arbitrary strings or wrappers.
    return {type:Array.isArray(value)?'array':typeof value,state:'unsupported',keys:keyNames(value)};
  }
  if(view.byteLength!==value.byteLength)return {type:tag,state:'unavailable'};
  let hex='';
  for(const byte of view)hex+=byte.toString(16).padStart(2,'0');
  return {type:tag,state:'bytes',byte_length:view.byteLength,hex};
}

function createGradientMapProbe(ps,hostVersion,session,token) {
  const grants=new Set();
  function accepts(request) {
    return hostVersion==='24.0.1' && keys(request)==='expires_at_ms,gradient_map_probe,id,operation,session,token' &&
      request.operation==='inspect' && request.session===session && request.token===token &&
      typeof request.id==='string' && idPattern.test(request.id) && Number.isSafeInteger(request.expires_at_ms) &&
      validBinding(request.gradient_map_probe);
  }
  async function arm(folder,request) {
    let grant;
    try {
      const stored=await(await folder.getEntry(armFile)).read();
      if(stored.length<=2048)grant=JSON.parse(stored);
    }catch(_){}
    const now=Date.now();
    if(keys(grant)!=='binding,expires_at_ms,schema,session' || grant.schema!==1 || grant.session!==session ||
        !Number.isSafeInteger(grant.expires_at_ms) || grant.expires_at_ms>now+armLifetime ||
        request.expires_at_ms<now || grant.expires_at_ms<request.expires_at_ms || !validBinding(grant.binding) ||
        !bindingKeys.split(',').every(key=>grant.binding[key]===request.gradient_map_probe[key]))
      throw Error('Gradient Map diagnostic is not armed for this isolated target');
    return grant;
  }
  function guard(target) {
    const {app,constants}=ps,doc=app.activeDocument;
    const validEnum=constants.LayerKind.GRADIENTMAP!==undefined && constants.DocumentMode.RGB!==undefined &&
      constants.BitsPerChannelType.EIGHT!==undefined;
    const stem='wf6-rgb-ramp-'+target.fixture_id;
    if(!validEnum || app.documents.length!==2 || !doc || doc.id!==target.document_id ||
        ![stem,stem+'.png'].includes(doc.name) || doc.width!==96 || doc.height!==32 ||
        doc.mode!==constants.DocumentMode.RGB || doc.bitsPerChannel!==constants.BitsPerChannelType.EIGHT ||
        doc.activeHistoryState?.id!==target.history_id || doc.layers.length!==2 || doc.activeLayers.length!==1 ||
        doc.layers[0].id!==target.layer_id || doc.layers[1].id!==target.source_layer_id ||
        doc.activeLayers[0].id!==target.layer_id || doc.activeLayers[0].kind!==constants.LayerKind.GRADIENTMAP)
      throw Error('Isolated Gradient Map target no longer matches');
    const original=Array.from(app.documents).find(candidate=>candidate.id===target.original_document_id);
    if(!original || original.activeHistoryState?.id!==target.original_history_id || original.activeLayers.length!==1 ||
        original.activeLayers[0].id!==target.original_layer_id)
      throw Error('Original document snapshot no longer matches');
  }
  async function read(folder,request) {
    if(!accepts(request))throw Error('Invalid Gradient Map diagnostic request');
    const target=request.gradient_map_probe,grant=await arm(folder,request);
    if(grants.has(target.grant_id))throw Error('Gradient Map diagnostic grant already consumed');
    grants.add(target.grant_id);
    guard(target);
    let rows;
    try {
      rows=await ps.action.batchPlay([{_obj:'get',_target:[{_ref:'layer',_id:target.layer_id},
        {_ref:'document',_id:target.document_id}],_options:{dialogOptions:'dontDisplay'}}],{});
    }catch(_) {throw Error('Photoshop could not read the fixed Gradient Map descriptor');}
    const current=await arm(folder,request);
    if(current.expires_at_ms!==grant.expires_at_ms)throw Error('Gradient Map diagnostic grant changed during read');
    guard(target);
    const row=Array.isArray(rows) && rows.length===1?rows[0]:null;
    if(!row || row._obj==='error' || row.layerID!==target.layer_id)throw Error('Fixed Gradient Map descriptor identity is unavailable');
    const adjustments=row.adjustment;
    if(!Array.isArray(adjustments) || adjustments.length!==1 || adjustments[0]?._obj!=='gradientMapClass')
      return {target,adjustment_count:Array.isArray(adjustments)?adjustments.length:null,descriptor:'unavailable'};
    const adjustment=adjustments[0],value=adjustment.legacyContentData;
    return {target,adjustment_count:1,descriptor:'gradientMapClass',descriptor_keys:keyNames(adjustment),
      legacy_content:rawBytes(value)};
  }
  return {accepts,read};
}

module.exports={createGradientMapProbe};
