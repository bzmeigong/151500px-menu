const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const source=fs.readFileSync('uxp/offline-probe/labels.js','utf8');
const {createClipboardRoutes,paintClipboardPart}=require('../uxp/offline-probe/src/clipboard.js');

async function run(mode,{shape=true,effects=false,shapeSaved=false,styleSaved=false,part='Paint',last,strokeKind='solidColorLayer',locked=false,changed=false,multi=false,legacyMask=false,reads}={}){
  let captures=0, layerReads=0;
  const layer={id:1,kind:shape?'SOLIDFILL':'PIXEL',allLocked:locked};
  const ids=multi?[1,2]:[1];
  const box={
    ps:{app:{activeDocument:{id:11,mode:'RGB',bitsPerChannel:8,get activeLayers(){
      const live=++layerReads===2 && changed && !multi?[9]:ids;
      return live.map(id=>({...layer,id}));
    }}},
      constants:{LayerKind:{SOLIDFILL:'SOLIDFILL',GRADIENTFILL:'GRADIENTFILL',PATTERNFILL:'PATTERNFILL'},
        DocumentMode:{RGB:'RGB'},BitsPerChannelType:{EIGHT:8,SIXTEEN:16}},
      action:{batchPlay:async commands=>{
        if(commands[0]._obj!=='multiGet'){
          reads?.push('mask');return commands.map(()=>({hasVectorMask:shape}));
        }
        const includeMask=commands[0].extendedReference[0].includes('hasVectorMask');
        reads?.push(includeMask?'effects+mask':'effects');
        return commands.map(command=>({layerID:command._target._ref[0]._id,...(!legacyMask && includeMask?{hasVectorMask:shape}:{}),
          AGMStrokeStyleInfo:shape?{strokeStyleContent:{_obj:strokeKind,color:{red:12}}}:null,
          layerEffects:effects?{_obj:'layerEffects',dropShadow:{}}:{_obj:'layerEffects',scale:100}}));
      }}},
    captureSelection:async()=>({session:'s',document_id:11,active_layer_id:++captures===2 && changed?9:1,layer_ids:ids}),
    paintClipboard:{available:()=>shapeSaved,contents:()=>shapeSaved?{part}:null},caps:{styleClipboard:()=>styleSaved},
  };
  const routes=createClipboardRoutes(box.ps,'s',box.captureSelection,box.paintClipboard,box.caps);
  const saved=last??(shapeSaved?'shape.paste'+part:styleSaved?'pasteStyle':'');
  if(saved)routes.rememberClipboardCopy(saved.replace('paste','copy'),{verified:true,count:1});
  const result=await routes.clipboardOptions(mode);
  return Array.from(result.commands);
}

function smartFixture({shape=true,mask=true,style=false,history=true,nested=false}={}){
  const stats={reads:0,modal:0,effectCopies:0},lock={protectAll:false,protectComposite:false,protectPosition:false,protectTransparency:false};
  const group={id:9,kind:'GROUP',parent:null},layer={id:1,kind:shape?'SOLIDFILL':'PIXEL',parent:nested?group:null};
  group.layers=[layer];
  const row={layerID:1,parentLayerID:nested?9:-1,hasVectorMask:mask,layerLocking:lock,
    ...(shape?{adjustment:[{_obj:'solidColorLayer',color:{_obj:'RGBColor',red:15,grain:16,blue:17}}]}:{}),
    ...(mask?{AGMStrokeStyleInfo:{_obj:'strokeStyle',strokeStyleContent:{_obj:'solidColorLayer',color:{red:8}}}}:{}),
    ...(style?{layerEffects:{_obj:'layerEffects',dropShadow:{enabled:true}}}:{})};
  const other={id:2,kind:'PIXEL',parent:null};
  const doc={id:11,mode:'RGB',bitsPerChannel:8,layers:[nested?group:layer,other],activeLayers:[layer],
    activeHistoryState:history?{id:81}:null};
  let afterRead;
  const ps={app:{documents:[doc],activeDocument:doc},constants:{LayerKind:{NORMAL:'PIXEL',GROUP:'GROUP',SOLIDFILL:'SOLIDFILL',GRADIENTFILL:'GRADIENTFILL',PATTERNFILL:'PATTERNFILL'},
    DocumentMode:{RGB:'RGB'},BitsPerChannelType:{EIGHT:8,SIXTEEN:16}},
    core:{executeAsModal:async fn=>{stats.modal++;return fn({isCancelled:false,hostControl:{suspendHistory(){throw Error('Copy must not open history');}}});}},
    action:{batchPlay:async commands=>commands.map(d=>{
      if(d._obj==='copyEffects'){stats.effectCopies++;return {};}
      assert.equal(d._obj,'multiGet');assert.equal(d._target._ref[0]._id,1);
      stats.reads++;
      const value=Object.fromEntries(d.extendedReference[0].filter(k=>k in row).map(k=>[k,structuredClone(row[k])]));
      if(afterRead)afterRead();return value;
    })}};
  const api=require('../uxp/offline-probe/labels.js')(ps,'s');
  const request=()=>({expires_at_ms:Date.now()+3000});
  const smart=payload=>api.clipboardSmartCopy(payload,request());
  const choose=(view,command)=>smart({cache_token:view.cache_token,target:view.target,command});
  return {api,doc,layer,other,group,stats,row,smart,choose,afterRead:fn=>{afterRead=fn;}};
}

async function testSmartCopy(){
  const plain=smartFixture({mask:false});
  const filled=await plain.smart({});
  assert.equal(filled.executed,true);assert.equal(filled.command,'shape.copyFill');assert.equal(filled.verified,true);
  assert.deepEqual(plain.stats,{reads:1,modal:0,effectCopies:0});

  const fixed=smartFixture({style:true});
  const fixedTarget={session:'s',document_id:fixed.doc.id,active_layer_id:fixed.layer.id,layer_ids:[fixed.layer.id]};
  for(const command of ['shape.copyFill','shape.copyStroke','shape.copyStrokeColor','shape.copyPaint']){
    const result=await fixed.smart({command,target:fixedTarget});
    assert.equal(result.command,command);assert.deepEqual(result.target,fixedTarget);assert.equal(result.verified,true);
  }
  assert.deepEqual(fixed.stats,{reads:4,modal:0,effectCopies:0});
  await assert.rejects(fixed.smart({command:'shape.copyFillStyle',target:fixedTarget}),/固定目标复制请求/);
  fixed.doc.activeLayers=[fixed.other];
  await assert.rejects(fixed.smart({command:'shape.copyFill',target:fixedTarget}),/目标已改变/);
  assert.deepEqual(fixed.stats,{reads:4,modal:0,effectCopies:0});

  const styles=smartFixture({shape:false,mask:false,style:true});
  const style=await styles.smart({});
  assert.equal(style.command,'copyStyle');assert.equal(style.executed,true);
  assert.deepEqual(styles.stats,{reads:1,modal:1,effectCopies:1});

  for(const command of ['shape.copyFill','shape.copyStroke','shape.copyStrokeColor','shape.copyPaint','shape.copyFillStyle','copyStyle']){
    const f=smartFixture({style:true,nested:true}),view=await f.smart({});
    assert.equal(view.executed,undefined);assert.ok(view.cache_token);assert.ok(view.commands.includes(command));
    assert.deepEqual(f.stats,{reads:1,modal:0,effectCopies:0});
    const chosen=await f.choose(view,command);
    assert.equal(chosen.command,command);assert.equal(chosen.executed,true);assert.equal(chosen.verified,true);
    const native=command==='copyStyle'||command==='shape.copyFillStyle'?1:0;
    assert.deepEqual(f.stats,{reads:1,modal:native,effectCopies:native},'A cached choice never repeats the source descriptor read');
    await assert.rejects(f.choose(view,command),/过期/);
  }
  for(const change of ['history','document','layer','ancestor','requested-target','offered-command','ttl']){
    const f=smartFixture({nested:true}),view=await f.smart({}),now=Date.now;
    if(change==='history')f.doc.activeHistoryState={id:82};
    if(change==='document')f.doc.id=12;
    if(change==='layer')f.doc.activeLayers=[f.other];
    if(change==='ancestor')f.group.allLocked=true;
    if(change==='requested-target')view.target={...view.target,session:'old'};
    if(change==='ttl'){const future=now()+10001;Date.now=()=>future;}
    try {
      await assert.rejects(f.choose(view,change==='offered-command'?'shape.copyFillStyle':'shape.copyPaint'),/改变|已锁定|过期/);
    }finally{Date.now=now;}
    assert.deepEqual(f.stats,{reads:1,modal:0,effectCopies:0});
  }
  const changed=smartFixture();changed.afterRead(()=>{changed.doc.activeHistoryState={id:82};});
  await assert.rejects(changed.smart({}),/历史已改变/);
  assert.deepEqual(changed.stats,{reads:1,modal:0,effectCopies:0});
  const repeated=smartFixture(),previous=await repeated.smart({}),latest=await repeated.smart({});
  await assert.rejects(repeated.choose(previous,'shape.copyPaint'),/过期/);
  assert.equal((await repeated.choose(latest,'shape.copyPaint')).verified,true);
  assert.deepEqual(repeated.stats,{reads:2,modal:0,effectCopies:0});
  const legacy=smartFixture({history:false,mask:false});
  assert.equal((await legacy.smart({})).verified,true);
  assert.deepEqual(legacy.stats,{reads:2,modal:0,effectCopies:0},'A host without history proof uses fresh copy reads');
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
  const state={paintClipboardPart,caps:{commands:['copyStyle'],styleClipboard:()=>true,execute:async()=>({verified:true,count:1})},
    paintClipboard:{available:()=>true,contents:()=>({part:'Stroke'}),execute:async()=>({verified:true,count:1})}};
  const {doc}=smartFixture();
  const ps={app:{activeDocument:doc},constants:{LayerKind:{SOLIDFILL:'SOLIDFILL'},DocumentMode:{RGB:'RGB'},
    BitsPerChannelType:{EIGHT:8,SIXTEEN:16}},action:{batchPlay:async()=>[{hasVectorMask:true}]}};
  Object.assign(state,createClipboardRoutes(ps,'s',null,state.paintClipboard,state.caps));
  vm.runInNewContext(dispatch+'} this.dispatch=setLabel',state);
  const options=async()=>((await state.clipboardOptions('paste')).commands);
  await state.dispatch({command:'copyStyle'});assert.deepEqual(await options(),['pasteStyle']);
  await state.dispatch({command:'shape.copyStroke'});assert.deepEqual(await options(),['shape.pasteStroke']);
  state.caps.execute=async()=>({verified:true,cancelled:true,count:0});
  await state.dispatch({command:'copyStyle'});assert.deepEqual(await options(),['shape.pasteStroke']);
  state.caps.execute=async()=>{throw Error('copy failed')};
  await assert.rejects(state.dispatch({command:'copyStyle'}));assert.deepEqual(await options(),['shape.pasteStroke']);
  await testSmartCopy();
  console.log('PASS Caps clipboard: direct/choice, single descriptor, native style, expiry, changed target/history/locks, and one-shot cache');
})().catch(error=>{console.error(error);process.exit(1);});
