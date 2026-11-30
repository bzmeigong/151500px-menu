const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const source=fs.readFileSync('uxp/offline-probe/labels.js','utf8');
const options=source.slice(source.indexOf('  async function clipboardOptions('),source.indexOf('  const stability=createStabilityFixture'));

async function run(mode,{shape=true,effects=false,shapeSaved=false,styleSaved=false,locked=false,changed=false,multi=false}={}){
  let captures=0;
  const layer={id:1,kind:shape?'SOLIDFILL':'PIXEL',allLocked:locked};
  const ids=multi?[1,2]:[1];
  const box={
    ps:{app:{activeDocument:{id:11,mode:'RGB',bitsPerChannel:8,activeLayers:ids.map(id=>({...layer,id}))}},
      constants:{LayerKind:{SOLIDFILL:'SOLIDFILL',GRADIENTFILL:'GRADIENTFILL',PATTERNFILL:'PATTERNFILL'},
        DocumentMode:{RGB:'RGB'},BitsPerChannelType:{EIGHT:8,SIXTEEN:16}},
      action:{batchPlay:async commands=>commands.map(()=>({hasVectorMask:shape}))}},
    captureSelection:async()=>({session:'s',document_id:11,active_layer_id:++captures===2 && changed?9:1,layer_ids:ids}),
    paintClipboard:{available:()=>shapeSaved},caps:{styleClipboard:()=>styleSaved},
    readLayerEffects:async()=>[{layerEffects:effects?{_obj:'layerEffects',dropShadow:{}}:{_obj:'layerEffects',scale:100}}]
  };
  vm.runInNewContext(options+'this.run=clipboardOptions;',box);
  const result=await box.run(mode);
  return Array.from(result.commands);
}

(async()=>{
  assert.deepEqual(await run('copy'),['shape.copyPaint']);
  assert.deepEqual(await run('copy',{shape:false,effects:true}),['copyStyle']);
  assert.deepEqual(await run('copy',{effects:true}),['shape.copyPaint','copyStyle']);
  assert.deepEqual(await run('copy',{shape:false}),[]);
  assert.deepEqual(await run('copy',{multi:true,effects:true}),[]);
  assert.deepEqual(await run('paste',{shapeSaved:true}),['shape.pastePaint']);
  assert.deepEqual(await run('paste',{shapeSaved:true,styleSaved:true,multi:true}),['shape.pastePaint','pasteStyle']);
  assert.deepEqual(await run('paste',{shape:false,shapeSaved:true,styleSaved:true}),['pasteStyle']);
  assert.deepEqual(await run('paste',{locked:true,shapeSaved:true,styleSaved:true}),[]);
  await assert.rejects(run('copy',{changed:true}),/目标已改变/);
  console.log('PASS Caps clipboard options: shape, style, combined, batch, and changed selection');
})().catch(error=>{console.error(error);process.exit(1);});
