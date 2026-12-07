const assert=require('node:assert/strict');
const createLabels=require('../uxp/offline-probe/labels.js');

function fixture() {
  const doc={id:70,layers:[],activeLayers:[]};
  const state={histories:0,commits:0,rollbacks:0,failMove:false,failRollback:false};
  const byId=new Map();
  function add(id,parent=null,group=false) {
    const layer={id,name:'Layer '+id,parent,kind:group?'group':'pixel',isClippingMask:false};
    if(group)layer.layers=[];
    layer.move=async function(anchor,where){
      if(state.failMove)return;
      const from=this.parent?this.parent.layers:doc.layers;
      from.splice(from.indexOf(this),1);
      this.parent=anchor.parent;
      const to=this.parent?this.parent.layers:doc.layers;
      to.splice(to.indexOf(anchor)+(where==='after'?1:0),0,this);
    };
    (parent?parent.layers:doc.layers).push(layer);byId.set(id,layer);
    return layer;
  }
  add(1);const a=add(2,null,true);add(3,a);add(4,a);add(5,a);
  const b=add(6,null,true);add(7,b);add(8,b);
  add(9);add(10).isBackgroundLayer=true;
  function select(list){doc.activeLayers=list.map(id=>byId.get(id));}
  const ps={app:{activeDocument:doc,documents:[doc]},constants:{
    LayerKind:{GROUP:'group'},ElementPlacement:{PLACEBEFORE:'before',PLACEAFTER:'after'}},
    action:{batchPlay:async descriptors=>descriptors.map(d=>{
      if(d._obj==='select'){
        if(!d.selectionModifier)doc.activeLayers=[];
        doc.activeLayers.push(byId.get(d._target[0]._id));return {};
      }
      return {layerID:doc.activeLayers.at(-1).id};
    })},
    core:{executeAsModal:async fn=>{
      const root=doc.layers.slice(),chosen=doc.activeLayers.slice();
      const saved=[...byId.values()].map(l=>[l,l.parent,l.layers?.slice()]);
      return fn({hostControl:{suspendHistory:async()=>++state.histories,resumeHistory:async(id,commit)=>{
        assert.equal(id,state.histories);
        if(commit){++state.commits;return;}
        ++state.rollbacks;
        if(state.failRollback)throw Error('unverified history');
        doc.layers=root;doc.activeLayers=chosen;
        for(const [l,p,children] of saved){l.parent=p;if(children)l.layers=children;}
      }}});
    }}};
  const api=createLabels(ps,'session');
  const run=async(sources,targets,placement='before',patch={})=>{
    select(targets);const target=await api.capture();
    return api.setLabel({command:'layer.moveToTarget',target,move:{source_ids:sources,target_ids:target.layer_ids,placement},
      expires_at_ms:Date.now()+60000,...patch});
  };
  return {state,doc,byId,select,run,api,order:(id)=>Array.from(id?byId.get(id).layers:doc.layers,l=>l.id)};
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
  console.log('PASS layer moves: fixed target, parent/child normalization, hierarchy, relative order, clipping, locks, expiry, rollback and unknown');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
