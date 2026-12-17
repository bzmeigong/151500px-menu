const assert=require('node:assert/strict');
const {validateStyle,applyStyle}=require('../uxp/offline-probe/src/shape-tool-style.js');
const createShapePaint=require('../uxp/offline-probe/src/shape-gradient.js');
const gradient={kind:'gradient',enabled:true,method:'perceptual',
  stops:[{location:0,rgb:[30,40,50],midpoint:40},{location:4096,rgb:[250,240,230],midpoint:50}],
  opacity_stops:[{location:0,opacity:80,midpoint:45},{location:4096,opacity:100,midpoint:50}],
  options:{style:'radial',angle:45,scale:100,align:true,dither:false,reverse:false,offset_x:0,offset_y:0,smoothness:4096}};
const pattern={kind:'pattern',enabled:true,name:'Leaves'};
const style={fill:[20,40,60],stroke:[88,95,102],width:7,dash:'dashed'};
const old={_obj:'currentToolOptions',geometryToolMode:{_enum:'geometryToolMode',_value:'shape'},makeShapeLayers:true,
  shapeStyle:{_obj:'shapeStyle',fillContents:{_obj:'gradientLayer'},strokeStyle:{_obj:'strokeStyle',strokeEnabled:false,
    fillEnabled:true,strokeStyleMiterLimit:10,strokeStyleLineDashSet:[],strokeStyleLineWidth:{_unit:'pixelsUnit',_value:1}}}};
async function run(){
  for(const bad of [{fill:null,stroke:null},{width:0},{width:Infinity},{fill:[1,2,3,4]},
    {stroke:[1,2,-1]},{dash:'other'},{_target:[]}])assert.throws(()=>validateStyle({...style,...bad}));
  for(const shape of ['rectangle','ellipse','polygon','triangle','line']){
    const tool=shape+'Tool';
    let options=old,sets=0,fail=false,switched=false;
    const ps={app:{currentTool:{id:tool}},action:{async batchPlay([d]){
      assert.equal(d._options.dialogOptions,'dontDisplay');
      if(d._target[0]._property==='presetManager')return [{presetManager:[{_obj:'pattern',name:['Leaves']}]}];
      if(d._obj==='get')return [{currentToolOptions:options}];
      assert.equal(d._obj,'set');assert.deepEqual(d._target,[{_ref:tool}]);
      sets++;options=JSON.parse(JSON.stringify(d.to));
      if(shape==='line')options.shapeStyle.strokeStyle.strokeStyleLineDashSet=options.shapeStyle.strokeStyle.strokeStyleLineDashSet?.map(x=>x._value) || [];
      if(fail && options.shapeStyle.strokeStyle.strokeEnabled)options.shapeStyle.strokeStyle.strokeEnabled=false;
      if(switched)ps.app.currentTool.id='moveTool';
      return [{}];
    }}};
    const paint=createShapePaint(ps,'session',()=>{},()=>{}).toolPaint;
    const apply=(s,guard=()=>{})=>applyStyle(ps,tool,s,guard,()=>{},paint);
    await assert.rejects(apply({...style,fill:{...gradient,stops:[]}}),/stops/);
    await assert.rejects(apply({...style,stroke:{...pattern,name:'Missing'}}),/图案/);
    await assert.rejects(apply(style,()=>{throw Error('target changed');}),/target changed/);
    assert.equal(sets,0);
    await apply(style);
    assert.equal(options.shapeStyle.strokeStyle.strokeStyleMiterLimit,10);
    assert.equal(options.shapeStyle.fillContents.color.grain,40);
    assert.deepEqual(options.shapeStyle.strokeStyle.strokeStyleLineDashSet.map(x=>x._value??x),[4,2]);
    await apply({...style,fill:null,dash:'solid'});
    assert.equal(options.shapeStyle.strokeStyle.fillEnabled,false);
    assert.deepEqual(options.shapeStyle.strokeStyle.strokeStyleLineDashSet,[]);
    await apply({...style,stroke:null});
    assert.equal(options.shapeStyle.strokeStyle.strokeEnabled,false);
    for(const [fill,stroke] of [[gradient,pattern],[pattern,gradient]]){
      await apply({...style,fill,stroke});
      assert.equal(options.shapeStyle.fillContents._obj,fill.kind+'Layer');
      assert.equal(options.shapeStyle.strokeStyle.strokeStyleContent._obj,stroke.kind+'Layer');
    }
    options=old;fail=true;
    await assert.rejects(apply(style),/回读/);assert.deepEqual(options,old);
    switched=true;
    const before=sets;
    await assert.rejects(apply(style),err=>err.resultUnknown===true);
    assert.equal(sets,before+1);
  }
  console.log('Canvas shape defaults verified on five tool routes, including cancellation and rollback');
}
run().catch(error=>{console.error(error);process.exitCode=1;});
