const assert=require('node:assert/strict');
const createLabels=require('../uxp/offline-probe/labels.js');

function fixture(large=false) {
  const doc={id:70,activeLayers:[]};
  const state={histories:0,commits:0,rollbacks:0,failMove:false,failRollback:false,
    nativeReads:0,domWalks:0,domLookups:0,moves:0};
  const byId=new Map(),children=new Map();
  function setChildren(owner,layers=[]){
    children.set(owner,layers);
    owner.layers=new Proxy(layers,{get(list,key,proxy){
      if(key===Symbol.iterator){
        state.domWalks++;
        return list[Symbol.iterator].bind(list);
      }
      if(typeof key==='string' && /^\d+$/.test(key)){
        state.domLookups++;
        if(state.noLateIndexes && state.moves)throw Error('DOM indices were used after the first move');
      }
      return Reflect.get(list,key,proxy);
    }});
  }
  setChildren(doc);
  function add(id,parent=null,group=false) {
    const layer={id,name:'Layer '+id,parent,kind:group?'group':'pixel',isClippingMask:false};
    if(group)setChildren(layer);
    layer.move=async function(anchor,where){
      state.moves++;
      if(state.failMove)return;
      const from=children.get(this.parent||doc);
      from.splice(from.indexOf(this),1);
      this.parent=anchor.parent;
      const to=children.get(this.parent||doc);
      to.splice(to.indexOf(anchor)+(where==='after'?1:0),0,this);
      if(state.changeClipOnMove)byId.get(state.changeClipOnMove).isClippingMask=true;
    };
    children.get(parent||doc).push(layer);byId.set(id,layer);
    return layer;
  }
  add(1);const a=add(2,null,true);add(3,a);add(4,a);add(5,a);
  const b=add(6,null,true);add(7,b);add(8,b);
  add(9);
  if(large)for(let i=0;i<10;i++){
    const group=add(20+i,null,true),nested=i===0?add(19,group,true):group;
    for(let j=0;j<15;j++)add(1000+i*15+j,j<8?nested:group);
  }
  add(10).isBackgroundLayer=true;
  function readNativeRows(){
    const rows=[];
    function walk(owner,parentLayerID){
      for(const layer of children.get(owner)){
        const group=children.has(layer);
        rows.push({layerID:layer.id,parentLayerID,group:layer.isClippingMask,
          layerSection:{_value:group?'layerSectionStart':'layerSectionContent'}});
        if(group){walk(layer,layer.id);rows.push({layerSection:{_value:'layerSectionEnd'}});}
      }
    }
    walk(doc,-1);
    rows.forEach((row,i)=>{row.itemIndex=rows.length-i;});
    if(state.staleNative){
      const [first,second]=state.staleNative.map(id=>rows.find(row=>row.layerID===id));
      [first.itemIndex,second.itemIndex]=[second.itemIndex,first.itemIndex];
    }
    if(state.missingGroup)delete rows.find(row=>row.layerID===state.missingGroup).group;
    return rows;
  }
  function select(list){doc.activeLayers=list.map(id=>byId.get(id));}
  const ps={app:{activeDocument:doc,documents:[doc]},constants:{
    LayerKind:{GROUP:'group'},ElementPlacement:{PLACEBEFORE:'before',PLACEAFTER:'after'}},
    action:{batchPlay:async descriptors=>descriptors.map(d=>{
      if(d._obj==='select'){
        if(!d.selectionModifier)doc.activeLayers=[];
        doc.activeLayers.push(byId.get(d._target[0]._id));return {};
      }
      if(d._target?.[0]?._property==='numberOfLayers')return {numberOfLayers:readNativeRows().length-1};
      if(d._target?.[0]?._property==='hasBackgroundLayer')return {hasBackgroundLayer:true};
      if(d._obj==='multiGet'){
        state.nativeReads++;
        const rows=readNativeRows(),[properties,range]=d.extendedReference;
        assert.deepEqual(range,{_obj:'layer',index:0,count:rows.length});
        return {list:rows.map(row=>Object.fromEntries(properties.filter(key=>Object.hasOwn(row,key)).map(key=>[key,row[key]])))};
      }
      return {layerID:doc.activeLayers.at(-1).id};
    })},
    core:{executeAsModal:async fn=>{
      state.moves=0;
      const root=children.get(doc).slice(),chosen=doc.activeLayers.slice();
      const saved=[...byId.values()].map(l=>[l,l.parent,children.get(l)?.slice(),l.isClippingMask]);
      return fn({hostControl:{suspendHistory:async()=>++state.histories,resumeHistory:async(id,commit)=>{
        assert.equal(id,state.histories);
        if(commit){++state.commits;return;}
        ++state.rollbacks;
        if(state.failRollback)throw Error('unverified history');
        setChildren(doc,root);doc.activeLayers=chosen;
        for(const [layer,parent,layers,clipped] of saved){
          layer.parent=parent;layer.isClippingMask=clipped;
          if(layers)setChildren(layer,layers);
        }
      }}});
    }}};
  const api=createLabels(ps,'session');
  const run=async(sources,targets,placement='before',patch={})=>{
    select(targets);const target=await api.capture();
    return api.setLabel({command:'layer.moveToTarget',target,move:{source_ids:sources,target_ids:target.layer_ids,placement},
      expires_at_ms:Date.now()+60000,...patch});
  };
  return {state,doc,byId,select,run,api,order:id=>children.get(id?byId.get(id):doc).map(layer=>layer.id)};
}

async function main(){
  for(const change of ['selection','document']){
    const f=fixture();
    f.select([4]);
    Object.defineProperty(f.byId.get(4),'name',{get(){
      if(change==='selection')f.select([5]);else f.doc.id=71;
      return '4';
    }});
    const view=await f.api.inspectLayerMove({mode:'target',source_ids:[1],session:'session',document_id:70});
    assert.deepEqual(view,change==='selection'?{changed_selection:true}:{changed_document:true});
    assert.equal(f.state.histories,0);
  }
  let f=fixture();
  f.select([2,3,9]);
  const mark=await f.api.inspectLayerMove({mode:'mark'});
  assert.deepEqual(mark.source_ids,[2,9]);
  assert.equal(f.state.histories,0);
  await f.run([3,2,9],[8,7]);
  assert.deepEqual(f.order(6),[2,9,7,8]);
  assert.deepEqual(f.order(2),[3,4,5]);
  assert.deepEqual(f.order(),[1,6,10]);
  assert.equal(f.state.histories,1);assert.equal(f.state.commits,1);
  f=fixture();await f.run([9,3,1],[7,8],'after');
  assert.deepEqual(f.order(6),[7,8,1,3,9]);assert.deepEqual(f.order(2),[4,5]);
  f=fixture();await f.run([3],[5],'after');assert.deepEqual(f.order(2),[4,5,3]);
  f=fixture();assert.equal((await f.run([9],[10])).unchanged,true);assert.equal(f.state.histories,0);
  f=fixture();await f.run([3],[10]);assert.deepEqual(f.order(),[1,2,6,9,3,10]);
  for(const [sources,targets,placement,error] of [
    [[3],[10],'after',/背景/],[[2],[4],'before',/子树/],[[1],[4,7],'before',/同一父组/],
    [[10],[3],'before',/背景/],[[30],[1],'before',/已删除/],[[1,1],[4],'after',/参数/]
  ]){
    f=fixture();await assert.rejects(f.run(sources,targets,placement),error);assert.equal(f.state.histories,0);
  }
  for(const [locked,sources,targets] of [[2,[3],[7]],[6,[3],[7]],[3,[3],[7]]]){
    f=fixture();f.byId.get(locked).allLocked=true;await assert.rejects(f.run(sources,targets),/锁/);assert.equal(f.state.histories,0);
  }
  f=fixture();f.byId.get(3).isClippingMask=true;
  await assert.rejects(f.run([4],[9]),/剪贴/);assert.equal(f.state.histories,0);
  f=fixture();await assert.rejects(f.run([1],[4],'after',{target:{session:'old',document_id:70,active_layer_id:4,layer_ids:[4]}}),/目标/);
  f=fixture();await assert.rejects(f.run([1],[4],'after',{expires_at_ms:0}),/超时/);
  f=fixture();f.state.failMove=true;
  await assert.rejects(f.run([1],[4]),e=>!e.resultUnknown && /读回/.test(e.message));
  assert.equal(f.state.rollbacks,1);assert.deepEqual(f.order(),[1,2,6,9,10]);
  f.state.failRollback=true;await assert.rejects(f.run([1],[4]),e=>e.resultUnknown===true);
  assert.equal(f.state.nativeReads,0,'Small documents keep the complete DOM path');

  f=fixture(true);
  const baseline=f.order(19);
  f.state.noLateIndexes=true;
  Object.defineProperty(f.byId.get(1149),'kind',{get(){throw Error('Unrelated DOM layer is inaccessible');}});
  f.select([7]);
  const target=await f.api.inspectLayerMove({mode:'target',source_ids:[1001,1000],session:'session',document_id:70});
  assert.deepEqual(target.source_ids,[1000,1001]);
  assert.equal(target.target_name,'Layer 7');
  f.byId.get(1000).isClippingMask=true; // Moves with its original base.
  await f.run([1001,1000],[7,8],'after');
  assert.deepEqual(f.order(6),[7,8,1000,1001]);
  assert.deepEqual(f.order(19),baseline.slice(2));
  assert.deepEqual(f.doc.activeLayers.map(layer=>layer.id),[1000,1001]);
  assert.equal(f.byId.get(1000).isClippingMask,true);
  assert.equal(f.state.histories,1);
  assert.equal(f.state.commits,1);
  assert.equal(f.state.nativeReads,3,'Inspect, preflight and readback each use one batched native tree');
  assert.equal(f.state.domWalks,0);
  assert.ok(f.state.domLookups<15,'Only source, target and parent DOM objects were requested');

  f=fixture(true);f.byId.get(1000).isClippingMask=true;
  await assert.rejects(f.run([1001],[7]),/剪贴/);
  assert.equal(f.state.histories,0);
  assert.equal(f.state.domWalks,0);

  f=fixture(true);f.state.missingGroup=1149;f.byId.get(1000).isClippingMask=true;
  await assert.rejects(f.run([1001],[7]),/剪贴/);
  assert.equal(f.state.histories,0);
  assert.equal(f.state.nativeReads,1);
  assert.ok(f.state.domWalks>=13,'A missing native clipping flag requires the full DOM tree');

  f=fixture(true);f.byId.get(20).positionLocked=true;
  await assert.rejects(f.run([1001],[7]),/锁/);
  assert.equal(f.state.histories,0);
  assert.equal(f.state.domWalks,0);

  f=fixture(true);f.state.staleNative=[7,8];
  await assert.rejects(f.run([1001],[7]),/图层树已改变/);
  assert.equal(f.state.histories,0);
  assert.equal(f.state.moves,0);

  f=fixture(true);f.state.changeClipOnMove=1148;f.state.noLateIndexes=true;
  await assert.rejects(f.run([1001],[7]),error=>!error.resultUnknown && /读回/.test(error.message));
  assert.deepEqual(f.order(19),baseline);
  assert.equal(f.byId.get(1148).isClippingMask,false);
  assert.equal(f.state.rollbacks,1);
  assert.equal(f.state.commits,0);
  assert.equal(f.state.nativeReads,3,'An unrelated clipping change is detected and rollback reads the full native tree');
  assert.equal(f.state.domWalks,0);
  f.state.failRollback=true;
  await assert.rejects(f.run([1001],[7]),error=>error.resultUnknown===true);
  console.log('PASS layer moves: fixed target, parent/child normalization, 150 nested layers, clipping, locks, expiry, rollback and unknown');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
