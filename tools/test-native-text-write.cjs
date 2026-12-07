const assert=require('node:assert/strict');
const createTextTools=require('../uxp/offline-probe/src/text.js');
const clone=value=>JSON.parse(JSON.stringify(value));
const layer=id=>({id,kind:'pixel',visible:true,boundsNoEffects:{left:18,top:25,right:138,bottom:70}});

function fixture(){
  let scene={history:72, selected:11, layers:[layer(11)], row:{layerID:11,name:'Background',layerKind:1,XMPMetadataAsUTF8:''}};
  let restore, fault='';
  const counts={start:0,commit:0,rollback:0,make:0};
  const doc={id:4,width:600,height:400,resolution:144,mode:'rgb',bitsPerChannel:8,
    colorProfileName:'sRGB IEC61966-2.1',saved:true,historyStates:[0]};
  Object.defineProperties(doc,{
    layers:{get:()=>scene.layers},activeLayers:{get:()=>scene.layers.filter(item=>item.id===scene.selected)}
  });
  const face={postScriptName:'Example-Regular',family:'Example',style:'Regular'};
  const ps={app:{activeDocument:doc,documents:[doc],foregroundColor:{rgb:{red:11,green:45,blue:82}},
    fonts:{getByName:id=>id===face.postScriptName?face:null}},
    constants:{DocumentMode:{RGB:'rgb'},BitsPerChannelType:{EIGHT:8},LayerKind:{GROUP:'group'}},
    core:{getActiveTool:async()=>({isModal:false}),executeAsModal:async fn=>fn({isCancelled:false,hostControl:{
      suspendHistory:async()=>{++counts.start;restore=clone(scene);return 'history';},
      resumeHistory:async(id,commit)=>{
        assert.equal(id,'history');
        if(commit){++counts.commit;++scene.history;if(fault==='lost-commit')throw Error('acknowledgement lost');}
        else{++counts.rollback;if(fault==='lost-rollback')throw Error('rollback lost');scene=restore;}
      }
    }})},
    action:{batchPlay:async commands=>commands.map(cmd=>{
      assert.equal(cmd._options.dialogOptions,'silent');
      if(cmd._obj==='get'&&cmd._target[0]._ref==='historyState')return {ID:scene.history};
      if(cmd._obj==='get'&&cmd._target[0]._property==='XMPMetadataAsUTF8')return {XMPMetadataAsUTF8:scene.row.XMPMetadataAsUTF8};
      if(cmd._obj==='multiGet'){assert.equal(cmd._target._ref[0]._id,scene.selected);return clone(scene.row);}
      if(cmd._obj==='make'){
        ++counts.make;assert.equal(cmd._target[0]._ref,'textLayer');
        scene.selected=12;scene.layers.unshift(layer(12));
        scene.row={layerID:12,name:'文字',layerKind:3,textKey:clone(cmd.using),XMPMetadataAsUTF8:'',layerLocking:{protectAll:false}};
        if(fault==='extra-layer')scene.layers.unshift(layer(13));
        return {layerID:12};
      }
      if(cmd._obj==='set'){
        assert.equal(cmd._target[0]._value,'targetEnum');
        scene.row.textKey={...scene.row.textKey,...clone(cmd.to)};
        if(fault==='style' || fault==='lost-rollback')scene.row.textKey.textStyleRange[0].textStyle.fontPostScriptName='wrong';
        if(fault==='kind')scene.row.textKey.textShape[0].char._value='paint';
        return {};
      }
      throw Error(`Unexpected text descriptor ${cmd._obj}`);
    })}}
  const capture=async()=>({session:'session',document_id:doc.id,active_layer_id:scene.selected,layer_ids:[scene.selected]});
  const tools=createTextTools(ps,'session',capture,null,{hostVersion:'24.0.1'});
  const request=(read,text)=>({target:read.target,command:'text.replace',expires_at_ms:Date.now()+5000,text:{revision:read.revision,...text}});
  const initial=()=>tools.read(true,null,false,true,{font:face.postScriptName,family:face.family,size:18.25});
  const draft={new_text:true,position:[.15,.2],value:'甲😀\r尾',origins:[0,0,0,0,0,0],count:1,
    typography_runs:[{range:[1,3],size:21}]};
  return {tools,initial,request,draft,counts,scene:()=>clone(scene),change:value=>{fault=value;},
    drift:()=>{++scene.history;},changeBounds:()=>{doc.activeLayers[0].boundsNoEffects.right+=4;}};
}

async function main(){
  const successful=fixture(),{tools,request,counts,draft}=successful;
  const blank=await successful.initial();assert.equal(blank.plain_text_create,true);
  const created=await tools.replace(request(blank,draft));
  assert.deepEqual(clone(created),{verified:true,count:1,layer_id:12,engine:'native-text-layer',
    new_text_style:{font:'Example-Regular',size:18.25,family:'Example'}});
  assert.deepEqual(counts,{start:1,commit:1,rollback:0,make:1});
  assert.deepEqual(successful.scene().layers.map(l=>l.id),[12,11]);
  const original=successful.scene().row.textKey,identity=[0,1,2,3,4,5];
  assert.equal(original.textStyleRange[1].from,1);assert.equal(original.textStyleRange[1].to,3);
  const point=await tools.read(true);
  assert.deepEqual(clone(point.native_text_shape),{kind:'paint',document_size:[600,400],box_size:[120,45],origin:[.03,.0625]});
  const geometry={value:original.textKey,origins:identity,count:0};
  await tools.replace(request(point,{...geometry,text_kind:'box',box_size:point.native_text_shape.box_size}));
  const boxed=successful.scene().row.textKey;
  assert.equal(boxed.textShape[0].char._value,'box');
  assert.equal(boxed.textShape[0].bounds.right,120);
  assert.equal(boxed.textClickPoint.horizontal._value,3);assert.equal(boxed.textClickPoint.vertical._value,6.25);
  assert.deepEqual(boxed.textStyleRange,original.textStyleRange);
  assert.deepEqual(boxed.paragraphStyleRange,original.paragraphStyleRange);
  const paragraph=await tools.read(true);
  await tools.replace(request(paragraph,{...geometry,text_kind:'paint'}));
  assert.equal(successful.scene().row.textKey.textShape[0].char._value,'paint');
  assert.equal(successful.scene().row.textKey.textKey,'甲😀\r尾');
  assert.deepEqual(counts,{start:3,commit:3,rollback:0,make:1});
  const oldBounds=await tools.read(true);successful.changeBounds();
  await assert.rejects(tools.replace(request(oldBounds,{...geometry,text_kind:'box',box_size:[120,45]})),/边界已改变/);
  assert.equal(counts.start,3);
  const beforeKindFault=successful.scene();successful.change('kind');
  const editable=await tools.read(true);
  await assert.rejects(tools.replace(request(editable,{...geometry,text_kind:'box',box_size:[120,45]})),/读回不一致/);
  assert.deepEqual(successful.scene(),beforeKindFault);
  assert.equal(counts.rollback,1);

  const changed=fixture(),stale=await changed.initial();changed.drift();
  await assert.rejects(changed.tools.replace(changed.request(stale,changed.draft)),/已改变/);
  assert.equal(changed.counts.make,0);
  for(const failure of ['extra-layer','style','lost-rollback','lost-commit']){
    const test=fixture(),read=await test.initial(),before=test.scene();test.change(failure);
    const unknown=failure.startsWith('lost-');
    await assert.rejects(test.tools.replace(test.request(read,test.draft)),error=>Boolean(error.resultUnknown)===unknown);
    assert.equal(test.counts.make,1);
    if(!unknown){assert.equal(test.counts.rollback,1);assert.deepEqual(test.scene(),before);}
  }
  console.log('Native text creation and shape conversion passed simulated target, UTF-16, history and rollback checks');
}

main().catch(error=>{console.error(error);process.exitCode=1;});
