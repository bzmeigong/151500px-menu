const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const source=fs.readFileSync('uxp/offline-probe/labels.js','utf8');
const options=source.slice(source.indexOf('  async function clipboardOptions('),source.indexOf('  const stability=createStabilityFixture'));

async function run(mode,{shape=true,effects=false,shapeSaved=false,styleSaved=false,part='Paint',last,strokeKind='solidColorLayer',locked=false,changed=false,multi=false,legacyMask=false,reads}={}){
  let captures=0, layerReads=0;
  const layer={id:1,kind:shape?'SOLIDFILL':'PIXEL',allLocked:locked};
  const ids=multi?[1,2]:[1];
  const box={
    session:'s',lastPasteCommand:last??(shapeSaved?'shape.paste'+part:styleSaved?'pasteStyle':''),
    ps:{app:{activeDocument:{id:11,mode:'RGB',bitsPerChannel:8,get activeLayers(){
      const live=++layerReads===2 && changed && !multi?[9]:ids;
      return live.map(id=>({...layer,id}));
    }}},
      constants:{LayerKind:{SOLIDFILL:'SOLIDFILL',GRADIENTFILL:'GRADIENTFILL',PATTERNFILL:'PATTERNFILL'},
        DocumentMode:{RGB:'RGB'},BitsPerChannelType:{EIGHT:8,SIXTEEN:16}},
      action:{batchPlay:async commands=>{reads?.push('mask');return commands.map(()=>({hasVectorMask:shape}));}}},
    captureSelection:async()=>({session:'s',document_id:11,active_layer_id:++captures===2 && changed?9:1,layer_ids:ids}),
    paintClipboard:{available:()=>shapeSaved,contents:()=>shapeSaved?{part}:null},caps:{styleClipboard:()=>styleSaved},
    readLayerEffects:async(_ps,_doc,_ids,includeMask)=>{
      reads?.push(includeMask?'effects+mask':'effects');
      return [{...(!legacyMask && includeMask?{hasVectorMask:shape}:{}),
        AGMStrokeStyleInfo:shape?{strokeStyleContent:{_obj:strokeKind,color:{red:12}}}:null,
        layerEffects:effects?{_obj:'layerEffects',dropShadow:{}}:{_obj:'layerEffects',scale:100}}];
    }
  };
  vm.runInNewContext(options+'this.run=clipboardOptions;',box);
  const result=await box.run(mode);
  return Array.from(result.commands);
}

(async()=>{
  assert.deepEqual(await run('copy'),['shape.copyFill','shape.copyPaint','shape.copyStroke','shape.copyStrokeColor']);
  assert.deepEqual(await run('copy',{shape:false,effects:true}),['copyStyle']);
  assert.deepEqual(await run('copy',{effects:true}),['shape.copyFill','copyStyle','shape.copyFillStyle','shape.copyPaint','shape.copyStroke','shape.copyStrokeColor']);
  const combined=[],fallback=[];
  assert.deepEqual(await run('copy',{effects:true,reads:combined}),['shape.copyFill','copyStyle','shape.copyFillStyle','shape.copyPaint','shape.copyStroke','shape.copyStrokeColor']);
  assert.deepEqual(combined,['effects+mask']);
  assert.deepEqual(await run('copy',{effects:true,legacyMask:true,reads:fallback}),['shape.copyFill','copyStyle','shape.copyFillStyle','shape.copyPaint','shape.copyStroke','shape.copyStrokeColor']);
  assert.deepEqual(fallback,['effects+mask','mask']);
  assert.deepEqual(await run('copy',{effects:true,locked:true}),['copyStyle']);
  assert.deepEqual(await run('copy',{shape:false}),[]);
  assert.deepEqual(await run('copy',{multi:true,effects:true}),[]);
  assert.deepEqual(await run('paste',{shapeSaved:true}),['shape.pastePaint']);
  assert.deepEqual(await run('paste',{shapeSaved:true,styleSaved:true,multi:true}),['shape.pastePaint']);
  assert.deepEqual(await run('paste',{shape:false,shapeSaved:true,styleSaved:true}),[]);
  assert.deepEqual(await run('paste',{locked:true,shapeSaved:true,styleSaved:true}),[]);
  await assert.rejects(run('copy',{changed:true}),/目标已改变/);
  await assert.rejects(run('paste',{changed:true,multi:true,shapeSaved:true}),/目标已改变/);
  assert.deepEqual(await run('paste',{shapeSaved:true,part:'StrokeColor'}),['shape.pasteStrokeColor']);
  assert.deepEqual(await run('paste',{shapeSaved:true,part:'StrokeColor',strokeKind:'gradientLayer'}),[]);
  assert.deepEqual(await run('paste',{shapeSaved:true,styleSaved:true,last:'pasteStyle'}),['pasteStyle']);
  assert.deepEqual(await run('paste',{shapeSaved:true,styleSaved:true,part:'FillStyle'}),['shape.pasteFillStyle']);
  const dispatch=source.slice(source.indexOf('  async function setLabel('),source.indexOf("    if(request.command==='shape.paint'"));
  const state={paintClipboardPart:cmd=>/^shape\.(?:copy|paste)(.+)$/.exec(cmd)?.[1],lastPasteCommand:'',
    caps:{commands:['copyStyle'],execute:async()=>({verified:true,count:1})},
    paintClipboard:{execute:async()=>({verified:true,count:1})}};
  vm.runInNewContext(dispatch+'} this.dispatch=setLabel',state);
  await state.dispatch({command:'copyStyle'});assert.equal(state.lastPasteCommand,'pasteStyle');
  await state.dispatch({command:'shape.copyStroke'});assert.equal(state.lastPasteCommand,'shape.pasteStroke');
  state.caps.execute=async()=>({verified:true,cancelled:true,count:0});
  await state.dispatch({command:'copyStyle'});assert.equal(state.lastPasteCommand,'shape.pasteStroke');
  state.caps.execute=async()=>{throw Error('copy failed')};
  await assert.rejects(state.dispatch({command:'copyStyle'}));assert.equal(state.lastPasteCommand,'shape.pasteStroke');
  console.log('PASS Caps clipboard options: shape, style, combined, batch, and changed selection');
})().catch(error=>{console.error(error);process.exit(1);});
