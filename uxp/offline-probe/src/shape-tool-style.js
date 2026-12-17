const {sameDescriptor}=require('./core.js');

// Only U tool defaults are writable. Never target the selected content layer.
function validateStyle(value,toolPaint) {
  function color(v) {
    if(v===null)return true;
    if(Array.isArray(v))return v.length===3 && v.every(n=>Number.isInteger(n) && n>=0 && n<=255);
    if(!toolPaint || v?.enabled!==true || !['gradient','pattern'].includes(v.kind))return false;
    toolPaint.validate(v);
    return true;
  }
  if(!value || Object.keys(value).sort().join(',')!=='dash,fill,stroke,width' ||
     !color(value.fill) || !color(value.stroke) || !value.fill && !value.stroke ||
     !Number.isFinite(value.width) || value.width<.1 || value.width>1000 ||
     !['solid','dashed'].includes(value.dash))throw Error('无效的形状工具设置');
  return value;
}
function solid([red,grain,blue]) {
  return {_obj:'solidColorLayer',color:{_obj:'RGBColor',red,grain,blue}};
}
function optionsFor(style,old,toolPaint) {
  const descriptor=value=>Array.isArray(value)?solid(value):toolPaint.build(value);
  const shape=old.shapeStyle || {},stroke=shape.strokeStyle || {};
  return {_obj:'currentToolOptions',geometryToolMode:{_enum:'geometryToolMode',_value:'shape'},makeShapeLayers:true,
    shapeStyle:{_obj:'shapeStyle',fillContents:style.fill?descriptor(style.fill):shape.fillContents || solid([0,0,0]),
      strokeStyle:{strokeStyleVersion:2,...stroke,_obj:'strokeStyle',
        fillEnabled:!!style.fill,strokeEnabled:!!style.stroke,
        strokeStyleLineWidth:{_unit:'pixelsUnit',_value:style.width},
        strokeStyleLineDashSet:style.dash==='dashed'?[4,2].map(_value=>({_unit:'noneUnit',_value})):[],
        strokeStyleContent:style.stroke?descriptor(style.stroke):stroke.strokeStyleContent || solid([0,0,0])}}};
}
function matches(options,style,toolPaint) {
  function color(paint,rgb) {
    if(!rgb)return true;
    if(!Array.isArray(rgb))return toolPaint.matches(paint,rgb);
    const c=paint?.color;
    return paint?._obj==='solidColorLayer' && c?._obj==='RGBColor' &&
      [c.red,c.grain??c.green,c.blue].every((n,i)=>Number.isFinite(n) && Math.abs(n-rgb[i])<.51);
  }
  // Photoshop 24 returns dash multiples as unit doubles, even for a list of plain numbers.
  const multiple=v=>v?._unit==='noneUnit'?v._value:v;
  const shape=options?.shapeStyle,s=shape?.strokeStyle,dash=s?.strokeStyleLineDashSet || [];
  return options?.geometryToolMode?._value==='shape' && options.makeShapeLayers===true &&
    s?.strokeEnabled===!!style.stroke && s.fillEnabled===!!style.fill &&
    color(shape.fillContents,style.fill) && color(s.strokeStyleContent,style.stroke) &&
    s.strokeStyleLineWidth?._unit==='pixelsUnit' && Math.abs(s.strokeStyleLineWidth._value-style.width)<.01 &&
    (style.dash==='dashed'?dash.length===2 && multiple(dash[0])===4 && multiple(dash[1])===2:dash.length===0);
}
async function applyStyle(ps,tool,style,checkTarget,checkLive,toolPaint) {
  validateStyle(style,toolPaint);
  if([style.fill,style.stroke].some(v=>v?.kind==='pattern'))await toolPaint.patterns();
  async function action(descriptor) {
    const [result]=await ps.action.batchPlay([{...descriptor,_options:{dialogOptions:'dontDisplay'}}],{});
    if(!result || result._obj==='error')throw Error('Photoshop 未确认形状工具设置');
    return result;
  }
  const read=async()=>(await action({_obj:'get',_target:[
    {_property:'tool'},{_ref:'application',_enum:'ordinal',_value:'targetEnum'}]})).currentToolOptions;
  const set=to=>action({_obj:'set',_target:[{_ref:tool}],to});
  const live=()=>{if(ps.app.currentTool?.id!==tool)throw Error('形状工具已切换');};
  live();
  const original=await read();
  if(!original?.geometryToolMode || !original.shapeStyle)throw Error('Photoshop 未提供可恢复的形状工具设置');
  const next=optionsFor(style,original,toolPaint);
  await checkTarget();checkLive();live();
  try {
    await set(next);
    const actual=await read();
    live();
    if(!matches(actual,style,toolPaint)){
      const line=actual?.shapeStyle?.strokeStyle;
      const values=[actual?.geometryToolMode?._value,actual?.makeShapeLayers,line?.fillEnabled,line?.strokeEnabled,
        line?.strokeStyleLineWidth,line?.strokeStyleLineDashSet,actual?.shapeStyle?.fillContents?._obj,line?.strokeStyleContent?._obj];
      throw Error('形状工具设置回读不一致 '+JSON.stringify(values).slice(0,240));
    }
  }catch(error){
    try{
      live();
      if(!sameDescriptor(await read(),original)){
        await checkTarget();checkLive();live();
        await set(original);
        if(!sameDescriptor(await read(),original))throw Error('restore');
        live();
      }
    }catch(_){
      const pending=Error('形状工具设置或恢复结果待核对，请检查 U 工具选项');
      pending.resultUnknown=true;throw pending;
    }
    throw error;
  }
}
module.exports={validateStyle,applyStyle};
