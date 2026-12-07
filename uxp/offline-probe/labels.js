// Experimental executor: only fixed-target labels, no arbitrary scripts.
const {extendedLabelColors,selectionKind,selectionQuickMask,nativeSelectionContext,nativeCapture}=require('./src/layer-context.js');
const createLayerSearch=require('./src/search.js');
const {readLayerEffects,createStabilityFixture}=require('./src/core.js');
const {createLayerMove,createCapsActions}=require('./src/labels-sort.js');
const createShapePaint=require('./src/shape-gradient.js');
const {createClipboardRoutes,createPaintClipboard,paintClipboardPart}=require('./src/clipboard.js');

module.exports = function createLabels(ps, session, options={}) {
  const nativeSelection=options.nativeSelection===true;
  const extendedColors=extendedLabelColors(options.hostVersion);
  const layerSearch=createLayerSearch(ps,session,captureSelection);
  const textTools=createTextTools(ps,session,captureSelection,creationTree,options);
  const layerMove=createLayerMove(ps,session,captureSelection,creationTree);
  const layerView=createLayerView(ps,session,captureSelection);
  // A bounded work-planning hint only. Every result still reads and validates
  // current identity/count/locks; this never supplies target capabilities.
  const nativePlan={total:null,single:true};
  const caps=createCapsActions(ps,session,capture,selectionContext,capsTree,captureSelection,nativeSelection);
  const colors = new Set(['none','red','orange','yellowColor','grain','blue','violet','gray','seafoam','indigo','magenta','fuchsia']);
  const shapePaint=createShapePaint(ps,session,capture,selectionContext,options.legacyPreview===true);
  const paintClipboard=createPaintClipboard(ps,session,captureSelection,selectionContext,creationTree,shapePaint);
  const {clipboardOptions,clipboardSmartCopy,clearChoice,rememberClipboardCopy}=
    createClipboardRoutes(ps,session,captureSelection,paintClipboard,caps,setLabel);
  const stability=createStabilityFixture(ps,session,capture,documentTarget);
  const quickCommands=['layer.new','layer.solid','layer.group','adjustment.curves',
    'adjustment.hueSaturation','adjustment.colorBalance','adjustment.blackWhite'];
  const shapeTools=new Map([
    ['tool.rectangle','rectangleTool'],['tool.ellipse','ellipseTool'],['tool.triangle','triangleTool'],
    ['tool.polygon','polygonTool'],['tool.line','lineTool']
  ]);
  // Scalar lookup hints only, bounded for long sessions. A hint never supplies
  // metadata or membership: its exact ID must match in a NEW sibling collection
  // on every read. Reorder/delete/undo simply fall back to the original scan.
  const positionHints=new Map(),positionHintLimit=2048;
  let nativeHintsRetryAt=0;
  // Modal creation and Caps transactions use topology by default. Cut move
  // can request names and locks. Section ends are structural records.
  async function creationTree(doc,{minimum=1,clipping=false,moveInfo=false}={}) {
    const target=[{_ref:'document',_id:doc.id}];
    const [n,bg]=await ps.action.batchPlay(['numberOfLayers','hasBackgroundLayer'].map(key=>({_obj:'get',
      _target:[{_ref:'property',_property:key},...target],_options:{dialogOptions:'dontDisplay'}})),{});
    const count=n && n.numberOfLayers;
    if(!Number.isInteger(count)||count<0||count>4096)throw Error('Native tree range unavailable');
    if(moveInfo && typeof bg?.hasBackgroundLayer!=='boolean')throw Error('Native background flag unavailable');
    const background=typeof bg?.hasBackgroundLayer==='boolean'?bg.hasBackgroundLayer:!!doc.layers[doc.layers.length-1]?.isBackgroundLayer,first=background?0:1,total=count+(background?1:0);
    if(total<minimum)return null;
    const properties=['layerID','parentLayerID','layerSection','itemIndex'];
    if(clipping)properties.push('group'); // Action Manager's clipping flag, independent of layer section.
    if(moveInfo)properties.push('background','layerLocking','name');
    const [result]=await ps.action.batchPlay([{_obj:'multiGet',_target:{_ref:target},
      extendedReference:[properties,{_obj:'layer',index:first,count:total}],
      options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'dontDisplay'}}],{});
    if(!result||!Array.isArray(result.list)||result.list.length!==total)throw Error('Incomplete native tree');
    const records=result.list.slice().sort((a,b)=>(b&&b.itemIndex)-(a&&a.itemIndex));
    const ids=new Set(),groups=new Map(),stack=[],order=[];
    for(let i=0;i<records.length;i++) {
      const row=records[i],section=row && row.layerSection && row.layerSection._value;
      // AM references start at zero when a Background exists; the returned
      // itemIndex is still one-based (including group end records).
      if(!row||row.itemIndex!==total-i)throw Error('Invalid native tree indices');
      if(section==='layerSectionEnd') {
        if(!stack.length)throw Error('Unbalanced native tree');
        stack.pop();continue;
      }
      if(!['layerSectionStart','layerSectionContent'].includes(section)||!Number.isInteger(row.layerID)||row.layerID<=0||ids.has(row.layerID)||
          !Number.isInteger(row.parentLayerID)||(row.parentLayerID>0?row.parentLayerID:null)!==(stack.length?stack[stack.length-1]:null))
        throw Error('Invalid native tree membership');
      if(clipping && typeof row.group!=='boolean')throw Error('Native clipping flag unavailable');
      if(moveInfo){
        const locks=row.layerLocking;
        if(typeof row.name!=='string'||typeof row.background!=='boolean'||
           row.background!==(background && i===total-1)||(row.background && section!=='layerSectionContent')||
           typeof locks?.protectAll!=='boolean'||typeof locks?.protectPosition!=='boolean')
          throw Error('Native move metadata unavailable');
      }
      ids.add(row.layerID);order.push(row.layerID);groups.set(row.layerID,section==='layerSectionStart');
      if(section==='layerSectionStart')stack.push(row.layerID);
    }
    if(stack.length||!order.length)throw Error('Unbalanced native tree');
    return {order,groups,rows:records.filter(row=>row.layerSection._value!=='layerSectionEnd')};
  }
  async function capsTree(doc,options) {
    const tree=await creationTree(doc,options);
    if(!tree)return null;
    // Full fresh tree supplies lookup indices only. The feedback reader still
    // verifies each hint against a fresh DOM collection and exact layer ID.
    const positions=new Map();
    for(const row of tree.rows) {
      const parent=row.parentLayerID>0?row.parentLayerID:null;
      const index=positions.get(parent)||0;positions.set(parent,index+1);
      rememberPosition(doc.id+':'+(parent===null?'root':parent)+':'+row.layerID,index);
    }
    return tree;
  }
  function rememberPosition(key,index) {
    positionHints.delete(key);positionHints.set(key,index);
    if(positionHints.size>positionHintLimit)positionHints.delete(positionHints.keys().next().value);
  }
  // DOM-only, read-only metadata. No batchPlay, executeAsModal, pixels or
  // thumbnails on the menu path. The executor uses this same eligibility rule.
  function selectionContext(quickOnly=false,onPositionMiss=null) {
    const reader=readSelectionContext(quickOnly,onPositionMiss);
    let step;do {step=reader.next();}while(!step.done);
    return step.value;
  }
  // The same reader supplies synchronous transaction validation and cooperative
  // background/menu snapshots. Yield only between completed property reads;
  // retain all original checks, including the final fresh selection identity.
  function* readSelectionContext(quickOnly=false,onPositionMiss=null,host=ps) {
    if (!host.app.documents.length) return {session,document_id:null,layer_ids:[],kind:'none',mask:0};
    const doc=host.app.activeDocument,sourceSelection=doc.activeLayers,selected=[],k=host.constants.LayerKind;
    for(let i=0;i<sourceSelection.length;i++){selected.push(sourceSelection[i]);if(i%4===3)yield;}
    // Host-backed DOM getters are costly. Reuse reads only within this one
    // snapshot, never across requests or the final selection identity check.
    // Cross-read position hints are separately revalidated against fresh IDs.
    const properties=new Map(),siblingLists=new Map();
    function read(layer,key) {
      let values=properties.get(layer);
      if(!values) {values=Object.create(null);properties.set(layer,values);}
      if(!Object.prototype.hasOwnProperty.call(values,key))values[key]=layer[key];
      return values[key];
    }
    function* siblings(parent) {
      if(!siblingLists.has(parent)) {
        const source=parent?read(parent,'layers'):doc.layers;
        // This fresh Photoshop Layers collection captures the ordered sibling
        // IDs. Indexing constructs a host-backed Layer, so materialize only
        // the indices required by membership, adjacency and edge checks.
        // The source and objects live for this snapshot only, never across
        // requests; every selected member and the final identity are verified.
        const count=source.length,objects=new Map();
        // Tiny lists and large selections keep the original host-read path:
        // materialization has little avoidable cost in those cases.
        const eager=count<=8 || selected.length>count/2?[]:null;
        if(eager)for(let i=0;i<count;i++){eager.push(source[i]);if(i%4===3)yield;}
        const at=index=>{
          if(eager)return eager[index];
          if(!objects.has(index))objects.set(index,source[index]);
          return objects.get(index);
        };
        const prefix=doc.id+':'+(parent?read(parent,'id'):'root')+':';
        siblingLists.set(parent,{length:count,at,original:!!eager,raw:eager,
          parentId:parent?read(parent,'id'):null,
          idAt(index) {
            const id=read(at(index),'id');rememberPosition(prefix+id,index);return id;
          },
          hintedIndex(id) {
            const index=positionHints.get(prefix+id);
            return Number.isInteger(index) && index>=0 && index<count && this.idAt(index)===id?index:-1;
          },
          findIndex(predicate){for(let i=0;i<count;i++)if(predicate(at(i)))return i;return -1;}});
      }
      return siblingLists.get(parent);
    }
    function* singlePosition(order,id) {
      if(order.original){for(let i=0;i<order.length;i++){
        if(read(order.at(i),'id')===id)return i;if(i%4===3)yield;
      }return -1;}
      if(!order.length)return -1;
      const hinted=order.hintedIndex(id);if(hinted>=0)return hinted;
      if(order.idAt(0)===id)return 0;
      const last=order.length-1,edge=order.at(last);
      if(order.idAt(last)===id)return last;
      if(last>0 && read(edge,'isBackgroundLayer') && order.idAt(last-1)===id)return last-1;
      positionMiss(order);
      for(let i=0;i<order.length;i++){
        if(order.idAt(i)===id)return i;if(i%4===3)yield;
      }
      return -1;
    }
    function positionMiss(order) {
      if(onPositionMiss && order.length>=32)onPositionMiss({session,document_id:doc.id,
        layer_ids:ids,parent_id:order.parentId,sibling_count:order.length});
    }
    function layerKind(layer) {
      const background=read(layer,'isBackgroundLayer');
      return selectionKind(k,background?undefined:read(layer,'kind'),background);
    }
    const kinds=[];
    for(let i=0;i<selected.length;i++) {kinds.push(layerKind(selected[i]));if(i%4===3)yield;}
    const ids=[];for(let i=0;i<selected.length;i++){ids.push(read(selected[i],'id'));if(i%4===3)yield;}
    ids.sort((a,b)=>a-b);const background=kinds.includes('background');
    const parents=[];
    for(let i=0;i<selected.length;i++) {parents.push(read(selected[i],'parent'));if(i%4===3)yield;}
    const parentIds=parents.map(parent=>parent?read(parent,'id'):null);
    const sameParent=parentIds.every(id=>id===parentIds[0]);
    let locked=false,parentLocked=false;
    let lockReads=0;
    for(const layer of selected) {
      for(let node=layer,depth=0;node && depth<=64;node=read(node,'parent'),depth++) {
        const allLocked=read(node,'allLocked');
        if(depth<64 && (allLocked || read(node,'positionLocked')))locked=true;
        if(depth>0 && allLocked)parentLocked=true;
        if(++lockReads%4===0)yield;
      }
    }
    let mask=0,singleIndex;
    if(!quickOnly && selected.length && !kinds.includes('unknown')) {
      if(!background)mask|=2;
      if(selected.length===1) {
        const active=selected[0],order=yield* siblings(parents[0]);
        if(read(active,'kind')===k.GROUP) {if(read(active,'layers').length)mask|=1;}
        else {
          const index=yield* singlePosition(order,ids[0]);
          singleIndex=index;
          if(index>=0 && ((index>0 && read(order.at(index-1),'kind')!==k.GROUP) ||
              (index+1<order.length && read(order.at(index+1),'kind')!==k.GROUP)))mask|=1;
        }
      }
      if(!background && !locked && sameParent) {
        const order=yield* siblings(parents[0]),selectedIds=new Set(ids);
        // Photoshop sibling IDs are unique. A single ordinary layer was
        // already located for adjacency above; do not read every remaining
        // sibling ID again just to establish membership. Groups/multi-select
        // still establish membership, stopping once every selected ID is found.
        if(!order.original && singleIndex===undefined && ids.length===1)singleIndex=yield* singlePosition(order,ids[0]);
        let chosenCount=singleIndex===undefined?0:(singleIndex<0?0:1);
        if(order.original){chosenCount=0;for(let i=0;i<order.length;i++){
          if(selectedIds.has(read(order.at(i),'id')))chosenCount++;if(i%4===3)yield;
        }}
        else if(singleIndex===undefined && order.length) {
          const found=new Set(),first=order.idAt(0),last=order.idAt(order.length-1);
          if(selectedIds.has(first))found.add(first);
          if(selectedIds.has(last))found.add(last);
          for(let i=0;i<ids.length;i++){
            const id=ids[i];if(!found.has(id) && order.hintedIndex(id)>=0)found.add(id);if(i%4===3)yield;
          }
          if(found.size<ids.length)positionMiss(order);
          const reverse=selectedIds.has(last) && !selectedIds.has(first);
          for(let i=reverse?order.length-1:0;found.size<ids.length && i>=0 && i<order.length;i+=reverse?-1:1) {
            const id=order.idAt(i);if(selectedIds.has(id))found.add(id);
            if(i%4===3)yield;
          }
          chosenCount=found.size;
        }
        if(chosenCount===ids.length) {
          // To establish an edge, stop at the first unselected non-background
          // layer. There is no need to query every sibling's expensive
          // isBackgroundLayer getter; unusual background positions still work.
          function* atEdge(bottom) {
            let count=0;
            for(let i=bottom?order.length-1:0;i>=0 && i<order.length;i+=bottom?-1:1) {
              const layer=order.at(i);
              if(selectedIds.has(read(layer,'id'))) {if(++count===ids.length)return true;}
              else if(!read(layer,'isBackgroundLayer'))return false;
              if(i%4===3)yield;
            }
            return false;
          }
          if(!(yield* atEdge(false)))mask|=4;
          if(!(yield* atEdge(true)))mask|=8;
        }
      }
    }
    if(host.app.activeDocument.id!==doc.id || Array.from(doc.activeLayers,l=>l.id).sort((a,b)=>a-b).join(',')!==ids.join(','))
      throw Error('Layer context changed during read');
    const quickMask=selectionQuickMask(host.constants,doc.mode,doc.bitsPerChannel,ids,kinds,background,locked,parentLocked,sameParent);
    return {session,document_id:doc.id,layer_ids:ids,selection_count:ids.length,
      kind:kinds.every(kind=>kind===kinds[0])?(kinds[0] || 'none'):'mixed',
      types:[...new Set(kinds)],background,locked,same_parent:sameParent,mask,quick_mask:quickMask};
  }
  async function selectionContextFresh(checkpoint=null) {
    if(nativeSelection)return nativeSelectionContext(ps,session,readSelectionContext,checkpoint,true,nativePlan);
    async function read(onMiss=null) {
      if(!checkpoint)return selectionContext(false,onMiss);
      await checkpoint();
      const reader=readSelectionContext(false,onMiss);
      let step;do {step=reader.next();await checkpoint();}while(!step.done);
      return step.value;
    }
    // Warm hints, small lists, edges and majority selections keep the original
    // synchronous DOM path. Only a genuine large-list miss requests native IDs.
    if(Date.now()<nativeHintsRetryAt)return read();
    let missing;const miss={};
    try {return await read(value=>{missing=value;throw miss;});}
    catch(error) {if(error!==miss)throw error;}
    let hints=[];
    try {
      const target=[{_ref:'document',_id:missing.document_id}];
      const [size]=await ps.action.batchPlay([{_obj:'get',_target:[
        {_ref:'property',_property:'numberOfLayers'},...target],_options:{dialogOptions:'dontDisplay'}}],{});
      // Bound native work before asking for the list, including group markers.
      // Unsupported, malformed or huge documents safely use the original scan.
      const count=size && size.numberOfLayers;
      if(Number.isInteger(count) && count>0 && count<=4096) {
        const [result]=await ps.action.batchPlay([{_obj:'multiGet',_target:{_ref:target},
          extendedReference:[['layerID','parentLayerID','layerSection','itemIndex'],{_obj:'layer',index:1,count}],
          options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'dontDisplay'}}],{});
        if(!result || !Array.isArray(result.list) || result.list.length>4096)throw Error('Native position hints unavailable');
        const rows=[],seenIds=new Set(),seenIndices=new Set();
        for(const row of result.list) {
          const section=row && row.layerSection && row.layerSection._value;
          if(section==='layerSectionEnd')continue;
          if(!row || !['layerSectionContent','layerSectionStart'].includes(section) ||
              !Number.isInteger(row.layerID) || row.layerID<=0 || !Number.isInteger(row.parentLayerID) ||
              !Number.isInteger(row.itemIndex) || row.itemIndex<=0 || seenIds.has(row.layerID) || seenIndices.has(row.itemIndex))
            throw Error('Incomplete native position hints');
          seenIds.add(row.layerID);seenIndices.add(row.itemIndex);
          if((row.parentLayerID>0?row.parentLayerID:null)===missing.parent_id)rows.push(row);
        }
        rows.sort((a,b)=>b.itemIndex-a.itemIndex);
        if(rows.length<=missing.sibling_count)hints=rows.map((row,index)=>[row.layerID,index]);
      }
    } catch(_) {nativeHintsRetryAt=Date.now()+5000;}
    // Async read completion may follow a user selection/document change.
    // Never refresh old capabilities or apply hints to a different identity.
    if(!selectionMatches(missing))throw Error('Layer context changed during read');
    const prefix=missing.document_id+':'+(missing.parent_id===null?'root':missing.parent_id)+':';
    for(const [id,index] of hints)rememberPosition(prefix+id,index);
    // Large lists can exceed the LRU capacity; retain selected hints last.
    const selectedIds=new Set(missing.layer_ids);
    for(const [id,index] of hints)if(selectedIds.has(id))rememberPosition(prefix+id,index);
    // Fetch NEW DOM objects/properties after the await. Native values are only
    // candidate indices: hintedIndex still verifies each exact fresh DOM ID.
    return read();
  }
  async function capture() {
    if(nativeSelection)return nativeCapture(ps,session);
    if (!ps.app.documents.length) throw Error('No document');
    const doc = ps.app.activeDocument;
    const ids = doc.activeLayers.map(layer => layer.id).sort((a,b)=>a-b);
    if(ids.length===1) {
      // A single selected layer is necessarily the active layer. Keep the
      // fresh document/selection readback, avoid a host batchPlay round trip.
      if(ps.app.activeDocument.id!==doc.id || doc.activeLayers.map(layer=>layer.id).join(',')!==ids.join(','))
        throw Error('Target changed or no selected layers');
      return {session,document_id:doc.id,active_layer_id:ids[0],layer_ids:ids};
    }
    const [active] = await ps.action.batchPlay([{_obj:'get',_target:[
      {_ref:'property',_property:'layerID'},{_ref:'layer',_enum:'ordinal',_value:'targetEnum'}]}], {});
    if (ps.app.activeDocument.id !== doc.id || !ids.length || !ids.includes(active.layerID))
      throw Error('Target changed or no selected layers');
    return {session, document_id:doc.id, active_layer_id:active.layerID, layer_ids:ids};
  }
  async function captureSelection() {
    if(nativeSelection)return nativeCapture(ps,session);
    if(!ps.app.documents.length)throw Error('No document');
    const doc=ps.app.activeDocument;
    if(doc.activeLayers.length<8)return capture();
    try {
      const [chosen,active]=await ps.action.batchPlay([
        {_obj:'get',_target:[{_ref:'property',_property:'targetLayersIDs'},{_ref:'document',_id:doc.id}],_options:{dialogOptions:'dontDisplay'}},
        {_obj:'get',_target:[{_ref:'property',_property:'layerID'},{_ref:'layer',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'dontDisplay'}}
      ],{});
      const refs=chosen?.targetLayersIDs;
      if(!Array.isArray(refs) || !refs.length || refs.some(v=>v?._ref!=='layer' || !Number.isInteger(v._id) || v._id<=0))throw Error('Native selection unavailable');
      const ids=refs.map(v=>v._id).sort((a,b)=>a-b);
      if(new Set(ids).size!==ids.length || ids.length!==doc.activeLayers.length || !ids.includes(active?.layerID) || ps.app.activeDocument.id!==doc.id)throw Error('Native selection identity invalid');
      return {session,document_id:doc.id,active_layer_id:active.layerID,layer_ids:ids};
    } catch(_) {return capture();} // Read-only compatibility fallback, never a write retry.
  }
  function selectionMatches(value) {
    if(!value || value.session!==session || !Array.isArray(value.layer_ids) || !ps.app.documents.length)return false;
    const doc=ps.app.activeDocument;
    const ids=Array.from(doc.activeLayers,l=>l.id).sort((a,b)=>a-b);
    return ps.app.activeDocument.id===doc.id && doc.id===value.document_id && ids.join(',')===value.layer_ids.join(',');
  }
  async function inheritedLabels(actual,host=ps) {
    const doc=host.app.activeDocument,selected=Array.from(doc.activeLayers),known=new Map();
    if(doc.id!==actual.document_id || selected.map(l=>l.id).sort((a,b)=>a-b).join(',')!==actual.layer_ids.join(','))
      throw Error('Label inheritance target changed');
    let inherited=0;
    for(const layer of selected) {
      let parent=layer.parent,colored=false;const path=[],seen=new Set();
      while(parent) {
        const id=parent.id;
        if(!Number.isInteger(id)||id<=0||seen.has(id))throw Error('Invalid label parent chain');
        seen.add(id);
        if(known.has(id)){colored=known.get(id);break;}
        const result=await host.action.batchPlay([{_obj:'get',_target:[{_ref:'property',_property:'color'},
          {_ref:'layer',_id:id},{_ref:'document',_id:doc.id}],_options:{dialogOptions:'dontDisplay'}}],{});
        const value=result?.[0]?.color?._value;
        if(!Array.isArray(result) || result.length!==1 || result[0]?._obj==='error' || typeof value!=='string' || !value)
          throw Error('Parent label readback unavailable');
        path.push(id);
        if(value!=='none'){colored=true;break;}
        parent=parent.parent;
      }
      for(const id of path)known.set(id,colored);
      if(colored)inherited++;
    }
    if(!selectionMatches(actual))throw Error('Label inheritance target changed');
    return inherited;
  }
  async function setLabel(request,previewIO=null) {
    if(request.command==='text.replace'||request.command==='text.proof')return textTools.replace(request);
    if(request.command==='text.split')return textTools.split(request);
    if(request.command==='layer.moveToTarget')return layerMove.execute(request);
    if(request.command==='layer.focus')return layerSearch.focus(request);
    if(request.command==='layer.frame')return layerView.frame(request,previewIO);
    if(request.command==='layer.thumbnail')throw Error('非静默缩略图已停用，未提交操作');
    if(request.command==='stability.internal')return stability.execute(request,setLabel);
    const part=paintClipboardPart(request.command);
    if(request.command==='copyStyle' || part && request.command.startsWith('shape.copy')){
      clearChoice();
      const result=await (part?paintClipboard:caps).execute(request);
      rememberClipboardCopy(request.command,result);
      return result;
    }
    if(part || request.command==='gradient.pasteLayers')return paintClipboard.execute(request);
    if(caps.commands.includes(request.command))return caps.execute(request);
    if(request.command==='shape.paint' || request.command==='shape.preview')return shapePaint.apply(request,previewIO);
    const command = request.command || 'label';
    const quickIndex=quickCommands.indexOf(command);
    const tool=shapeTools.get(command);
    if (!tool && !['label','select','moveToTop','moveToBottom'].includes(command) && quickIndex<0) throw Error('Unknown command');
    if (command === 'label' && !colors.has(request.color)) throw Error('Unknown label color');
    if(command==='label' && ['seafoam','indigo','magenta','fuchsia'].includes(request.color) && !extendedColors)throw Error('此标签颜色需要Photoshop25.2或更新版本');
    const expected = request.target;
    if (!expected || expected.session !== session) throw Error('Plugin session changed');
    if(tool)return selectShapeTool(request,expected,tool);
    const started=Date.now(),timings={};
    return ps.core.executeAsModal(async context => {
      timings.modal_wait_ms=Date.now()-started;
      if (context.isCancelled || Date.now() > request.expires_at_ms) throw Error('Cancelled or expired');
      let stageStarted=Date.now();
      const actual = await capture();
      if (actual.document_id !== expected.document_id || actual.active_layer_id !== expected.active_layer_id ||
          !Array.isArray(expected.layer_ids) || actual.layer_ids.join(',') !== expected.layer_ids.join(','))
        throw Error('Document or layer target changed');
      if (context.isCancelled || Date.now() > request.expires_at_ms) throw Error('Cancelled or expired');
      timings.target_ms=Date.now()-stageStarted;stageStarted=Date.now();
      // A locked Background has no color property in PS 24. Setting it as a
      // layer converts it and allocates a new ID. Reject the whole selection
      // before history/write rather than silently unlocking or partially coloring.
      if (command === 'label' && ps.app.activeDocument.activeLayers.some(layer => layer.isBackgroundLayer))
        throw Error('背景图层不支持颜色标签，请先解锁背景图层；本次未修改任何图层');
      // Creation needs its own mask, not neighbouring-layer/sort capabilities.
      // All document/selection/type/lock/mode/depth checks remain fresh.
      const eligibility=selectionContext(quickIndex>=0),bit={select:1,label:2,moveToTop:4,moveToBottom:8}[command];
      if(quickIndex>=0 ? !(eligibility.quick_mask & (1<<quickIndex)) : !(eligibility.mask & bit))throw Error(quickIndex>=0?
        '当前文档模式／位深或选择不支持此操作；打组需同一父组、非背景且未锁定':command==='label'?'当前图层类型未识别，未修改图层':
        command==='select'?'当前选择没有可选的组内／相邻图层':
        '当前选择不可排序：背景、位置锁定、跨组选择或已经位于目标位置');
      timings.eligibility_ms=Date.now()-stageStarted;stageStarted=Date.now();
      const history = await context.hostControl.suspendHistory({documentID:actual.document_id,name:quickIndex>=0?'Menu '+command:'Menu layer label'});
      timings.history_open_ms=Date.now()-stageStarted;stageStarted=Date.now();
      try {
        if(quickIndex>=0) {
          const doc=ps.app.activeDocument,k=ps.constants.LayerKind;
          const kinds=[k.NORMAL,k.SOLIDFILL,k.GROUP,k.CURVES,k.HUESATURATION,k.COLORBALANCE,k.BLACKANDWHITE];
          // Reuse original type reads inside this modal; reread the actual
          // tree/order and every new node, without another full anchor walk.
          const knownGroups=new Map(),knownLayers=new Map(),largeTree={};let visited=0;
          function allIds(layers,bounded=false) {return Array.from(layers).flatMap(l=>{
            if(bounded && visited>=32)throw largeTree;
            visited++;
            const id=l.id,group=knownGroups.has(id)?knownGroups.get(id):l.kind===k.GROUP;
            knownGroups.set(id,group);knownLayers.set(id,l);
            return [id,...(group?allIds(l.layers,bounded):[])];
          });}
          let before,treeReader='dom';
          try {before=allIds(doc.layers,true);}catch(error) {
            if(error!==largeTree)throw error;
            try {
              const native=await creationTree(doc);
              // The partial DOM prefix is independently known in this modal.
              // Never accept an alternate tree that contradicts those reads.
              if([...knownGroups].some(([id,group])=>native.groups.get(id)!==group)||
                  [...knownLayers.keys()].join(',')!==native.order.slice(0,knownLayers.size).join(','))throw Error('Native tree prefix differs');
              before=native.order;knownGroups.clear();for(const [id,group] of native.groups)knownGroups.set(id,group);
              treeReader='batch';
            }catch(_) {before=allIds(doc.layers);treeReader='dom-fallback';}
          }
          // A read failure may fall back; a changed/cancelled write target may
          // not. No mutation has happened yet, and no request is replayed.
          const fresh=await capture();
          if(context.isCancelled||Date.now()>request.expires_at_ms||fresh.document_id!==actual.document_id||
              fresh.active_layer_id!==actual.active_layer_id||fresh.layer_ids.join(',')!==actual.layer_ids.join(','))throw Error('Creation target changed or expired');
          const anchor=treeReader==='dom'?knownLayers.get(actual.active_layer_id):Array.from(doc.activeLayers).find(l=>l.id===actual.active_layer_id);
          if(!anchor)throw Error('新建图层目标已改变');
          // A selected group receives its new layer inside, like native PS.
          if(!before.includes(anchor.id)||knownGroups.get(anchor.id)!==(anchor.kind===k.GROUP))throw Error('Creation anchor membership changed');
          const insideGroup=command!=='layer.group' && knownGroups.get(anchor.id);
          const parentLayer=insideGroup?anchor:anchor.parent;
          const parentId=parentLayer?parentLayer.id:null;
          const siblingLayers=()=>parentLayer?parentLayer.layers:doc.layers;
          const siblings=Array.from(siblingLayers(),l=>l.id);
          timings.tree_before_ms=Date.now()-stageStarted;stageStarted=Date.now();
          let placementMoves=0,placeholderUsed=false;
          function position(layer) {
            const parent=layer.parent,order=Array.from(siblingLayers(),l=>l.id);
            const index=order.indexOf(layer.id),anchorIndex=order.indexOf(anchor.id);
            const positioned=(parent?parent.id:null)===parentId && index>=0 &&
              (insideGroup?index===0:anchorIndex>=0 && index+1===anchorIndex);
            if(!positioned || order.filter(id=>id!==layer.id).join(',')!==siblings.join(','))
              throw Error('新建图层位置核验失败：PS 原生创建位置不符，已回滚；未移动图层');
          }
          let created;
          if(command==='layer.new') {
            // Leave name unspecified: Photoshop owns its localized Layer N
            // naming/counter, exactly as its native New Layer command does.
            const results=await ps.action.batchPlay([{_obj:'make',_target:[{_ref:'layer'}],_options:{dialogOptions:'dontDisplay'}}],{});
            if(results.some(r=>r._obj==='error'))throw Error('Photoshop 拒绝新建空白图层');
            created=doc.activeLayers[0];
            if(!created || before.includes(created.id))throw Error('新建空白图层读取失败');
          }
          else if(command==='layer.group')created=await doc.createLayerGroup({fromLayers:Array.from(doc.activeLayers)});
          else {
            // Photoshop may consume the active empty pixel layer when making
            // a fill/adjustment. Give it a disposable layer inside this same
            // history transaction so the user's selected layer is preserved.
            // Only an empty/uncertain pixel layer needs a disposable anchor.
            // Bounds without effects prove pixels exist; non-pixel/background
            // layers are not consumed by Photoshop's native make command.
            let mayConsume=anchor.kind===k.NORMAL && !anchor.isBackgroundLayer;
            if(mayConsume) {
              try {
                const b=anchor.boundsNoEffects;
                if(b && ['left','top','right','bottom'].every(key=>Number.isFinite(b[key])) && b.right>b.left && b.bottom>b.top)
                  mayConsume=false;
              } catch(_) {} // Unknown bounds keep the original protection.
            }
            let placeholder=null;
            if(mayConsume) {
              // Native make inserts above the selected layer. DOM createLayer
              // starts at the document top and its later move is visibly jarring.
              const made=await ps.action.batchPlay([{_obj:'make',_target:[{_ref:'layer'}],_options:{dialogOptions:'dontDisplay'}}],{immediateRedraw:false});
              if(made.some(r=>r._obj==='error'))throw Error('PS 拒绝创建保护层');
              placeholder=doc.activeLayers[0];placeholderUsed=true;
              if(!placeholder || before.includes(placeholder.id))throw Error('保护层创建读取失败');
              position(placeholder);
            }
            let type;
            if(command==='layer.solid') {
              const rgb=ps.app.foregroundColor.rgb;
              if(!['red','green','blue'].every(key=>Number.isFinite(rgb[key]) && rgb[key]>=0 && rgb[key]<=255))throw Error('前景色读取失败');
              type={_obj:'solidColorLayer',color:{_obj:'RGBColor',red:rgb.red,grain:rgb.green,blue:rgb.blue}};
            } else {
              const defaults={
                'adjustment.curves':{_obj:'curves',presetKind:{_enum:'presetKindType',_value:'presetKindDefault'}},
                'adjustment.hueSaturation':{_obj:'hueSaturation',presetKind:{_enum:'presetKindType',_value:'presetKindDefault'},colorize:false},
                'adjustment.colorBalance':{_obj:'colorBalance',shadowLevels:[0,0,0],midtoneLevels:[0,0,0],highlightLevels:[0,0,0],preserveLuminosity:true},
                'adjustment.blackWhite':{_obj:'blackAndWhite',red:40,yellow:60,grain:40,cyan:60,blue:20,magenta:80,useTint:false}
              };
              type=defaults[command];
            }
            const obj=command==='layer.solid'?'contentLayer':'adjustmentLayer';
            const results=await ps.action.batchPlay([{_obj:'make',_target:[{_ref:obj}],using:{_obj:obj,type},_options:{dialogOptions:'dontDisplay'}}],{});
            if(results.some(r=>r._obj==='error'))throw Error('Photoshop 拒绝创建图层');
            created=doc.activeLayers[0];
            if(created && placeholder && placeholder.id!==created.id && allIds(doc.layers).includes(placeholder.id))await placeholder.delete();
          }
          timings.creation_ms=Date.now()-stageStarted;stageStarted=Date.now();
          if(created && command!=='layer.group')position(created);
          const afterIds=allIds(doc.layers),after=new Set(afterIds),original=new Set(before);
          const added=[...after].filter(id=>!original.has(id));
          const createdId=created && created.id,createdKind=created && created.kind;
          if(!created || createdKind!==kinds[quickIndex] || added.length!==1 || added[0]!==createdId ||
              before.some(id=>!after.has(id)))throw Error('新图层类型／数量核验失败：'+JSON.stringify({actual:created && created.kind,expected:kinds[quickIndex],id:created && created.id,added,before,after:[...after]}));
          if(command!=='layer.group' && afterIds.filter(id=>id!==created.id).join(',')!==before.join(','))throw Error('原图层顺序核验失败');
          if(command==='layer.group' && Array.from(created.layers,l=>l.id).sort((a,b)=>a-b).join(',')!==actual.layer_ids.join(','))
            throw Error('打组成员核验失败');
          const name=created.name,parent=created.parent;
          const result={verified:true,command,layer_id:createdId,name,kind:createdKind,
            parent_id:parent?parent.id:null,anchor_id:anchor.id,count:command==='layer.group'?actual.layer_ids.length:1,
            placement_moves:placementMoves,placeholder_used:placeholderUsed,tree_reader:treeReader,tree_count:before.length};
          timings.verify_ms=Date.now()-stageStarted;stageStarted=Date.now();
          // Read the new state while the same PS modal still owns the target.
          // Metadata failure cannot undo a successfully verified creation:
          // the caller falls back to its normal full post-operation snapshot.
          // The native strategy must read fresh capabilities after modal exit;
          // it cannot reuse this prepared DOM context. Avoid building a full
          // snapshot that main.js always discards. Keep the DOM strategy's
          // existing prepared-context identity check and all write validation.
          if(!nativeSelection)try {result.selection_context=selectionContext();}catch(_) {}
          result.selection_feedback=nativeSelection?'fresh-native-after-modal':'prepared-dom';
          timings.selection_prepare_ms=Date.now()-stageStarted;stageStarted=Date.now();
          await context.hostControl.resumeHistory(history,true);
          timings.history_commit_ms=Date.now()-stageStarted;
          return {...result,timings_ms:timings};
        }
        if (command !== 'label') {
          const doc = ps.app.activeDocument;
          function find(layers,id) { for(const layer of layers) { if(layer.id===id)return layer; if(layer.kind===ps.constants.LayerKind.GROUP) {const hit=find(layer.layers,id);if(hit)return hit;} } }
          const active=find(doc.layers,actual.active_layer_id);
          const siblings=Array.from(active.parent ? active.parent.layers : doc.layers);
          let affected=[];
          if(command==='select') {
            let selected;
            if(active.kind===ps.constants.LayerKind.GROUP) selected=Array.from(active.layers);
            else { const index=siblings.findIndex(x=>x.id===active.id);let start=index,end=index;
              while(start>0 && siblings[start-1].kind!==ps.constants.LayerKind.GROUP)start--;
              while(end+1<siblings.length && siblings[end+1].kind!==ps.constants.LayerKind.GROUP)end++;
              selected=siblings.slice(start,end+1);
            }
            if(!selected.length)throw Error('No layers in group');
            for(let i=0;i<selected.length;i++) {
              const d={_obj:'select',_target:[{_ref:'layer',_id:selected[i].id}],makeVisible:false};
              if(i)d.selectionModifier={_enum:'selectionModifierType',_value:'addToSelection'};
              const result=await ps.action.batchPlay([d],{});if(result.some(x=>x._obj==='error'))throw Error('Selection failed');
            }
            affected=selected.map(x=>x.id).sort((a,b)=>a-b);
            if((await capture()).layer_ids.join(',')!==affected.join(','))throw Error('Selection readback mismatch');
          } else {
            const selected=siblings.filter(x=>actual.layer_ids.includes(x.id));
            if(selected.length!==actual.layer_ids.length || selected.some(x=>x.isBackgroundLayer))throw Error('Select movable layers within one parent');
            const others=siblings.filter(x=>!actual.layer_ids.includes(x.id));
            if(others.length) {
              const top=command==='moveToTop',anchor=top?others[0]:others[others.length-1];
              const order=top?selected:[...selected].reverse();
              const placement=top||anchor.isBackgroundLayer?ps.constants.ElementPlacement.PLACEBEFORE:ps.constants.ElementPlacement.PLACEAFTER;
              // Bottom above a locked background must preserve the original order.
              for(const layer of (!top&&anchor.isBackgroundLayer?selected:order))await layer.move(anchor,placement);
            }
            affected=selected.map(x=>x.id);
            const reordered=Array.from(active.parent?active.parent.layers:doc.layers).filter(x=>!x.isBackgroundLayer).map(x=>x.id);
            const edge=command==='moveToTop'?reordered.slice(0,affected.length):reordered.slice(-affected.length);
            if(edge.join(',')!==affected.join(','))throw Error('Order readback mismatch');
          }
          await context.hostControl.resumeHistory(history,true);
          return {verified:true,count:affected.length,command};
        }
        const results = await ps.action.batchPlay([{_obj:'set',_target:[{_ref:'layer',_enum:'ordinal',_value:'targetEnum'}],
          to:{_obj:'layer',color:{_enum:'color',_value:request.color}},_options:{dialogOptions:'dontDisplay'}}], {});
        if (results.some(result => result._obj === 'error')) throw Error('Photoshop rejected label');
        const verified = await ps.action.batchPlay(actual.layer_ids.map(id=>({_obj:'get',
          _target:[{_ref:'property',_property:'color'},{_ref:'layer',_id:id},{_ref:'document',_id:actual.document_id}]})), {});
        if (verified.length !== actual.layer_ids.length || verified.some(v=>!v.color || v.color._value !== request.color))
          throw Error('Label readback mismatch');
        let inherited=0;
        if(request.color==='none' && ps.constants)inherited=await inheritedLabels(actual);
        await context.hostControl.resumeHistory(history, true);
        return {verified:true, count:actual.layer_ids.length, inherited, color:request.color, target:actual};
      } catch (error) {
        try {await context.hostControl.resumeHistory(history, false);}
        catch(_) {error.resultUnknown=true;}
        throw error;
      }
    }, {commandName:'Menu layer label', timeOut:0});
  }
  async function selectShapeTool(request,expected,tool) {
    const started=Date.now(),timings={};
    async function checkTarget() {
      if(Date.now()>request.expires_at_ms)throw Error('Cancelled or expired');
      if(expected.layer_ids?.length===1){
        if(expected.active_layer_id!==expected.layer_ids[0] || !selectionMatches(expected))
          throw Error('Document or layer target changed');
      }else{
        const actual=await captureSelection();
        if(actual.document_id!==expected.document_id || actual.active_layer_id!==expected.active_layer_id ||
            !Array.isArray(expected.layer_ids) || actual.layer_ids.join(',')!==expected.layer_ids.join(','))
          throw Error('Document or layer target changed');
      }
    }
    // Reading the selected tool is sufficient when this is already the active tool.
    if(ps.app.currentTool.id===tool){
      await checkTarget();
      return {verified:true,tool,already_active:true,timings_ms:{target_ms:Date.now()-started}};
    }
    const result=await ps.core.executeAsModal(async context=>{
      const entered=Date.now();
      timings.modal_wait_ms=entered-started;
      if(context.isCancelled)throw Error('Cancelled or expired');
      await checkTarget();
      if(context.isCancelled || Date.now()>request.expires_at_ms)throw Error('Cancelled or expired');
      const selectedAt=Date.now();
      timings.target_ms=selectedAt-entered;
      const [response]=await ps.action.batchPlay([{_obj:'select',_target:[{_ref:tool}],
        _options:{dialogOptions:'dontDisplay'}}],{});
      timings.select_ms=Date.now()-selectedAt;
      if(!response || response._obj==='error' || ps.app.currentTool.id!==tool)
        throw Error('Photoshop 未确认所选形状工具');
      timings.readback_ms=Date.now()-selectedAt-timings.select_ms;
      return {verified:true,tool,timings_ms:timings};
    },{commandName:'Menu shape tool',timeOut:0,interactive:true});
    timings.modal_exit_ms=Date.now()-started-timings.modal_wait_ms-timings.target_ms-timings.select_ms-timings.readback_ms;
    return result;
  }
  function documentTarget() {
    return {session, document_ids:Array.from(ps.app.documents,d=>d.id).sort((a,b)=>a-b),
      active_document_id:ps.app.documents.length?ps.app.activeDocument.id:null};
  }
  async function createDocument(request) {
    const preset=request.preset,expected=request.target;
    const units=['pixelsUnit','millimetersUnit','centimetersUnit','inchesUnit','pointsUnit','picasUnit'];
    if (!expected || expected.session!==session || !Array.isArray(expected.document_ids)) throw Error('Plugin session changed');
    if (!preset || !units.includes(preset.units) || !['width','height'].every(k=>
        Number.isFinite(preset[k]) && preset[k]>0 && preset[k]<=300000) || JSON.stringify(preset).length>3000)
      throw Error('Invalid recent document preset');
    return ps.core.executeAsModal(async context=>{
      const actual=documentTarget();
      if(context.isCancelled || Date.now()>request.expires_at_ms)throw Error('Cancelled or expired');
      if(actual.document_ids.join(',')!==expected.document_ids.join(',') || actual.active_document_id!==expected.active_document_id)
        throw Error('Document target changed');
      let created;
      try {
        // Pass PS's own preset JSON intact. This preserves physical units,
        // symbolic print defaults, profiles, artboards and guide settings.
        created=await ps.app.createDocument({presetJSON:JSON.stringify(preset)});
        if(!created || !Number.isInteger(created.id))throw Error('New document result unavailable');
        return {document_id:created.id,name:created.title,width:created.width,height:created.height,
          resolution:created.resolution,verified:true};
      } catch(error) {
        // Never close a pre-existing/user document or replay an uncertain make.
        const added=Array.from(ps.app.documents).filter(d=>!actual.document_ids.includes(d.id));
        if(added.length===1) {
          try {await added[0].closeWithoutSaving();}
          catch(_) {error.resultUnknown=true;}
        } else if(added.length)error.resultUnknown=true;
        throw error;
      }
    },{commandName:'Menu recent document',timeOut:0});
  }
  let interfaceState={ui_theme:'dark',ui_font_size:'small'};
  const interfaceRead={font:false,theme:false};let interfaceReadAt=0;
  async function interfacePreferences(checkpoint,once=false) {
    // Only UXP DOM/get reads. Never execute JSX or enter a modal to observe UI.
    if(checkpoint)await checkpoint();
    if(!once || !interfaceRead.font)try {
      const value=ps.app.preferences.interface.textFontSize, sizes=ps.constants.FontSize || {};
      for(const key of ['SMALL','MEDIUM','LARGE'])if(sizes[key]!==undefined && value===sizes[key]){
        interfaceState.ui_font_size=key.toLowerCase();interfaceRead.font=true;interfaceReadAt=Date.now();
      }
    } catch(_) {}
    if(checkpoint)await checkpoint();
    if(!once || !interfaceRead.theme)try {
      const [value]=await ps.action.batchPlay([{_obj:'get',_target:[
        {_ref:'property',_property:'interfacePrefs'},{_ref:'application',_enum:'ordinal',_value:'targetEnum'}],
        _options:{dialogOptions:'dontDisplay'}}],{});
      const raw=value?.interfacePrefs?.kuiBrightnessLevel;
      const name=typeof raw==='string'?raw:raw?._value;
      const theme={kPanelBrightnessOriginal:'light',kPanelBrightnessLightGray:'light-gray',
        kPanelBrightnessMediumGray:'dark-gray',kPanelBrightnessDarkGray:'dark'}[name];
      if(theme){interfaceState.ui_theme=theme;interfaceRead.theme=true;interfaceReadAt=Date.now();}
    } catch(_) {}
    if(checkpoint)await checkpoint();
    if(once)return {
      ...(interfaceRead.theme?{ui_theme:interfaceState.ui_theme}:{}),
      ...(interfaceRead.font?{ui_font_size:interfaceState.ui_font_size}:{}),
      ui_preferences_complete:interfaceRead.font&&interfaceRead.theme,ui_preferences_time_ms:interfaceReadAt};
    return {...interfaceState};
  }
  // Fixed read-only comparison on an owned fixture only. The before path is
  // UXP51's discarded synchronous DOM preparation followed by its fresh native
  // read; after omits only that preparation. Neither path publishes capabilities
  // or mutates Photoshop. This measures feedback reads, not a whole operation.
  async function feedbackReadComparison(run,order=0,checkpoint=null) {
    if(![0,1].includes(order))throw Error('Invalid feedback comparison order');
    const samples={},keys=['session','document_id','layer_ids','selection_count','kind','types','background','locked','same_parent','mask','quick_mask'];
    const signature=value=>JSON.stringify(keys.map(key=>value[key]));
    const now=()=>typeof performance!=='undefined' && typeof performance.now==='function'?performance.now():Date.now();
    for(const strategy of order?['after','before']:['before','after']) {
      stability.guard(run);
      const stats={calls:0,descriptors:0,layer_records:0,response_bytes:0,checkpoints:0};
      const measured={constants:ps.constants,action:{async batchPlay(commands,options){
        stats.calls++;stats.descriptors+=commands.length;
        const result=await ps.action.batchPlay(commands,options);
        for(const row of result)stats.layer_records+=Array.isArray(row?.list)?row.list.length:Number.isInteger(row?.layerID)?1:0;
        stats.response_bytes+=JSON.stringify(result).length;return result;
      }}};
      const yieldRead=checkpoint?async()=>{stats.checkpoints++;await checkpoint();}:null;
      const started=now();let prepared,discarded=0;
      // UXP51 prepared this DOM snapshot INSIDE its existing mutation modal.
      // Out-of-modal getters can be much slower, so they are not a valid
      // baseline. Acquire a read-only diagnostic scope, measure only its DOM
      // work, and report acquisition/exit separately from comparable work.
      if(strategy==='before')await ps.core.executeAsModal(context=>{
        if(context.isCancelled)throw Error('Feedback comparison cancelled');
        stability.guard(run);const at=now();prepared=selectionContext();discarded=now()-at;
      },{commandName:'Read isolated feedback baseline',timeOut:0});
      const freshStarted=now();
      const value=await nativeSelectionContext(measured,session,readSelectionContext,yieldRead,true,nativePlan);
      const completed=now();stability.guard(run);
      if(prepared && signature(prepared)!==signature(value))throw Error('Feedback comparison capabilities changed');
      samples[strategy]={value,ms:discarded+completed-freshStarted,wall_ms:completed-started,
        diagnostic_modal_overhead_ms:strategy==='before'?Math.max(0,freshStarted-started-discarded):0,
        discarded_dom_ms:discarded,fresh_native_ms:completed-freshStarted,
        prepared_snapshots:strategy==='before'?1:0,...stats};
    }
    return {samples,equivalent:signature(samples.before.value)===signature(samples.after.value),scope:'native-feedback-reads-only'};
  }
  async function styleReadComparison(run,order=0) {
    if(![0,1].includes(order))throw Error('Invalid style comparison order');
    return ps.core.executeAsModal(async context=>{
      stability.guard(run);const actual=await capture(),doc=ps.app.activeDocument,samples={};
      const now=()=>typeof performance!=='undefined' && typeof performance.now==='function'?performance.now():Date.now();
      for(const strategy of order?['after','before']:['before','after']) {
        if(context.isCancelled)throw Error('Style comparison cancelled');
        stability.guard(run);const stats={calls:0,descriptors:0,response_bytes:0},returns=[];
        const host={action:{async batchPlay(commands,options){
          stats.calls++;stats.descriptors+=commands.length;const result=await ps.action.batchPlay(commands,options);
          returns.push(result);return result;
        }}};
        const started=now();
        const values=strategy==='after'?await readLayerEffects(host,doc,actual.layer_ids):
          await host.action.batchPlay(actual.layer_ids.map(id=>({_obj:'get',_target:[{_ref:'layer',_id:id},{_ref:'document',_id:doc.id}],_options:{dialogOptions:'dontDisplay'}})),{});
        const ms=now()-started;
        for(const value of returns)stats.response_bytes+=encodeURIComponent(JSON.stringify(value)).replace(/%[0-9A-F]{2}/g,'_').length;
        if(values.length!==actual.layer_ids.length || values.some((v,i)=>v?._obj==='error' || v?.layerID!==actual.layer_ids[i]))throw Error('Style comparison target mismatch');
        samples[strategy]={ms,...stats,values:values.map(v=>({layerID:v.layerID,layerEffects:v.layerEffects??null}))};stability.guard(run);
      }
      return {samples,equivalent:JSON.stringify(samples.before.values)===JSON.stringify(samples.after.values),scope:'native-layer-style-reads-only'};
    },{commandName:'Read isolated layer styles',timeOut:0});
  }
  async function labelInheritanceComparison(run,order=0) {
    if(![0,1].includes(order))throw Error('Invalid label comparison order');
    return ps.core.executeAsModal(async context=>{
      stability.guard(run);const actual=await capture(),samples={};
      const now=()=>typeof performance!=='undefined' && typeof performance.now==='function'?performance.now():Date.now();
      for(const strategy of order?['after','before']:['before','after']) {
        if(context.isCancelled)throw Error('Label comparison cancelled');
        stability.guard(run);const stats={calls:0,descriptors:0,response_bytes:0};
        const host={app:ps.app,constants:ps.constants,action:{async batchPlay(commands,options){
          stats.calls++;stats.descriptors+=commands.length;
          const result=await ps.action.batchPlay(commands,options);stats.response_bytes+=JSON.stringify(result).length;return result;
        }}};
        const started=now();let inherited=0;
        if(strategy==='after')inherited=await inheritedLabels(actual,host);
        else {
          // Frozen UXP59 baseline; diagnostic reads only, never used for writes.
          async function scan(layers,parentColored) {for(const layer of layers) {
            const group=layer.kind===host.constants.LayerKind.GROUP;
            if(actual.layer_ids.includes(layer.id)&&parentColored)inherited++;
            if(group) {const [v]=await host.action.batchPlay([{_obj:'get',_target:[{_ref:'property',_property:'color'},{_ref:'layer',_id:layer.id}]}],{});
              await scan(layer.layers,parentColored || v.color._value!=='none');}
          }}
          await scan(host.app.activeDocument.layers,false);
        }
        samples[strategy]={inherited,ms:now()-started,...stats};stability.guard(run);
      }
      return {samples,equivalent:samples.before.inherited===samples.after.inherited,scope:'label-inheritance-reads-only'};
    },{commandName:'Read isolated label inheritance',timeOut:0});
  }
  async function nativeReadComparison(run,order=0,checkpoint=null) {
    if(![0,1,2].includes(order))throw Error('Invalid bounded native comparison order');
    const samples={};
    const strategies=['dom','full','targeted'];
    for(const strategy of [...strategies.slice(order),...strategies.slice(0,order)]){
      stability.guard(run);const stats={calls:0,descriptors:0,layer_records:0,response_bytes:0,checkpoints:0,checkpoint_ms:0};
      const measured={constants:ps.constants,action:{async batchPlay(commands,options){
        stats.calls++;stats.descriptors+=commands.length;
        const result=await ps.action.batchPlay(commands,options);
        for(const row of result)stats.layer_records+=Array.isArray(row?.list)?row.list.length:Number.isInteger(row?.layerID)?1:0;
        stats.response_bytes+=JSON.stringify(result).length;return result;
      }}};
      const now=()=>typeof performance!=='undefined' && typeof performance.now==='function'?performance.now():Date.now();
      const yieldRead=checkpoint?async()=>{const start=now();stats.checkpoints++;await checkpoint();stats.checkpoint_ms+=now()-start;}:null;
      const started=now();
      let value;
      if(strategy==='dom'){
        if(!yieldRead)value=selectionContext();
        else{const iterator=readSelectionContext();let step;do{step=iterator.next();await yieldRead();}while(!step.done);value=step.value;}
      }else value=await nativeSelectionContext(measured,session,readSelectionContext,yieldRead,strategy==='targeted',nativePlan);
      samples[strategy]={value,ms:now()-started,...stats};stability.guard(run);
    }
    const keys=['session','document_id','layer_ids','selection_count','kind','types','background','locked','same_parent','mask','quick_mask'];
    const signature=value=>JSON.stringify(keys.map(key=>value[key]));
    return {samples,equivalent:Object.values(samples).every(sample=>signature(sample.value)===signature(samples.dom.value)),
      constant_contract:{layer_kinds:Object.fromEntries(Object.entries(ps.constants.LayerKind))}};
  }
  return {isShapeTool:command=>shapeTools.has(command),extendedLabelColors:extendedColors,isolationID:layerView.isolationID,inspectLayerView:layerView.inspect,inspectGradientView:layerView.gradient,clipboardOptions,clipboardSmartCopy,inspectLayerMove:layerMove.inspect,readText:textTools.read,readTextCanvas:textTools.canvas,readTextFonts:textTools.fonts,observeTextSource:textTools.menuSource,searchLayers:layerSearch.search,previewLayer:layerSearch.preview,styleReadComparison,labelInheritanceComparison,feedbackReadComparison,nativeReadComparison,selectionContextNative:(checkpoint,full=false)=>nativeSelectionContext(ps,session,readSelectionContext,checkpoint,!full,nativePlan),stability,capture,captureSelection,setLabel,documentTarget,createDocument,selectionContext,selectionContextFresh,selectionMatches,interfacePreferences,observeShape:async(...args)=>{
    if(!nativeSelection)return shapePaint.observe(...args);
    // Only explicit optional editor reads enter a short read-only modal scope.
    // Idle selection polling uses batchPlay and never occupies modal execution.
    return ps.core.executeAsModal(context=>{if(context.isCancelled)throw Error("Read cancelled");return shapePaint.observe(...args);},{commandName:"Read menu color",timeOut:0});
  },
    paintClipboardAvailable:paintClipboard.available,
    prepareLegacyShape:shapePaint.prepareLegacy,finishLegacyShape:shapePaint.finishLegacy,
    prepareLegacyText:textTools.prepareObject,finishLegacyText:textTools.finishObject};
};

function createTextTools(ps,session,capture,readTree,options={}) {
  let snapshot=null,serial=0;
  const indents=['startIndent','endIndent','firstLineIndent'];
  const paragraphDistances=['spaceBefore','spaceAfter',...indents];
  const hyphenationFields={hyphenateWordSize:[1,99],hyphenatePreLength:[0,99],hyphenatePostLength:[0,99],hyphenateLimit:[0,99],hyphenationZone:[0,1296]};
  const justificationFields={justifyWord:['Word',0,1000],justifyLetter:['Letter',-100,500],justifyGlyph:['Glyph',50,200]};
  const paragraphSwitches=['hyphenate','hyphenateCapitalized','hangingRoman','textEveryLineComposer'];
  const eastAsianParagraph={
    kinsokuSetName:['None','Soft','Hard'],
    mojiKumiName:['Photoshop6MojiKumiNone','Photoshop6MojiKumiSet1','Photoshop6MojiKumiSet2','Photoshop6MojiKumiSet3','Photoshop6MojiKumiSet4'],
    burasagari:['burasagariNone','burasagariStandard','burasagariStrong'],
    preferredKinsokuOrder:['pushIn','pushOutFirst','pushOut']
  };
  function supportsEastAsianParagraph(raw){
    if(String(options.hostVersion)==='24.0.1')return true;
    return !!raw?.paragraphStyleRange?.length && raw.paragraphStyleRange.every(row=>{
      const style={...row.paragraphStyle?.baseParentStyle,...row.paragraphStyle};
      return Object.keys(eastAsianParagraph).every(key=>style[key]!==undefined);
    });
  }
  const paragraphComposition=[...paragraphSwitches,...Object.keys(hyphenationFields),...Object.keys(justificationFields),...Object.keys(eastAsianParagraph)];
  const paragraphFields=[...paragraphDistances,'align',...paragraphComposition];
  const scales=['horizontalScale','verticalScale'];
  const switches=['syntheticBold','syntheticItalic','ligature','noBreak',...paragraphSwitches,'contextualLigatures','stylisticAlternates',
    'swash','titling','ornaments','fractions','ordinals'];
  const enums={
    align:['left','center','right','justifyLeft','justifyCenter','justifyRight','justifyAll'],
    autoKern:['metricsKern','opticalKern'],
    fontCaps:['normal','allCaps','smallCaps'],
    baseline:['normal','superScript','subScript'],
    underline:['underlineOff','underlineOnLeftInVertical','underlineOnRightInVertical'],
    strikethrough:['strikethroughOff','xHeightStrikethroughOn'],
    figureStyle:['normal','proportionalLining','tabularLining','proportionalOldStyle','tabularOldStyle'],
    ...eastAsianParagraph
  };
  const hyphenationDefaults={hyphenateLimit:0,hyphenateCapitalized:true,hyphenationZone:36,
    hyphenatePreLength:2,hyphenatePostLength:2,hyphenateWordSize:6};
  const clone=value=>JSON.parse(JSON.stringify(value));
  const stable=value=>JSON.stringify(value,(key,item)=>item&&!Array.isArray(item)&&typeof item==='object'?Object.fromEntries(Object.keys(item).sort().map(key=>[key,item[key]])):item);
  const same=(a,b)=>stable(a)===stable(b);
  const sameTarget=(a,b)=>a?.session===b?.session&&a.document_id===b.document_id&&a.active_layer_id===b.active_layer_id&&a.layer_ids.join(',')===b.layer_ids.join(',');
  async function batch(commands) {
    const rows=await ps.action.batchPlay(commands,{});
    const sequence=commands.map(c=>c._obj).join('/');
    if(!Array.isArray(rows))throw Error('Photoshop 未返回文字操作结果（'+sequence+'）');
    const failed=rows.findIndex(row=>!row||row._obj==='error');
    if(failed>=0){
      const failure=rows[failed],op=commands[failed]?._obj;
      throw Error((op==='set'?'文本写入失败：':'文本读取失败：')+(failure?.message||'Photoshop rejected command')+
        ' ('+op+' '+(failure?.result??'')+'，'+(failed+1)+'/'+commands.length+')');
    }
    if(rows.length!==commands.length)throw Error('文本读取或写入结果不完整（'+sequence+'，'+rows.length+'/'+commands.length+'）');
    return rows;
  }
  const ref=target=>[{_ref:'layer',_id:target.active_layer_id},{_ref:'document',_id:target.document_id}];
  const historyRequest=()=>({_obj:'get',_target:[{_ref:'historyState',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'silent'}});
  async function menuSource(context) {
    if(context.kind!=='smart'||context.locked||context.layer_ids.length!==1)return null;
    const active=await capture();
    if(active.document_id!==context.document_id||active.layer_ids.length!==1||active.active_layer_id!==context.layer_ids[0])return null;
    const property=key=>({_obj:'get',_target:[{_ref:'property',_property:key},...ref(active)],_options:{dialogOptions:'silent'}});
    const [before,metadata,embedded,after]=await batch([historyRequest(),property('XMPMetadataAsUTF8'),property('smartObject'),historyRequest()]);
    const xmp=metadata.XMPMetadataAsUTF8,object=embedded.smartObject;
    if(typeof xmp!=='string'||xmp.length>2097152||!xmp.includes('https://15100px.menu/ns/text-object/1.0/')||
       object?.placed?._value!=='vectorData'||object.linked===true||!Number.isSafeInteger(before.ID)||before.ID!==after.ID||
       !sameTarget(await capture(),active))return null;
    const [current]=await batch([historyRequest()]);
    return current.ID===before.ID?xmp:null;
  }
  function descriptorCommands(target) {
    if(target?.session!==session||target.layer_ids.length!==1)throw Error('请单选一个文字图层');
    return [{_obj:'multiGet',_target:{_ref:ref(target)},extendedReference:[['layerID','name','layerKind','layerLocking','textKey']],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}},
      {_obj:'get',_target:[{_ref:'property',_property:'XMPMetadataAsUTF8'},...ref(target)],_options:{dialogOptions:'silent'}}];
  }
  async function descriptor(target,objects=false,stamp=null) {
    const read=descriptorCommands(target);
    const rows=await batch(stamp?[historyRequest(),...read,historyRequest()]:read);
    const [row,metadata]=stamp?rows.slice(1,3):rows;
    if(stamp){
      if(!Number.isSafeInteger(rows[0].ID)||rows[0].ID!==rows[3].ID)throw Error('读取期间画布已改变，请重新读取');
      stamp.history=rows[0].ID;
    }
    return checkedDescriptor(target,row,metadata,objects,stamp);
  }
  async function checkedDescriptor(target,row,metadata,objects=false,stamp=null) {
    if(metadata.XMPMetadataAsUTF8!==undefined&&typeof metadata.XMPMetadataAsUTF8!=='string')throw Error('图层元数据读取结果无效');
    row.XMPMetadataAsUTF8=metadata.XMPMetadataAsUTF8||'';
    if(row.layerID!==target.active_layer_id||![3,...(objects?[5]:[])].includes(row.layerKind))throw Error('请单选一个文字图层或本工具的文字对象');
    if(row.layerLocking&&Object.entries(row.layerLocking).some(([key,value])=>key!=='_obj'&&value===true))throw Error('请先解锁文字图层');
    if(row.layerKind===5){
      if(row.XMPMetadataAsUTF8.length>2097152)throw Error('文字对象源超出上限');
      const query={_obj:'get',_target:[{_ref:'property',_property:'smartObjectMore'},...ref(target)],_options:{dialogOptions:'silent'}};
      const object={...query,_target:[{_ref:'property',_property:'smartObject'},...ref(target)]};
      const [more,embedded,check]=await batch(stamp?[query,object,historyRequest()]:[query,object]);
      if(embedded.smartObject?.placed?._value!=='vectorData'||embedded.smartObject.linked===true)
        throw Error('选中的图层没有嵌入矢量文字源');
      row.smartObjectMore=more.smartObjectMore;
      if(stamp&&check.ID!==stamp.history||!sameTarget(await capture(),target))throw Error('文字对象目标已改变');
      return clone(row);
    }
    if(!row.textKey||typeof row.textKey.textKey!=='string')throw Error('请单选一个文字图层');
    if(row.textKey.textKey.length>20000)throw Error('正文超过 20,000 个 UTF-16 代码单元');
    if(JSON.stringify(row.textKey).length>524288)throw Error('文字样式描述超过 524,288 个 UTF-16 代码单元');
    kernings(row.textKey);
    if(!sameTarget(await capture(),target))throw Error('文字目标已改变，请重新读取');
    const result=clone(row);
    for(const key of ['textStyleRange','paragraphStyleRange'])result.textKey[key]=styleRuns(result.textKey,key);
    return result;
  }
  function styleRuns(raw,key) {
    const ranges=raw[key];let end=0;
    if(!Array.isArray(ranges)||!ranges.length||ranges.length>1024)throw Error('文本样式范围不完整');
    const field=key==='textStyleRange'?'textStyle':'paragraphStyle',base=styleSignature(ranges[0]?.[field]?.baseParentStyle),normalized=[];
    for(const range of ranges) {
      if(!range[field]||typeof range[field]!=='object')throw Error('文本样式范围不完整');
      if(key==='textStyleRange'&&(range.textStyle?.fontAvailable===false||range.textStyle?.baseParentStyle?.fontAvailable===false))throw Error('文本包含缺失字体，请先在PS中处理');
      const previous=normalized[normalized.length-1];
      // PS may repeat the same complete style range after reopening a PSD.
      if(previous&&range.from===previous.from&&range.to===previous.to&&range[field].styleSheetHasParent===previous[field].styleSheetHasParent&&same({...base,...styleSignature(previous[field])},{...base,...styleSignature(range[field])}))continue;
      if(!Number.isInteger(range.from)||!Number.isInteger(range.to)||range.from!==end||range.to<=end||range.to>raw.textKey.length+1)throw Error('文本样式范围不完整');
      end=range.to;normalized.push(range);
    }
    if(end<raw.textKey.length)throw Error('文本样式范围不完整');
    return normalized;
  }
  function applyTypography(text,style,resolution) {
    if(!style||typeof style!=='object'||Array.isArray(style)||!Object.keys(style).length)throw Error('排版参数无效');
    const {range,...fields}=style;
    if(!Object.keys(fields).length)throw Error('缺少排版字段');
    let paragraphs;
    if(range!==undefined){
      const value=text.textKey;
      if(!Array.isArray(range)||range.length!==2||!range.every(Number.isInteger)||range[0]<0||range[0]>=range[1]||range[1]>value.length+1||
          range.some(offset=>offset<value.length&&/[\uDC00-\uDFFF]/.test(value[offset])))throw Error('排版选区已改变');
      const first=range[0]===0?0:value.lastIndexOf('\r',range[0]-1)+1;
      const lineEnd=value.indexOf('\r',range[1]-1);
      paragraphs=[first,lineEnd<0?value.length+1:lineEnd+1];
      function split(field,span) {
        text[field+'Range']=text[field+'Range'].flatMap(row=>{
          const stops=[row.from,...span.filter(i=>i>row.from&&i<row.to),row.to];
          return stops.slice(1).map((to,i)=>({...row,from:stops[i],to,[field]:{...row[field]}}));
        });
      }
      const keys=Object.keys(fields);
      if(keys.some(key=>!paragraphFields.includes(key)))split('textStyle',range);
      if(keys.some(key=>paragraphFields.includes(key)))split('paragraphStyle',paragraphs);
    }
    for(const [key,value] of Object.entries(fields)) {
      const paragraph=paragraphFields.includes(key),scale=scales.includes(key);
      const auto=key==='leading'&&value==='auto';
      const hyphen=Object.prototype.hasOwnProperty.call(hyphenationFields,key);
      const justify=Object.prototype.hasOwnProperty.call(justificationFields,key);
      if(key==='fontPostScriptName'){
        if(typeof value!=='string'||!value.length||value.length>200||/[\x00-\x1f]/.test(value))throw Error('字体名称无效');
      }else if(key==='tracking'){
        if(!Number.isInteger(value)||Math.abs(value)>1000)throw Error('字距超出范围');
      }else if(Object.prototype.hasOwnProperty.call(enums,key)){
        if(!enums[key].includes(value))throw Error('字符或段落样式无效');
      }else if(switches.includes(key)){
        if(typeof value!=='boolean')throw Error('排版开关无效');
      }else if(hyphen){
        const [low,high]=hyphenationFields[key];
        if(!Number.isFinite(value)||value<low||value>high||(key!=='hyphenationZone'&&!Number.isInteger(value)))throw Error('断字数值超出范围');
      }else if(justify){
        const [,low,high]=justificationFields[key];
        if(!Array.isArray(value)||value.length!==3||value.some((n,i)=>!Number.isFinite(n)||n<low||n>high||(i&&n<value[i-1])))
          throw Error('两端对齐参数需要按最小、理想、最大排列');
      }else if(key==='color'){
        if(!Array.isArray(value)||value.length!==3||!value.every(v=>Number.isInteger(v)&&v>=0&&v<=255)||
            ps.app.activeDocument.mode!==ps.constants.DocumentMode.RGB||
            ps.app.activeDocument.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT||
            ps.app.activeDocument.colorProfileName!=='sRGB IEC61966-2.1')throw Error('文字取色需要 sRGB 8 位文档');
      }else if(scale){
        if(!Number.isFinite(value)||value<1||value>1000)throw Error('字符缩放超出范围');
      }else if(!auto&&((!paragraph&&!['size','leading','baselineShift'].includes(key))||!Number.isFinite(value)
                ||value<(['firstLineIndent','baselineShift'].includes(key)?-1296:0)||value>1296||(['size','leading'].includes(key)&&!value)))throw Error('排版数值无效');
      const field=paragraph?'paragraphStyle':'textStyle';
      const span=paragraph?paragraphs:range;
      for(const row of text[field+'Range']) {
        if(span&&(row.from>=span[1]||row.to<=span[0]))continue;
        const target=row[field];
        if(key==='fontPostScriptName'||key==='tracking'||switches.includes(key)||hyphen)target[key]=value;
        else if(justify){
          const prefix='justification'+justificationFields[key][0];
          ['Minimum','Desired','Maximum'].forEach((part,i)=>{target[prefix+part]=Math.fround(value[i]/100);});
        }
        else if(Object.prototype.hasOwnProperty.call(enums,key))target[key]={_enum:key==='align'?'alignmentType':key,_value:value};
        else if(key==='color'){
          // The text engine stores normalized RGB channels as single-precision values.
          const [red,grain,blue]=value.map(channel=>Math.fround(channel/255)*255);
          target.color={_obj:'RGBColor',red,grain,blue};
        }
        // Photoshop stores the fraction at single precision, then reports percent.
        else if(scale)target[key]=Math.fround(value/100)*100;
        else if(auto){target.autoLeading=true;delete target.leading;delete target.impliedLeading;}
        else{
          const unit=target[key]?._unit==='pointsUnit'?'pointsUnit':'pixelsUnit';
          // Photoshop stores these distances as single-precision values.
          target[key]={_unit:unit,_value:Math.fround(unit==='pixelsUnit'?value*resolution/72:value)};
          if(key==='leading')target.autoLeading=false;
          delete target[key==='size'?'impliedFontSize':'implied'+key[0].toUpperCase()+key.slice(1)];
        }
      }
    }
  }
  function plannedStyles(params) {
    if(params.typography_runs===undefined)return params.typography?[params.typography]:[];
    if(params.typography!==undefined||!Array.isArray(params.typography_runs)||!params.typography_runs.length||
       params.typography_runs.length>256||params.typography_runs.some(run=>!run||typeof run!=='object'||Array.isArray(run)))
      throw Error('多范围排版草稿无效');
    return params.typography_runs;
  }
  function plan(raw,params,resolution,sourceWidth) {
    if(params&&Object.prototype.hasOwnProperty.call(params,'value')) {
      const value=params.value,origins=params.origins;
      if(typeof value!=='string'||!value.length||value.length>20000||/[\n\0]/.test(value)||!Number.isInteger(params.count)||params.count<0||params.count>40001||
          !Array.isArray(origins)||origins.length!==value.length+1||origins.some((origin,index)=>!Number.isInteger(origin)||origin<0||origin>raw.textKey.length||index>0&&origin<origins[index-1]))throw Error('文字预览计划无效');
      for(const char of value)if(char.length===1&&char.charCodeAt(0)>=0xd800&&char.charCodeAt(0)<=0xdfff)throw Error('文字包含不完整的Unicode字符');
      const styles=plannedStyles(params);
      const includes=key=>styles.some(run=>Object.prototype.hasOwnProperty.call(run,key));
      if(Object.keys(eastAsianParagraph).some(includes)&&(!supportsEastAsianParagraph(raw)||!canIndent(raw)))
        throw Error('东亚段落排版需要支持的水平段落文字');
      if(indents.some(includes)){
        if(!canIndent(raw))throw Error('段落缩进需要水平段落文字');
        if(params.list_layout&&['startIndent','firstLineIndent'].some(includes))throw Error('列表的左缩进和首行缩进由列表层级控制');
      }
      if(includes('align')&&(raw.orientation?._value!=='horizontal'||params.list_layout))throw Error('段落对齐需要普通水平文字');
      if((styles.some(run=>typeof run.align==='string'&&run.align.startsWith('justify'))||paragraphComposition.some(includes))&&(!canIndent(raw)||params.list_layout))
        throw Error('两端对齐和断字需要水平段落文字');
      const mapped=mappedText(raw,value,origins);
      for(const style of styles)applyTypography(mapped,style,resolution??ps.app.activeDocument.resolution);
      if(mapped.textStyleRange.length>1024||mapped.paragraphStyleRange.length>1024)throw Error('排版草稿产生过多样式范围');
      if(params.box_size!==undefined){
        const size=params.box_size;
        if(!boxSize(raw)||!Array.isArray(size)||size.length!==2||size.some(side=>!Number.isFinite(side)||side<1||side>100000))throw Error('当前文字框无法调整尺寸');
        mapped.textShape=clone(raw.textShape);
        const bounds=mapped.textShape[0].bounds;
        bounds.right=Math.fround(bounds.left+size[0]);bounds.bottom=Math.fround(bounds.top+size[1]);
      }
      if(params.box_shift_x!==undefined){
        const shift=params.box_shift_x,anchor=raw.textClickPoint?.horizontal;
        const documentWidth=sourceWidth??ps.app.activeDocument.width;
        if(!params.box_size||!Number.isFinite(shift)||Math.abs(shift)>100000||anchor?._unit!=='percentUnit'||
           !Number.isFinite(anchor._value)||!Number.isFinite(documentWidth)||documentWidth<=0)throw Error('当前文字框无法移动左边缘');
        mapped.textClickPoint=clone(raw.textClickPoint);
        mapped.textClickPoint.horizontal._value=Math.fround(anchor._value+100*shift/documentWidth);
      }
      if(params.kerning!==undefined){
        if(!canKern(raw)||params.list_layout||!Array.isArray(params.kerning)||!params.kerning.length||params.kerning.length>256)
          throw Error('手动字偶微调需要支持的水平文字');
        const pairs=kernings(mapped);
        let last=0;
        for(const entry of params.kerning){
          if(!Array.isArray(entry)||entry.length!==2||!Number.isInteger(entry[0])||entry[0]<=last||
              entry[1]!==null&&(!Number.isInteger(entry[1])||Math.abs(entry[1])>1000))throw Error('字偶草稿无效');
          const [end,amount]=entry,start=pairStart(value,end);
          if(start<0)throw Error('请把光标放在同一段的两个字符之间');
          if(amount===null)pairs.delete(start);else pairs.set(start,{_obj:'kerningRange',from:start,to:end,kerning:amount});
          last=end;
        }
        mapped.kerningRange=Array.from(pairs.values()).sort((a,b)=>a.from-b.from);
      }
      if(mapped.kerningRange)applyKerningModes(mapped,params.typography?.autoKern);
      return {value:mapped,count:styles.length||params.kerning?Math.max(1,params.count):params.count,origins};
    }
    if(!params||typeof params.find!=='string'||!params.find||params.find.length>200||typeof params.replacement!=='string'||params.replacement.length>500)throw Error('查找内容不能为空，查找／替换内容超出上限');
    const find=params.find.replace(/\r\n|\n/g,'\r'),replacement=params.replacement.replace(/\r\n|\n/g,'\r');
    for(const char of find+replacement)if(char.length===1&&char.charCodeAt(0)>=0xd800&&char.charCodeAt(0)<=0xdfff)throw Error('文字包含不完整的Unicode字符');
    const text=raw.textKey,origins=[],parts=[];let cursor=0,count=0,hit,lastHit=-1;
    function append(from,to){parts.push(text.slice(from,to));for(let i=from;i<to;i++)origins.push(i);}
    while((hit=text.indexOf(find,cursor))!==-1) {
      append(cursor,hit);parts.push(replacement);for(let i=0;i<replacement.length;i++)origins.push(hit);
      cursor=hit+find.length;lastHit=hit;count++;
      if(origins.length>20000)throw Error('替换后的文本超过20000字符');
    }
    append(cursor,text.length);origins.push(cursor<text.length?text.length:(lastHit>=0?lastHit:text.length));
    const value=parts.join('');
    if(!value.length||value.length>20000)throw Error('替换后的文本为空或超过20000字符');
    const mapped=mappedText(raw,value,origins);
    if(mapped.kerningRange)applyKerningModes(mapped);
    return {value:mapped,count,origins};
  }
  const lowSurrogate=code=>code>=0xdc00&&code<=0xdfff;
  function pairStart(text,end){
    if(end<=0||end>=text.length||lowSurrogate(text.charCodeAt(end))||text[end]==='\r'||text[end-1]==='\r')return -1;
    return end-(lowSurrogate(text.charCodeAt(end-1))?2:1);
  }
  function kernings(raw){
    const rows=raw.kerningRange??[],pairs=new Map(),text=raw.textKey;
    if(!Array.isArray(rows)||rows.length>20000)throw Error('字偶样式范围无效');
    let previous=0;
    for(const row of rows){
      if(row?._obj!=='kerningRange'||!Number.isInteger(row.from)||!Number.isInteger(row.to)||
          !Number.isInteger(row.kerning)||row.from<previous||row.to<=row.from||row.to>text.length)
        throw Error('字偶样式范围无效');
      for(let at=row.from;at<row.to;){
        const next=at+(text.codePointAt(at)>65535?2:1);
        if(next>row.to||lowSurrogate(text.charCodeAt(at)))throw Error('字偶超出字符边界');
        pairs.set(at,{_obj:'kerningRange',from:at,to:next,kerning:row.kerning});
        at=next;
      }
      previous=row.to;
    }
    return pairs;
  }
  function applyKerningModes(text,automatic='metricsKern'){
    const pairs=kernings(text);
    const isManual=new Uint8Array(text.textKey.length+1);
    for(const {from,to} of pairs.values()){
      // Photoshop marks the preceding character's mode as part of a manual pair.
      const start=from>0&&text.textKey[from-1]!=='\r'?from-(lowSurrogate(text.textKey.charCodeAt(from-1))?2:1):from;
      isManual.fill(1,start,to);
    }
    const mapped=[];
    for(const row of text.textStyleRange){
      let from=row.from;
      for(let to=row.from+1;to<=row.to;to++){
        if(to<row.to&&isManual[to]===isManual[from])continue;
        const style={...row.textStyle};
        if(isManual[from])style.autoKern={_enum:'autoKern',_value:'manual'};
        else if(styleSignature(style)?.autoKern?._value==='manual')style.autoKern={_enum:'autoKern',_value:automatic};
        mapped.push({...row,from,to,textStyle:style});from=to;
      }
    }
    if(mapped.length>1024)throw Error('字偶与字符样式范围超过上限');
    text.textStyleRange=mapped;
  }
  function mappedText(raw,value,origins) {
    const result={_obj:'textLayer',textKey:value};
    for(const key of ['antiAlias','orientation','textGridding'])if(raw[key]!==undefined)result[key]=clone(raw[key]);
    for(const key of ['textStyleRange','paragraphStyleRange']) {
      const ranges=styleRuns(raw,key),mapped=[];let index=0,previous=-1;
      // PS omits the shared parent on later runs; independent text needs those defaults explicitly.
      const field=key==='textStyleRange'?'textStyle':'paragraphStyle',base=ranges[0][field].baseParentStyle||{};
      const copy=source=>({...clone(source),[field]:{...clone(base),...clone(source[field])}});
      if(key==='paragraphStyleRange') {
        let from=0;
        while(from<=value.length) {
          while(index<ranges.length-1&&origins[from]>=ranges[index].to)index++;
          const newline=value.indexOf('\r',from),to=newline<0?value.length+1:newline+1;
          mapped.push({...copy(ranges[index]),from,to});from=to;
        }
        result[key]=mapped;continue;
      }
      for(let offset=0;offset<origins.length;offset++) {
        while(index<ranges.length-1&&origins[offset]>=ranges[index].to)index++;
        const source=ranges[index],prior=mapped[mapped.length-1];
        if(prior&&previous===index)prior.to=offset+1;
        else mapped.push({...copy(source),from:offset,to:offset+1});
        previous=index;
      }
      result[key]=mapped;
    }
    if(raw.kerningRange?.length){
      const pairs=kernings(raw);
      result.kerningRange=[];
      for(let end=1;end<value.length;end++){
        const start=pairStart(value,end);
        if(start<0)continue;
        const row=pairs.get(origins[start]),oldEnd=origins[end];
        if(row?.to===oldEnd&&value.slice(start,end)===raw.textKey.slice(row.from,row.to)&&
            value.codePointAt(end)===raw.textKey.codePointAt(oldEnd))
          result.kerningRange.push({...row,from:start,to:end});
      }
    }
    return result;
  }
  function styleSignature(style) {
    if(!style||typeof style!=='object')return style;
    const value={...(style.baseParentStyle?styleSignature(style.baseParentStyle):{})};
    for(const [key,item] of Object.entries(style))if(!['_obj','baseParentStyle','styleSheetHasParent','fontAvailable','fontName','fontStyleName'].includes(key)&&!key.startsWith('implied'))value[key]=item;
    return value;
  }
  function pixels(value,resolution) {
    if(!Number.isFinite(value?._value))return NaN;
    return value._unit==='pixelsUnit'?value._value:value._unit==='pointsUnit'&&Number.isFinite(resolution)&&resolution>0?value._value*resolution/72:NaN;
  }
  // On a newly reconstructed text layer Photoshop expands sparse horizontal Optyca paragraphs.
  const reconstructedParagraphDefaults={
    align:{_enum:'alignmentType',_value:'left'},autoLeadingPercentage:1.2,
    burasagari:{_enum:'burasagari',_value:'burasagariStandard'},hangingRoman:false,hyphenate:false,
    justificationGlyphDesired:1,justificationGlyphMaximum:1,justificationGlyphMinimum:1,
    justificationLetterDesired:0,justificationLetterMaximum:0,justificationLetterMinimum:0,
    justificationWordDesired:1,justificationWordMaximum:1.33,justificationWordMinimum:.8,
    kashidaWidthType:{_enum:'kashidaWidthType',_value:'kashidaWidthMedium'},
    leadingType:{_enum:'leadingType',_value:'leadingBelow'},
    preferredKinsokuOrder:{_enum:'preferredKinsokuOrder',_value:'pushIn'},textEveryLineComposer:true
  };
  function reconstructedEqual(left,right) {
    if(left===right)return true;
    if(typeof left==='number'&&typeof right==='number')return Math.abs(left-right)<1e-7;
    if(!left||!right||typeof left!=='object'||typeof right!=='object'||Array.isArray(left)!==Array.isArray(right))return false;
    const keys=Object.keys(left);
    return keys.length===Object.keys(right).length&&keys.every(key=>Object.prototype.hasOwnProperty.call(right,key)&&reconstructedEqual(left[key],right[key]));
  }
  function stylesMatch(actual,wanted,resolution,original,origins,listFormatting=false,reconstructed=false) {
    if(!same(Array.from(kernings(actual).values()),Array.from(kernings(wanted).values())))return false;
    for(const [key,field] of [['textStyleRange','textStyle'],['paragraphStyleRange','paragraphStyle']]) {
      const a=styleRuns(actual,key),b=styleRuns(wanted,key);let ai=0,bi=0;
      const signatures=ranges=>ranges.map(row=>{
        const style={...styleSignature(ranges[0][field].baseParentStyle),...styleSignature(row[field])},baseline=style.baselineShift;
        if(baseline?._unit==='pointsUnit'&&resolution===undefined)resolution=ps.app.activeDocument.resolution;
        const offset=baseline===undefined||baseline===0?0:pixels(baseline,resolution);
        if(field==='textStyle'&&Number.isFinite(offset))delete style.baselineShift;
        if(field==='textStyle'&&style.autoLeading===true)delete style.leading;
        if(field==='paragraphStyle'&&style.hyphenate===true)
          for(const [key,value] of Object.entries(hyphenationDefaults))if(style[key]===undefined)style[key]=value;
        // Photoshop omits the mojikumi descriptor when the selected set is Off.
        if(field==='paragraphStyle'&&same(style.mojiKumiName,{_enum:'mojiKumiName',_value:'Photoshop6MojiKumiNone'}))
          delete style.mojiKumiName;
        if(field==='paragraphStyle')for(const key of paragraphDistances)if(style[key]!==undefined){if(resolution===undefined)resolution=ps.app.activeDocument.resolution;style[key]=style[key]===0?0:Math.fround(pixels(style[key],resolution));}
        if(reconstructed&&field==='paragraphStyle'&&style.textComposerEngine?._value==='textOptycaComposer'&&style.directionType?._value==='dirLeftToRight'){
          for(const [name,value] of Object.entries(reconstructedParagraphDefaults))
            if(reconstructedEqual(style[name],value))delete style[name];
          for(const name of paragraphDistances)if(style[name]===0)delete style[name];
        }
        if(field==='textStyle'&&style.color?._obj==='RGBColor'){
          const {red,grain,blue}=style.color;
          if([red,grain,blue].every(Number.isFinite))
            style.color={...style.color,red:Math.fround(red/255),grain:Math.fround(grain/255),blue:Math.fround(blue/255)};
        }
        // Photoshop derives these tags from the installed face on write. Match the face by its PostScript name.
        if(field==='textStyle'&&typeof style.fontPostScriptName==='string'){
          delete style.fontScript;
          delete style.fontTechnology;
        }
        const {fontPostScriptName,...fontless}=style;
        const {autoKern,...kernless}=style;
        return {style:stable(style),fontless:stable(fontless),font:fontPostScriptName,
          kernless:stable(kernless),kerning:autoKern?._value,
          available:row[field].fontAvailable===true||row[field].baseParentStyle?.fontAvailable===true,offset};
      });
      const signaturesA=signatures(a),signaturesB=signatures(b);
      for(let offset=0;offset<=wanted.textKey.length;offset++) {
        while(ai<a.length-1&&offset>=a[ai].to)ai++;
        while(bi<b.length-1&&offset>=b[bi].to)bi++;
        const left=signaturesA[ai],right=signaturesB[bi];
        // Compare the same physical shift across descriptor unit conversions.
        const inserted=original&&origins&&offset<wanted.textKey.length&&wanted.textKey.codePointAt(offset)!==original.textKey.codePointAt(origins[offset]);
        // PS chooses a fallback for a new glyph absent from the requested font.
        const forcedSymbol=listFormatting?.marker_font==='SegoeUISymbol'&&right.font==='SegoeUISymbol';
        const fallback=field==='textStyle'&&!forcedSymbol&&inserted&&left.available&&typeof left.font==='string'&&left.font!==right.font&&left.fontless===right.fontless;
        // Photoshop stores Metrics at some paragraph ends, where there is no glyph pair.
        const pos=wanted.textKey;
        const noPair=field==='textStyle' && (offset>=pos.length-1 || pos[offset]==='\r' || pos[offset+1]==='\r');
        const terminalKern=noPair&&left.kerning==='metricsKern'&&right.kerning==='opticalKern'&&left.kernless===right.kernless;
        const paragraphDefaults=field==='paragraphStyle'&&listFormatting&&Object.entries(JSON.parse(right.style)).every(([key,value])=>{
          const actual=JSON.parse(left.style)[key];return indents.includes(key)&&Number.isFinite(actual)&&Number.isFinite(value)?Math.abs(actual-value)<.001:same(actual,value);
        });
        if(left.style!==right.style&&!fallback&&!terminalKern&&!paragraphDefaults || Number.isFinite(left.offset)&&Number.isFinite(right.offset)&&Math.abs(left.offset-right.offset)>.0001)return false;
      }
    }
    return true;
  }
  function textWriteCommand(raw) {
    const ranges=styleRuns(raw,'paragraphStyleRange');
    const uniform=ranges.every(range=>same(range.paragraphStyle,ranges[0].paragraphStyle));
    const base=uniform?styleSignature(ranges[0].paragraphStyle):null;
    return value=>{
      const to={...value};
      // The host applies adjacent pair ranges from right to left.
      if(to.kerningRange)to.kerningRange=[...to.kerningRange].reverse();
      // Rewriting identical inherited paragraphs materializes PS defaults.
      if(uniform&&value.paragraphStyleRange?.every(range=>same(styleSignature(range.paragraphStyle),base)))delete to.paragraphStyleRange;
      return {_obj:'set',_target:[{_ref:'textLayer',_enum:'ordinal',_value:'targetEnum'}],to,_options:{dialogOptions:'silent'}};
    };
  }
  function layout(raw) {
    return {antiAlias:raw.antiAlias,textGridding:raw.textGridding,orientation:raw.orientation,textClickPoint:raw.textClickPoint,transform:raw.transform,warp:raw.warp,
      textShape:raw.textShape?.map(shape=>({shapeType:shape.shapeType,orientation:shape.orientation,transform:shape.transform,
        ...(shape.char?._value==='box'?{bounds:shape.bounds}:{}),char:shape.char}))};
  }
  function paragraphLayout(raw) {
    const resolution=ps.app.activeDocument.resolution;
    const points=value=>value===undefined||value===0?0:pixels(value,resolution)*72/resolution;
    return styleRuns(raw,'paragraphStyleRange').map(range=>{const style=styleSignature(range.paragraphStyle);return {from:range.from,to:range.to,start:points(style.startIndent),first:points(style.firstLineIndent)};});
  }
  async function formatList(raw,wanted,params,target,context) {
    const rows=params?.paragraphs,resolution=ps.app.activeDocument.resolution;
    if(typeof params?.enabled!=='boolean'||!Array.isArray(rows)||!rows.length||rows.length>1024||rows.length!==wanted.paragraphStyleRange.length||
        rows.some((row,i)=>!Number.isInteger(row.from)||!Number.isInteger(row.to)||row.from!==wanted.paragraphStyleRange[i].from||row.to!==wanted.paragraphStyleRange[i].to||!Number.isInteger(row.prefix)||row.prefix<row.from||row.prefix>=row.to||['start','first'].some(k=>!Number.isFinite(row[k])||Math.abs(row[k])>1296)))throw Error('列表排版范围无效');
    if(raw.orientation?._value!=='horizontal'||raw.textShape?.length!==1||!['paint','box'].includes(raw.textShape[0].char?._value)||raw.warp?.warpStyle?._value!=='warpNone')throw Error('列表排版目前需要水平普通文字');
    if(wanted.paragraphStyleRange.some(range=>{const align=styleSignature(range.paragraphStyle).align;return align!==undefined&&align._value!=='left';}))throw Error('列表排版目前需要左对齐段落，请先在PS中调整');
    if(params.marker_font!==undefined) {
      if(!params.enabled||params.marker_font!=='SegoeUISymbol')throw Error('列表符号字体参数无效');
      let font;try{font=ps.app.fonts.getByName(params.marker_font);}catch(_){throw Error('PS未识别Segoe UI Symbol，请确认系统符号字体可用');}
      if(font?.postScriptName!==params.marker_font)throw Error('列表符号字体身份不一致');
      for(const row of rows) {
        const prefix=wanted.textKey.slice(row.from,row.prefix),symbol=prefix.trim();
        if(Array.from(symbol).length!==1||symbol.codePointAt(0)<=127)continue;
        const from=row.from+prefix.search(/\S/),to=from+symbol.length;
        wanted.textStyleRange=wanted.textStyleRange.flatMap(range=>{
          if(range.to<=from||range.from>=to)return [range];
          const style={...styleSignature(range.textStyle),_obj:'textStyle',fontPostScriptName:font.postScriptName,fontName:font.family,fontStyleName:font.style,fontScript:0,fontTechnology:1};
          return [...(range.from<from?[{...clone(range),to:from}]:[]),{...clone(range),from:Math.max(from,range.from),to:Math.min(to,range.to),textStyle:style},...(range.to>to?[{...clone(range),from:to}]:[])];
        });
      }
      if(wanted.textStyleRange.length>1024)throw Error('列表符号与正文样式超过范围上限');
    }
    let probe=null;
    try {
      const cache=new Map(),advances=[],columns=new Map();
      for(let index=0;index<rows.length;index++) {
        if(context.isCancelled)throw Error('列表排版已取消');
        const row=rows[index],paragraph=wanted.paragraphStyleRange[index];let advance=0;
        if(params.enabled&&row.prefix>row.from) {
          const prefix=wanted.textKey.slice(row.from,row.prefix);
          if(!prefix.endsWith('\t'))throw Error('列表正文起点缺少制表符');
          const at=Math.min(row.prefix,wanted.textKey.length-1),single=mappedText(wanted,'M',[at,at]);
          const text=prefix+'M',origins=Array.from({length:text.length+1},(_,i)=>Math.min(row.from+i,at)),full=mappedText(wanted,text,origins);
          const key=stable([prefix,full.textStyleRange,single.textStyleRange]);
          if(cache.has(key))advance=cache.get(key);
          else {
            if(probe===null) {
              const seed={...clone(raw),...single,textShape:[{...clone(raw.textShape[0]),char:{_enum:'char',_value:'paint'}}]};
              delete seed.textShape[0].bounds;
              const [made]=await batch([{_obj:'make',_target:[{_ref:'textLayer'}],using:seed,_options:{dialogOptions:'silent'}}]);
              const selected=await capture();
              if(selected.document_id!==target.document_id||selected.layer_ids.length!==1||selected.active_layer_id===target.active_layer_id||made.layerID!==selected.active_layer_id)throw Error('列表测量图层身份无效');
              probe=selected.active_layer_id;
              await batch([{_obj:'set',_target:[{_ref:'layer',_id:probe}],to:{_obj:'layer',opacity:{_unit:'percentUnit',_value:0}},_options:{dialogOptions:'silent'}}]);
            }
            const write=value=>({_obj:'set',_target:[{_ref:'textLayer',_enum:'ordinal',_value:'targetEnum'}],to:{...value,paragraphStyleRange:[{from:0,to:value.textKey.length+1,paragraphStyle:{_obj:'paragraphStyle',align:{_enum:'alignmentType',_value:'left'},startIndent:{_unit:'pointsUnit',_value:0},firstLineIndent:{_unit:'pointsUnit',_value:0}}}]},_options:{dialogOptions:'silent'}});
            const read={_obj:'get',_target:[{_ref:'property',_property:'textKey'},{_ref:'layer',_id:probe}],_options:{dialogOptions:'silent'}};
            const measured=await batch([write(full),read,write(single),read]);
            advance=(pixels(measured[1].textKey?.boundingBox?.right,resolution)-pixels(measured[3].textKey?.boundingBox?.right,resolution))*72/resolution;
            if(!Number.isFinite(advance)||advance<=0||advance>1296)throw Error('无法核对列表符号宽度');
            cache.set(key,advance);
          }
        }
        const level=(wanted.textKey.slice(row.from,row.prefix).match(/^ */)?.[0].length||0)/4;
        advances.push({advance,level});columns.set(level,Math.max(columns.get(level)||0,advance));
      }
      for(let index=0;index<rows.length;index++) {
        const row=rows[index],paragraph=wanted.paragraphStyleRange[index],{advance,level}=advances[index];
        // Shorter numbers move right so every body in this level shares a column.
        const start=advance?row.start+row.first+columns.get(level):row.start,first=advance?-advance:row.first;
        if(Math.abs(start)>1296||Math.abs(first)>1296)throw Error('列表缩进超出PS范围');
        // Readback's implied values override edits if sent back to Photoshop.
        const style=styleSignature(paragraph.paragraphStyle);
        paragraph.paragraphStyle={...style,_obj:'paragraphStyle',...(advance?{align:{_enum:'alignmentType',_value:'left'}}:{}),startIndent:{_unit:'pointsUnit',_value:start},firstLineIndent:{_unit:'pointsUnit',_value:first}};
      }
    } finally {
      if(probe!==null)await batch([{_obj:'delete',_target:[{_ref:'layer',_id:probe}],_options:{dialogOptions:'silent'}},{_obj:'select',_target:[{_ref:'layer',_id:target.active_layer_id}],makeVisible:false,_options:{dialogOptions:'silent'}}]);
    }
  }
  function canProof(doc){
    return typeof options.saveProof==='function' &&
      doc.mode===ps.constants.DocumentMode.RGB && doc.bitsPerChannel===ps.constants.BitsPerChannelType.EIGHT &&
      doc.colorProfileName==='sRGB IEC61966-2.1' && doc.width<=8192 && doc.height<=8192 && doc.width*doc.height<=16777216;
  }
  function canIndent(raw){
    const shape=raw.textShape?.[0];
    return raw.orientation?._value==='horizontal' && raw.textShape?.length===1 &&
      shape?.char?._value==='box' && (shape.columnCount??1)===1 && (shape.rowCount??1)===1 &&
      raw.warp?.warpStyle?._value==='warpNone';
  }
  function boxSize(raw){
    if(!canIndent(raw))return null;
    const shape=raw.textShape[0],bounds=shape.bounds;
    const upright=m=>!m||[m.xx-1,m.yy-1,m.xy,m.yx].every(v=>Math.abs(v)<.00001);
    if(!bounds||!upright(raw.transform)||!upright(shape.transform))return null;
    const size=[bounds.right-bounds.left,bounds.bottom-bounds.top];
    return size.every(v=>Number.isFinite(v)&&v>=1&&v<=100000)?size:null;
  }
  function canKern(raw){
    return raw.orientation?._value==='horizontal'&&raw.textShape?.length===1&&
      ['paint','box'].includes(raw.textShape[0].char?._value)&&raw.warp?.warpStyle?._value==='warpNone';
  }
  function proofVisibility(layers,parent=0){
    return Array.from(layers,layer=>[[layer.id,parent,layer.visible],
      ...(layer.kind===ps.constants.LayerKind.GROUP?proofVisibility(layer.layers,layer.id):[])]).flat();
  }
  async function historyID(){
    const [state]=await batch([historyRequest()]);
    if(!Number.isSafeInteger(state.ID))throw Error('无法核对排版历史');
    return state.ID;
  }
  async function proofStamp(doc,isolated=false){
    return {history:await historyID(),saved:doc.saved,count:doc.historyStates.length,documents:Array.from(ps.app.documents,d=>d.id),
      size:[doc.width,doc.height,doc.resolution],
      ...(isolated?{visibility:proofVisibility(doc.layers)}:{})};
  }
  let fontCatalog=null;
  async function availableFonts(refresh=false){
    if(refresh)fontCatalog=null;
    if(fontCatalog)return fontCatalog;
    const rows=new Map();
    const add=(family,style,id)=>{
      if(typeof id==='string' && id.length>0 && id.length<=200 && !/[\x00-\x1f]/.test(id) &&
          typeof family==='string' && family.length>0 && family.length<=160 && typeof style==='string' && style.length<=110 &&
          !rows.has(id))rows.set(id,[family,style,id]);
    };
    try {
      const [result]=await batch([{_obj:'get',_target:[{_ref:'property',_property:'fontList'},
        {_ref:'application',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'silent'}}]);
      const {fontFamilyName,familyName,fontStyleName,fontPostScriptName}=result.fontList||{};
      const families=fontFamilyName??familyName;
      if([families,fontStyleName,fontPostScriptName].every(Array.isArray)&&families.length===fontStyleName.length&&families.length===fontPostScriptName.length)
        for(let i=0;i<Math.min(families.length,4096);++i)add(families[i],fontStyleName[i],fontPostScriptName[i]);
    }catch(_){}
    if(!rows.size)try {
      const fonts=ps.app.fonts,count=Math.min(fonts.length,4096);
      for(let i=0;i<count;++i){
        if(i>0 && i%24===0)await new Promise(resolve=>setTimeout(resolve,0));
        const font=fonts[i];add(font?.family,font?.style,font?.postScriptName);
      }
    }catch(_){}
    if(!rows.size)return [];
    fontCatalog=Array.from(rows.values()).sort((a,b)=>a[0].localeCompare(b[0])||a[1].localeCompare(b[1]));
    return fontCatalog;
  }
  async function tableAnchor(target) {
    if(target.session!==session || target.layer_ids.length!==1)throw Error('请在画布中单选一个放置表格的图层');
    const doc=ps.app.activeDocument;
    if(doc.mode!==ps.constants.DocumentMode.RGB || doc.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT)throw Error('表格需要 RGB 8 位文档');
    const [before,metadata,after]=await batch([historyRequest(),descriptorCommands(target)[1],historyRequest()]);
    if(!Number.isSafeInteger(before.ID)||before.ID!==after.ID||!sameTarget(await capture(),target))throw Error('表格目标已改变');
    const xmp=metadata.XMPMetadataAsUTF8??'';
    if(typeof xmp!=='string'||xmp.length>2097152)throw Error('图层元数据无效');
    return {history:before.ID,XMPMetadataAsUTF8:xmp,document:[doc.width,doc.height,doc.resolution]};
  }
  function installedFace(id){
    try{
      const face=ps.app.fonts.getByName(id);
      if(face?.postScriptName===id && face.family && typeof face.style==='string')
        return {fontPostScriptName:id,fontName:face.family,fontStyleName:face.style};
    }catch(_){}
    return null;
  }
  async function newTextFace(defaults){
    if(!defaults?.font)return null;
    const exact=installedFace(defaults.font);
    if(exact)return exact;
    // A font can be removed while Photoshop is running. Recheck the host
    // catalogue before falling back to another face in the remembered family.
    const rows=await availableFonts(true),family=rows.filter(row=>row[0]===defaults.family);
    const row=rows.find(row=>row[2]===defaults.font) ||
      family.find(row=>/^(regular|normal|常规|标准)$/i.test(row[1])) || family[0] ||
      rows.find(row=>row[2]==='MicrosoftYaHei') || rows[0];
    return row?{fontName:row[0],fontStyleName:row[1],fontPostScriptName:row[2]}:null;
  }
  async function read(fast=false,trace=null,tableOnly=false,newText=false,defaults=null) {
    snapshot=null;
    const now=()=>typeof performance!=='undefined'&&typeof performance.now==='function'?performance.now():Date.now();
    let started=now(),target;
    try {target=await capture();}
    finally {if(trace)trace.target_ms=Math.round(now()-started);}
    if(tableOnly||newText){
      const row=await tableAnchor(target),doc=ps.app.activeDocument,revision=session+':table:'+String(++serial);
      snapshot={target,row,revision,time:Date.now(),tableOnly:true,newText};
      if(newText){
        const size=Number.isFinite(defaults?.size)&&defaults.size>=.01&&defaults.size<=1296?
          defaults.size:Math.min(24,doc.height*.075*72/doc.resolution);
        const face=await newTextFace(defaults),em=size*doc.resolution/72/doc.height;
        if(defaults?.font && !sameTarget(await capture(),target))throw Error('新建文字目标已改变');
        const rgb=ps.app.foregroundColor.rgb;
        const channels=[rgb.red,rgb.green,rgb.blue];
        if(!channels.every(v=>Number.isFinite(v)&&v>=0&&v<=255))throw Error('无法读取 Photoshop 前景色');
        const style={face,size:{_unit:'pointsUnit',_value:size},
          color:{_obj:'RGBColor',red:rgb.red,grain:rgb.green,blue:rgb.blue}};
        snapshot.newStyle=style;
        const initial=newPointText(snapshot,[.1,.1],doc);
        return {target,revision,name:'新建文字',text:'',new_text:true,resolution:doc.resolution,
          typography_supported:true,style_scope_supported:true,typography_runs_supported:true,fonts_available:true,
          advanced_typography:true,extended_typography:true,opentype_supported:true,
          paragraph_alignment_supported:true,paragraph_indents_supported:canIndent(initial),kerning_supported:canKern(initial),
          text_rgb:doc.colorProfileName==='sRGB IEC61966-2.1',table_document:row.document,canvas_history:row.history,
          object_text_frame:{box:[.1,.1,1,1],em,wrap:false,color:channels.map(Math.round)},
          style_source:{textStyleRange:initial.textStyleRange,paragraphStyleRange:initial.paragraphStyleRange,kerningRange:[]},
          canvas_reference_available:typeof ps.imaging?.getPixels==='function'||canProof(doc)};
      }
      return {target,revision,name:doc.title||doc.name||'表格',text:'',table_only:true,table_document:row.document,
        canvas_history:row.history,canvas_reference_available:typeof ps.imaging?.getPixels==='function'||canProof(doc)};
    }
    const stamp=fast?{}:null;
    let row;
    started=now();
    try {row=await descriptor(target,true,stamp);}
    finally {if(trace)trace.descriptor_ms=Math.round(now()-started);}
    const revision=session+':text:'+String(++serial);
    snapshot={target,row,revision,time:Date.now()};
    const doc=ps.app.activeDocument,supportsProof=canProof(doc);
    if(trace)Object.assign(trace,{source_width:doc.width,source_height:doc.height,characters:row.textKey?.textKey?.length??0});
    const capabilities={split_typography_supported:true,canvas_reference_available:typeof ps.imaging?.getPixels==='function'||supportsProof,advanced_typography:true,typography_runs_supported:true,opentype_supported:true,kerning_supported:row.layerKind===5||canKern(row.textKey),
      east_asian_paragraph_supported:supportsEastAsianParagraph(row.textKey),
      ...(doc.mode===ps.constants.DocumentMode.RGB && doc.bitsPerChannel===ps.constants.BitsPerChannelType.EIGHT
        ?{table_document:[doc.width,doc.height,doc.resolution]}:{}),
      box_shift_supported:row.layerKind===5||row.textKey.textClickPoint?.horizontal?._unit==='percentUnit',text_rgb:doc.mode===ps.constants.DocumentMode.RGB &&
      doc.bitsPerChannel===ps.constants.BitsPerChannelType.EIGHT && doc.colorProfileName==='sRGB IEC61966-2.1',
      ...(fast?{canvas_history:stamp.history,fonts_available:true,...(fontCatalog?{fonts:fontCatalog}:{})}:
        {fonts:(await availableFonts()).map(([family,style,id])=>[[family,style].filter(Boolean).join(' '),id])})};
    const objectProof=supportsProof?{object_proof:true,isolated_proof:true,proof_size:[doc.width,doc.height],proof_resolution:doc.resolution}: {};
    if(row.layerKind===5)return {target,revision,name:row.name,object_xmp:row.XMPMetadataAsUTF8,object_split_supported:true,typography_supported:true,style_scope_supported:true,extended_typography:true,...capabilities,...objectProof,box_resize_available:true,object_frame:row.smartObjectMore?.transform,object_canvas_size:[doc.width,doc.height]};
    return {target,revision,proof_available:supportsProof,proof_encoding:'png',...capabilities,...objectProof,
      text:row.textKey.textKey,name:row.name,list_xmp:row.XMPMetadataAsUTF8,list_paragraphs:paragraphLayout(row.textKey),
      typography_supported:true,style_scope_supported:true,extended_typography:true,paragraph_alignment_supported:row.textKey.orientation?._value==='horizontal',paragraph_indents_supported:canIndent(row.textKey),box_size:boxSize(row.textKey),resolution:ps.app.activeDocument.resolution,style_source:{textStyleRange:row.textKey.textStyleRange,paragraphStyleRange:row.textKey.paragraphStyleRange,kerningRange:row.textKey.kerningRange||[]}};
  }
  async function finishEditing(request,saved) {
    const tool=await ps.core.getActiveTool(),kind=tool?.classID??tool?.classId;
    if(tool?.isModal===false)return;
    if(tool?.isModal!==true||!['typeCreateOrEditTool','typeVerticalCreateOrEditTool'].includes(kind))throw Error('请先结束当前PS工具操作，再写回文字');
    if(Date.now()>request.expires_at_ms)throw Error('文本操作已取消');
    if(!same(await descriptor(request.target),saved.row))throw Error('文字内容或样式已改变，请重新读取');
    const current=await ps.core.getActiveTool();
    if(Date.now()>request.expires_at_ms)throw Error('文本操作已取消');
    if(current?.isModal!==true||(current.classID??current.classId)!==kind)throw Error('PS工具编辑状态已改变，本次未写回');
    // Commit the user's native edit before requesting our own modal scope.
    try {
      await ps.core.endModalToolState(true);
      if((await ps.core.getActiveTool())?.isModal!==false||!sameTarget(await capture(),request.target))throw Error('文字编辑退出或目标待核对');
    } catch(error) {error.resultUnknown=true;throw error;}
    if(!same(await descriptor(request.target),saved.row))throw Error('PS文字编辑已确认，最新内容已保留；请重新读取后写回');
  }
  // Product defaults for a new point-text object. All editable typography is
  // explicit so applying it does not depend on the last-used Photoshop type tool.
  function newPointText(saved,origin,doc,box=null){
    const px=value=>({_unit:'pixelsUnit',_value:value});
    const choice=(type,value)=>({_enum:type,_value:value});
    const em=saved.newStyle.size._value*doc.resolution/72;
    const character={
      _obj: 'textStyle', fontPostScriptName: 'MicrosoftYaHei', fontName: 'Microsoft YaHei',
      fontStyleName: 'Regular', fontScript: 25, fontTechnology: 1, fontAvailable: true, horizontalScale: 100,
      verticalScale: 100, syntheticBold: false, syntheticItalic: false, autoLeading: true, tracking: 0,
      baselineShift: px(0), impliedBaselineShift: px(0), characterRotation: 0,
      autoKern: choice('autoKern', 'metricsKern'), fontCaps: choice('fontCaps', 'normal'),
      digitSet: choice('digitSet', 'defaultDigits'), dirOverride: choice('dirOverride', 'dirOverrideDefault'),
      kashidas: choice('kashidas', 'kashidaDefault'), diacVPos: choice('diacVPos', 'diacVPosOpenType'),
      diacXOffset: px(0), diacYOffset: px(0), markYDistFromBaseline: px(100),
      baseline: choice('baseline', 'normal'), otbaseline: choice('otbaseline', 'normal'),
      strikethrough: choice('strikethrough', 'strikethroughOff'), underline: choice('underline', 'underlineOff'),
      underlineOffset: px(0), ligature: true, altligature: false, contextualLigatures: false,
      alternateLigatures: false, oldStyle: false, fractions: false, ordinals: false, swash: false, titling: false,
      connectionForms: false, stylisticAlternates: false, stylisticSets: 0, ornaments: false,
      justificationAlternates: false, figureStyle: choice('figureStyle', 'normal'), proportionalMetrics: false,
      kana: false, italics: false, ruby: false, baselineDirection: choice('baselineDirection', 'rotated'),
      textLanguage: choice('textLanguage', 'chineseLanguage'),
      japaneseAlternate: choice('japaneseAlternate', 'defaultForm'), mojiZume: 0,
      gridAlignment: choice('gridAlignment', 'roman'), enableWariChu: false, wariChuCount: 2, wariChuLineGap: 0,
      wariChuScale: 0.5, wariChuWidow: 2, wariChuOrphan: 2,
      wariChuJustification: choice('wariChuJustification', 'wariChuAutoJustify'), tcyUpDown: 0, tcyLeftRight: 0,
      leftAki: -1, rightAki: -1, jiDori: 0, noBreak: false,
      color: clone(saved.newStyle.color),
      strokeColor: {_obj: 'RGBColor', red: 0, grain: 0, blue: 0}, fill: true, stroke: false, fillFirst: true,
      fillOverPrint: false, strokeOverPrint: false, lineCap: choice('lineCap', 'buttCap'),
      lineJoin: choice('lineJoin', 'miterJoin'), lineWidth: px(1), miterLimit: px(4), lineDashoffset: 0,
      styleSheetHasParent: true,
      size:px(em), impliedFontSize:px(em)
    };
    if(saved.newStyle.face){
      Object.assign(character,saved.newStyle.face);
      if(character.fontPostScriptName!=='MicrosoftYaHei'){
        delete character.fontScript;delete character.fontTechnology;
      }
    }
    const paragraph={
      _obj: 'paragraphStyle', styleSheetHasParent: true, align: choice('alignmentType', 'left'),
      firstLineIndent: px(0), impliedFirstLineIndent: px(0), startIndent: px(0), impliedStartIndent: px(0),
      endIndent: px(0), impliedEndIndent: px(0), spaceBefore: px(0), impliedSpaceBefore: px(0), spaceAfter: px(0),
      impliedSpaceAfter: px(0), autoLeadingPercentage: 1.75, leadingType: choice('leadingType', 'leadingAbove'),
      directionType: choice('directionType', 'dirLeftToRight'),
      kashidaWidthType: choice('kashidaWidthType', 'kashidaWidthMedium'), hyphenate: false,
      justificationWordMinimum: 0.800000011920929, justificationWordDesired: 1,
      justificationWordMaximum: 1.3300000429153442, justificationLetterMinimum: 0, justificationLetterDesired: 0,
      justificationLetterMaximum: 0, justificationGlyphMinimum: 1, justificationGlyphDesired: 1,
      justificationGlyphMaximum: 1, hangingRoman: false, burasagari: choice('burasagari', 'burasagariNone'),
      preferredKinsokuOrder: choice('preferredKinsokuOrder', 'pushIn'),
      kinsokuSetName: choice('kinsokuSetName', 'Hard'),
      mojiKumiName: choice('mojiKumiName', 'Photoshop6MojiKumiSet2'), textEveryLineComposer: false,
      textComposerEngine: choice('textComposerEngine', 'textOptycaComposer')
    };
    const shape={
      _obj: 'textShape', char: choice('char', 'paint'), orientation: choice('orientation', 'horizontal'),
      transform: {_obj: 'transform', xx: 1, xy: 0, yx: 0, yy: 1, tx: 0, ty: 0}, rowCount: 1, columnCount: 1,
      rowMajorOrder: true, rowGutter: px(0), columnGutter: px(0), spacing: px(0),
      frameBaselineAlignment: choice('frameBaselineAlignment', 'alignByAscent'), firstBaselineMinimum: px(0),
      base: {_obj: 'paint', horizontal: 0, vertical: 0}
    };
    if(box){
      if(!Array.isArray(box)||box.length!==2||!box.every(side=>Number.isFinite(side)&&side>=1&&side<=100000))
        throw Error('文字框尺寸超出范围');
      shape.char=choice('char','box');
      delete shape.base;
      shape.bounds={_obj:'rectangle',left:0,top:0,right:box[0],bottom:box[1]};
    }
    return {_obj:'textLayer',textKey:'',textStyleRange:[{_obj:'textStyleRange',from:0,to:1,textStyle:character}],
      paragraphStyleRange:[{_obj:'paragraphStyleRange',from:0,to:1,paragraphStyle:paragraph}],
      orientation:shape.orientation,antiAlias:choice('antiAliasType','antiAliasSharp'),
      textGridding:choice('textGridding','none'),textShape:[shape],kerningRange:[],
      warp:{_obj:'warp',warpStyle:choice('warpStyle','warpNone'),warpValue:0,warpPerspective:0,
        warpPerspectiveOther:0,warpRotate:shape.orientation},
      textClickPoint:{_obj:'paint',horizontal:{_unit:'percentUnit',_value:origin[0]*100},
        vertical:{_unit:'percentUnit',_value:100*(origin[1]+em/doc.height)}}};
  }
  async function prepareObject(request,params){
    const saved=snapshot;
    if(!saved||params?.revision!==saved.revision||!sameTarget(saved.target,request.target)||Date.now()-saved.time>1800000)throw Error('文字对象读取已过期');
    let proofBefore=null;
    const doc=ps.app.activeDocument;
    if(saved.newText){
      if(params.new_text!==true || request.object_proof || params.cells || params.object_source ||
         (await ps.core.getActiveTool())?.isModal!==false)throw Error('新文字放置目标已改变');
      const row=await tableAnchor(request.target);
      if(Date.now()>request.expires_at_ms||!same(row,saved.row))throw Error('画布已改变，请重新打开新建文字');
      const origin=params.position;
      if(!Array.isArray(origin)||origin.length!==2||origin.some(n=>!Number.isFinite(n)||n<0||n>1))throw Error('文字起点超出画布');
      const raw=newPointText(saved,origin,doc,params.box_size),wanted=plan(raw,params,doc.resolution,doc.width).value;
      return {kind:'new-text',row,anchor_history:row.history,before_xmp:row.XMPMetadataAsUTF8,
        source:{schema:1,canvas:{width:doc.width,height:doc.height,resolution:doc.resolution,mode:'RGB',depth:8,profile:doc.colorProfileName},
          layer:{name:'文字',text:{...raw,...wanted},xmp:''}}};
    }
    if(request.object_proof===true){
      if(!canProof(doc)||(await ps.core.getActiveTool())?.isModal!==false)throw Error('当前 Photoshop 或文档尚不能静默预览矢量对象');
      proofBefore=await proofStamp(doc,request.proof_isolated===true);
    }else if(saved.tableOnly){
      if(!params.cells||params.text_edit||params.object_source||(await ps.core.getActiveTool())?.isModal!==false)throw Error('请先结束当前编辑再创建独立表格');
    }else await finishEditing(request,saved);
    const row=saved.tableOnly?await tableAnchor(request.target):await descriptor(request.target,true);if(!same(row,saved.row))throw Error('文字或对象已改变，请重新读取');
    const existing=!saved.tableOnly && row.layerKind===5;
    if(saved.tableOnly && (request.object_proof || !params.cells))throw Error('独立表格只支持创建新对象');
    if(params.breaks!==undefined){
      if(!existing||request.object_proof||params.object_source?.schema!==1||
          !/^[0-9a-f]{64}$/.test(params.object_render))throw Error('文字对象分组目标无效');
      const model=params.object_source,canvas=model.canvas;
      if(canvas.mode!=='RGB'||canvas.depth!==8)throw Error('文字对象拆分需要 RGB 8 位源');
      const stamp=await proofStamp(doc,true);
      const started=Date.now();
      const groups=await ps.core.executeAsModal(async context=>{
        if(context.isCancelled||Date.now()>request.expires_at_ms||!same(await descriptor(request.target,true),row)||
            !same(stamp,await proofStamp(doc,true)))throw Error('拆分前文字对象已改变');
        const inventory=()=>Array.from(ps.app.documents,d=>d.id).sort((a,b)=>a-b);
        const before=inventory();let scratch;
        try{
          scratch=await ps.app.createDocument({name:'文字拆分 '+request.id,width:canvas.width,height:canvas.height,
            resolution:canvas.resolution,mode:'RGBColorMode',fill:'transparent',profile:canvas.profile});
          if(!scratch||before.includes(scratch.id)||scratch.id!==ps.app.activeDocument.id||scratch.width!==canvas.width||
              scratch.height!==canvas.height||Math.abs(scratch.resolution-canvas.resolution)>.001||
              scratch.colorProfileName!==canvas.profile||scratch.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT)
            throw Error('无法核对文字测量画布');
          const raw=model.layer.text;
          const [made]=await batch([{_obj:'make',_target:[{_ref:'textLayer'}],using:clone(raw),_options:{dialogOptions:'silent'}}]);
          const target=await capture();
          if(target.document_id!==scratch.id||target.layer_ids.length!==1||target.active_layer_id!==made.layerID)
            throw Error('无法核对文字测量图层');
          // A single make can drop the composer and direction of the last real paragraph.
          // Apply the editable fields to the identified scratch layer before verifying all runs.
          const restored={_obj:'textLayer'};
          for(const name of ['textKey','textStyleRange','paragraphStyleRange','antiAlias','orientation','textGridding','textShape','textClickPoint','transform','warp','kerningRange'])
            if(raw[name]!==undefined)restored[name]=clone(raw[name]);
          await batch([{_obj:'set',_target:[{_ref:'textLayer',_id:made.layerID}],to:restored,_options:{dialogOptions:'silent'}}]);
          const measured=await descriptor(target);
          if(!reconstructedEqual(layout(measured.textKey),layout(raw))||!stylesMatch(measured.textKey,raw,canvas.resolution,undefined,undefined,false,true)||
              measured.textKey.textKey!==raw.textKey)throw Error('文字测量源与对象排版不一致');
          let wanted=Object.prototype.hasOwnProperty.call(params,'value')?plan(measured.textKey,params,canvas.resolution,canvas.width).value:null;
          if(params.list_layout){
            if(!wanted)throw Error('缺少列表文字映射');
            await formatList(measured.textKey,wanted,params.list_layout,target,context);
          }
          const preview={...saved,row:measured,target};
          return await split({...request,target,text:params},{saved:preview,context,wanted});
        }finally{
          try{
            if(!scratch){
              const added=Array.from(ps.app.documents).filter(d=>!before.includes(d.id));
              if(added.length===1&&added[0].title==='文字拆分 '+request.id)scratch=added[0];
            }
            if(scratch&&!before.includes(scratch.id))await scratch.closeWithoutSaving();
            if(!same(inventory(),before)||ps.app.activeDocument.id!==doc.id||!same(stamp,await proofStamp(doc,true))||
                !same(await descriptor(request.target,true),row))throw Error('文字拆分测量恢复结果待核对');
          }catch(error){error.resultUnknown=true;throw error;}
        }
      },{commandName:'测量分组文字',timeOut:0});
      return {kind:'smart-object',row,before_xmp:row.XMPMetadataAsUTF8,before_render:params.object_render,
        transform:row.smartObjectMore?.transform,split_groups:groups,source:model,measure_history:stamp.history,measure_started_ms:started,measure_finished_ms:Date.now()};
    }
    if(params.cells){
      const cells=params.cells;
      if(!Array.isArray(cells)||!cells.length||cells.length>12||!Array.isArray(cells[0])||!cells[0].length||cells[0].length>8||
         cells.some(r=>!Array.isArray(r)||r.length!==cells[0].length||r.some(c=>typeof c!=='string'||Array.from(c).length>128||/[\x00-\x1f]/.test(c))))throw Error('表格单元格无效');
      if(doc.mode!==ps.constants.DocumentMode.RGB||doc.bitsPerChannel!==ps.constants.BitsPerChannelType.EIGHT)throw Error('表格需要 RGB 8 位文档');
      if(existing&&(!params.object_source||!/^[0-9a-f]{64}$/.test(params.object_render)))throw Error('对象源身份不完整');
      const updating=existing&&params.object_source.schema===3;
      const layout=params.layout,position=params.position;
      if(layout!==undefined && (!layout||typeof layout!=='object'||Array.isArray(layout)||!Object.keys(layout).length||
          Object.keys(layout).some(k=>!['width','height','align'].includes(k))||
          ['width','height'].some(k=>k in layout && (!Number.isInteger(layout[k])||layout[k]<1||layout[k]>30000))||
          ('align' in layout&&!['left','center','right'].includes(layout.align))))throw Error('表格宽高或对齐方式无效');
      if(position!==undefined && (updating||!Array.isArray(position)||position.length!==2||
          position.some(x=>!Number.isFinite(x)||x<0||x>1)))throw Error('表格放置位置无效');
      const canvas=updating?{...params.object_source.canvas}:{width:Math.min(doc.width,Math.max(1,Math.round(cells[0].length*110*doc.resolution/72))),height:Math.min(doc.height,Math.max(1,Math.round(cells.length*32*doc.resolution/72))),resolution:doc.resolution,mode:'RGB',depth:8,profile:doc.colorProfileName};
      if(layout?.width!==undefined)canvas.width=layout.width;
      if(layout?.height!==undefined)canvas.height=layout.height;
      if(!updating&&(canvas.width>doc.width||canvas.height>doc.height))throw Error('表格宽高超过 Photoshop 画布');
      const align=layout?.align||(updating?params.object_source.align:undefined)||'left';
      let textUpdate;
      if(params.text_edit){
        if(existing||request.object_proof||params.text_edit.revision!==params.revision)throw Error('文字和表格的合并目标已改变');
        const text=await prepareTextObject(request,params.text_edit,row,proofBefore,doc);
        if(text.kind!=='text'||!same(text.row,row))throw Error('文字目标在表格准备期间已改变');
        textUpdate=text.source.layer;
      }
      return {kind:updating?'smart-object':'new-table',row,proofBefore,...(textUpdate?{text_update:textUpdate}:{}),before_xmp:row.XMPMetadataAsUTF8,
        ...(existing?{before_render:params.object_render,transform:row.smartObjectMore?.transform}:{before_text:row.textKey}),
        ...(saved.tableOnly?{anchor_history:row.history}:{}),...(position?{table_position:position}:{}),source:{schema:3,canvas,table:cells,...(align==='left'?{}:{align})}};
    }
    return prepareTextObject(request,params,row,proofBefore,doc);
  }
  async function prepareTextObject(request,params,row,proofBefore,doc){
    const existing=row.layerKind===5,raw=existing?params.object_source?.layer?.text:row.textKey;
    if(!raw||existing&&(!params.object_source||!/^[0-9a-f]{64}$/.test(params.object_render)))throw Error('文字对象源或显示校验缺失');
    if(existing&&plannedStyles(params).length&&params.object_source.schema!==1){
      // The service verifies the canonical source, embedded PDF and complete edit
      // before granting this single fixed-fixture dispatch. Normal updates retain their gate.
      const model=params.object_source;
      const reference={72:'af6782f84697093defe6f9a3cca3d43154ee14c6d88e993a1d7b41b2c8ab26cc',
        300:'c1b797f85097f6f6ad315ccda201cf08bc643c65263277298c66a28e7d2a415b'};
      if(request.list_v1_mixed_fixture!==true||request.object_proof||model.schema!==2||
         model.renderer!=='list-v1'||reference[model.canvas?.resolution]!==params.object_render)
        throw Error('此历史文字对象暂不支持排版修改');
    }
    const wanted=plan(raw,params,existing?params.object_source.canvas.resolution:undefined,
      existing?params.object_source.canvas.width:undefined).value;
    const canvas=existing?params.object_source.canvas:{width:doc.width,height:doc.height,resolution:doc.resolution,mode:doc.mode===ps.constants.DocumentMode.RGB?'RGB':'unsupported',depth:doc.bitsPerChannel===ps.constants.BitsPerChannelType.EIGHT?8:0,profile:doc.colorProfileName};
    if(canvas.mode!=='RGB'||canvas.depth!==8)throw Error('矢量文字对象目前仅支持RGB8源');
    const legacy=existing&&params.object_source.schema===2;
    const originalXmp=existing?params.object_source.layer.xmp:row.XMPMetadataAsUTF8;
    if(legacy && request.object_proof)throw Error('旧版文字对象在确认更新时迁移，请先结束预览');
    if(Object.prototype.hasOwnProperty.call(params,'list_xmp')&&params.list_xmp!==originalXmp&&!params.list_layout)
      throw Error('矢量列表缺少排版数据');
    if(params.list_layout){
      if(typeof params.list_xmp!=='string'||Math.abs(doc.resolution-canvas.resolution)>.001)throw Error('当前对象无法测量列表字宽');
      await ps.core.executeAsModal(async context=>{
        if(context.isCancelled||Date.now()>request.expires_at_ms||!same(await descriptor(request.target,true),row))throw Error('列表目标已改变');
        const stamp=await proofStamp(doc,true);
        if(request.proof_history!==undefined&&request.proof_history!==stamp.history)throw Error('画布自草稿预览后已改变');
        const history=await context.hostControl.suspendHistory({documentID:doc.id,name:'测量矢量列表'});
        try{await formatList(raw,wanted,params.list_layout,request.target,context);}
        finally{
          try{
            await context.hostControl.resumeHistory(history,false);
            if(!same(await descriptor(request.target,true),row)||!same(await proofStamp(doc,true),stamp))throw Error('列表测量后的原稿状态待核对');
          }catch(error){error.resultUnknown=true;throw error;}
        }
      },{commandName:'测量矢量列表'});
    }
    return {kind:existing?'smart-object':'text',row,proofBefore,before_xmp:row.XMPMetadataAsUTF8,...(!existing?{before_text:row.textKey}:{transform:row.smartObjectMore?.transform,before_render:params.object_render}),
      source:{schema:1,canvas,layer:{name:row.name,text:{...raw,...wanted},xmp:Object.prototype.hasOwnProperty.call(params,'list_xmp')?params.list_xmp:originalXmp}}};
  }
  async function finishObject(request,prepared,native,expected){
    if(native.phase!=='completed'){
      let unknown=native.result_unknown===true;
      if(!unknown)try{const row=prepared.anchor_history!==undefined?await tableAnchor(request.target):await descriptor(request.target,true);unknown=!same(row,prepared.row);}catch(_){unknown=true;}
      const error=Error(native.error||'文字对象执行失败');error.resultUnknown=unknown;throw error;
    }
    if(request.object_proof===true){
      const f=native.result,scale=request.proof_scale??1,before=prepared.proofBefore;
      if(f?.verified!==true||f.restored!==true||f.frame_id!==request.id||f.document_id!==request.target.document_id||
         f.layer_id!==request.target.active_layer_id||f.history!==before?.history||f.scale!==scale||
         (f.isolated??false)!==(request.proof_isolated===true)||
         f.width!==before.size[0]*scale||f.height!==before.size[1]*scale||
         !same(await descriptor(request.target,true),prepared.row)||!same(await proofStamp(ps.app.activeDocument,request.proof_isolated===true),before))
        throw Error('矢量草稿恢复结果待核对');
      return f;
    }
    const target=await capture();
    if(target.document_id!==request.target.document_id||target.layer_ids.length!==1||target.active_layer_id!==native.result?.layer_id){const e=Error('文字对象目标结果待核对');e.resultUnknown=true;throw e;}
    if(prepared.split_groups){
      const ids=native.result?.layer_ids,groups=expected.groups;
      if(native.result?.verified!==true||!Array.isArray(ids)||!Array.isArray(groups)||ids.length!==groups.length||
          groups.length!==prepared.split_groups.length||ids.length!==native.result.count||ids[0]!==target.active_layer_id||
          ids.includes(request.target.active_layer_id)||new Set(ids).size!==ids.length)throw Error('分组对象身份不一致');
      for(let i=0;i<ids.length;i++){
        const id=ids[i],specific={...target,layer_ids:[id],active_layer_id:id};
        const [row,meta,embedded]=await batch([...descriptorCommands(specific),
          {_obj:'get',_target:[{_ref:'property',_property:'smartObject'},...ref(specific)],_options:{dialogOptions:'silent'}}]);
        if(row.layerID!==id||groups[i].id!==id||row.layerKind!==5||typeof groups[i].xmp!=='string'||
            meta.XMPMetadataAsUTF8!==groups[i].xmp||embedded.smartObject?.placed?._value!=='vectorData'||
            embedded.smartObject.linked!==false)throw Error('分组矢量内容或文字源读回不一致');
      }
      if(!sameTarget(await capture(),target))throw Error('核对期间分组选区已改变');
      snapshot=null;return native.result;
    }
    const row=await descriptor(target,true);
    if(row.layerKind!==5||row.XMPMetadataAsUTF8!==expected.xmp){const e=Error('文字对象源读回不一致');e.resultUnknown=true;throw e;}
    if(prepared.text_update){
      try{
        const original=request.target;
        const [text,meta]=await batch(descriptorCommands(original));
        if(native.result.text_layer_id!==original.active_layer_id||target.active_layer_id===original.active_layer_id||
           text.layerKind!==3||text.layerID!==original.active_layer_id||text.textKey?.textKey!==prepared.text_update.text.textKey||
           (meta.XMPMetadataAsUTF8||'')!==prepared.text_update.xmp||!sameTarget(await capture(),target))
          throw Error('文字和表格图层读回不一致');
      }catch(error){error.resultUnknown=true;throw error;}
    }
    snapshot=null;
    if(prepared.kind==='new-text' && native.result?.verified===true){
      // Remember the first written character, even when the draft has mixed runs.
      const model=prepared.source,resolution=model.canvas.resolution;
      const style=styleSignature(model.layer.text.textStyleRange[0].textStyle);
      const size=Number((pixels(style.size,resolution)*72/resolution).toFixed(6)),font=style.fontPostScriptName;
      if(typeof font==='string' && Number.isFinite(size) && size>=.01 && size<=1296){
        const family=installedFace(font)?.fontName || fontCatalog?.find(row=>row[2]===font)?.[0];
        return {...native.result,new_text_style:{font,size,...(family?{family}:{})}};
      }
    }
    return native.result;
  }
  async function replace(request) {
    const saved=snapshot,params=request.text;
    if(!saved||params?.revision!==saved.revision||!sameTarget(saved.target,request.target)||Date.now()-saved.time>(Object.prototype.hasOwnProperty.call(params || {},'value')?1800000:60000))throw Error('文本预览已过期，请重新读取');
    const wanted=plan(saved.row.textKey,params);
    const tagging=Object.prototype.hasOwnProperty.call(params,'list_xmp');
    if(tagging&&(typeof params.list_xmp!=='string'||params.list_xmp.length>131072||params.list_xmp.includes('\0')))throw Error('列表标记数据无效');
    const proof=request.command==='text.proof',scale=request.proof_scale??1,isolated=proof&&request.proof_isolated===true;
    if(proof&&!canProof(ps.app.activeDocument))throw Error('当前文档或宿主未验证草稿预览');
    if(!Number.isInteger(scale)||scale<1||scale>8||scale!==1&&(!proof||!Number.isSafeInteger(request.proof_history)))
      throw Error('高清草稿预览缺少有效原尺寸草稿');
    const styles=plannedStyles(params);
    if(!proof && request.proof_history===undefined && wanted.value.textKey===saved.row.textKey.textKey&&!styles.length&&!params.kerning&&!params.box_size&&!params.list_layout&&(!tagging||params.list_xmp===(saved.row.XMPMetadataAsUTF8||''))){
      if(!same(await descriptor(request.target),saved.row))throw Error('文字内容或样式已改变，请重新读取');
      return {verified:true,count:0};
    }
    if(proof || request.proof_history!==undefined){
      if((await ps.core.getActiveTool())?.isModal!==false)throw Error('请先完成当前 Photoshop 工具编辑');
    }else await finishEditing(request,saved);
    let uncertain=false;
    try {return await ps.core.executeAsModal(async context=>{
      if(context.isCancelled||Date.now()>request.expires_at_ms)throw Error('文本操作已取消');
      const doc=ps.app.activeDocument;
      const stamp=proof || request.proof_history!==undefined?await proofStamp(doc,isolated):null;
      if(request.proof_history!==undefined && request.proof_history!==stamp.history)throw Error('画布自预览后已改变，请重新预览');
      const before=await descriptor(request.target);
      if(!same(before,saved.row))throw Error('文字内容或样式已改变，请重新读取');
      const history=await context.hostControl.suspendHistory({documentID:request.target.document_id,name:'处理文字'});
      let ending=false;
      try {
        if(context.isCancelled||Date.now()>request.expires_at_ms)throw Error('文本操作已取消');
        // PS24.0 rejects a document-qualified textLayer identifier. The modal
        // fresh capture above binds the active text reference to this exact ID.
        if(params.list_layout){if(!tagging)throw Error('列表排版缺少持久标记');await formatList(before.textKey,wanted.value,params.list_layout,request.target,context);}
        if(context.isCancelled||Date.now()>request.expires_at_ms||params.list_layout&&!sameTarget(await capture(),request.target))throw Error('文本操作已取消或目标已改变');
        const writes=[textWriteCommand(before.textKey)(wanted.value)];
        if(tagging&&params.list_xmp!==(before.XMPMetadataAsUTF8||''))writes.push({_obj:'set',_target:[{_ref:'property',_property:'XMPMetadataAsUTF8'},...ref(request.target)],to:{_obj:'layer',XMPMetadataAsUTF8:params.list_xmp},_options:{dialogOptions:'silent'}});
        if(!proof)context.reportProgress?.({commandName:'写入文字和样式'});
        const rows=await batch([...writes,...descriptorCommands(request.target)]);
        if(!proof)context.reportProgress?.({commandName:'核对文字和样式'});
        const after=await checkedDescriptor(request.target,rows[writes.length],rows[writes.length+1]);
        if(after.textKey.textKey!==wanted.value.textKey||!stylesMatch(after.textKey,wanted.value,undefined,styles.some(style=>style.fontPostScriptName)?undefined:before.textKey,wanted.origins,params.list_layout)||!same(layout(after.textKey),layout({...before.textKey,...wanted.value})))throw Error('文本或样式读回不一致');
        if((after.XMPMetadataAsUTF8||'')!==(tagging?params.list_xmp:(before.XMPMetadataAsUTF8||'')))throw Error('列表标记读回不一致');
        if(proof){
          if(context.isCancelled || !sameTarget(await capture(),request.target))throw Error('草稿预览目标已改变');
          const [width,height,resolution]=stamp.size;
          if(scale>1){
            if(![width,height].every(v=>v*scale<=8192)||width*height*scale*scale>16777216)
              throw Error('高清草稿超出像素上限');
            await doc.resizeImage(width*scale,height*scale,resolution*scale,ps.constants.ResampleMethod.BICUBIC);
            if(doc.width!==width*scale||doc.height!==height*scale||Math.abs(doc.resolution-resolution*scale)>.001||
                context.isCancelled||!sameTarget(await capture(),request.target))throw Error('高清草稿尺寸或目标未确认');
            if((await descriptor(request.target)).textKey.textKey!==after.textKey.textKey)throw Error('高清草稿文字改变');
          }
          const hidden=[];
          if(isolated){
            const tree=stamp.visibility;
            let active=request.target.active_layer_id;
            while(active){
              const row=tree.find(([id])=>id===active);
              if(!row)throw Error('无法定位草稿背景图层');
              hidden.push(...tree.filter(([id,parent,visible])=>parent===row[1]&&id!==active&&visible).map(([id])=>id));
              active=row[1];
            }
          }
          const visibility=(action,ids)=>batch(ids.map(id=>({_obj:action,_target:[{_ref:'layer',_id:id}],_options:{dialogOptions:'silent'}})));
          try {
            if(hidden.length){
              await visibility('hide',hidden);
              const remaining=proofVisibility(doc.layers);
              if(remaining.some(([id,,visible])=>visible&&hidden.includes(id)))throw Error('无法隐藏草稿背景图层');
            }
            await options.saveProof(request,doc);
          }finally{
            if(hidden.length)await visibility('show',hidden);
          }
          ending=true;
          await context.hostControl.resumeHistory(history,false);
          if(!sameTarget(await capture(),request.target)||!same(await descriptor(request.target),before)||!same(await proofStamp(doc,isolated),stamp))throw Error('草稿预览后的原文档状态待核对');
          return {verified:true,restored:true,frame_id:request.id,document_id:doc.id,layer_id:request.target.active_layer_id,
            history:stamp.history,width:width*scale,height:height*scale,scale,...(isolated?{isolated:true}:{})};
        }
        if(context.isCancelled)throw Error('文本操作已取消');
        ending=true;
        await context.hostControl.resumeHistory(history,true);snapshot=null;
        return {verified:true,count:wanted.count};
      } catch(error) {
        try {
          if(ending)throw error;
          await context.hostControl.resumeHistory(history,false);
          if(!same(await descriptor(request.target),before)||proof&&!same(await proofStamp(doc,isolated),stamp))throw Error('Text restore mismatch');
        } catch(_) {uncertain=true;}
        throw error;
      }
    },{commandName:'处理文字',timeOut:0,interactive:proof});}
    catch(error){if(uncertain){const unknown=Error('文字恢复结果待核对');unknown.resultUnknown=true;throw unknown;}throw error;}
  }
  async function split(request,measurement=null) {
    const saved=measurement?.saved||snapshot,params=request.text,ends=params?.breaks;let raw=saved?.row.textKey;
    if(!saved||params?.revision!==saved.revision||!sameTarget(saved.target,request.target)||Date.now()-saved.time>(Object.prototype.hasOwnProperty.call(params || {},'value')?1800000:60000))throw Error('文本预览已过期，请重新读取');
    if(raw.kerningRange?.length)throw Error('含有手动字偶的文字暂不支持拆分');
    const prepared=measurement?measurement.wanted:params&&Object.prototype.hasOwnProperty.call(params,'value')?plan(raw,params).value:null;
    if(prepared)raw={...raw,...prepared};
    if(prepared&&!['original','lines'].includes(params.layout))throw Error('文字拆分布局无效');
    const flow=prepared&&params.layout==='lines';
    if(flow&&raw.orientation&&raw.orientation._value!=='horizontal')throw Error('逐行排列暂不支持竖排文字，请选择保留位置');
    if(!Array.isArray(ends)||ends.length<2||ends.length>64||ends[ends.length-1]!==raw.textKey.length||ends.some((end,index)=>!Number.isInteger(end)||end<1||end>raw.textKey.length||(index>0&&end<=ends[index-1])||(end<raw.textKey.length&&raw.textKey[end-1]!=='\r')))throw Error('分组必须按预览行顺序完整覆盖文字，最多64组');
    let from=0;const groups=[];
    for(const end of ends) {
      const to=raw.textKey[end-1]==='\r'?end-1:end,text=raw.textKey.slice(from,to);
      if(/\S/.test(text))groups.push({from,to,text});from=end;
    }
    if(groups.length<2)throw Error('拆分需要至少两组非空文字');
    const shape=raw.textShape?.[0],matrix=raw.transform||{xx:1,xy:0,yx:0,yy:1};
    // shortcut: path/warp/effect text is rejected until its glyph geometry can be verified.
    if(raw.textShape?.length!==1||!['paint','box'].includes(shape?.char?._value)||raw.warp?.warpStyle?._value!=='warpNone'||
        (shape.columnCount??1)!==1||(shape.rowCount??1)!==1||shape.char._value==='box'&&raw.orientation?._value!=='horizontal'||
        shape.transform&&(['xx','yy'].some(key=>shape.transform[key]!==1)||['xy','yx'].some(key=>shape.transform[key]!==0))||
        ['xx','xy','yx','yy'].some(key=>!Number.isFinite(matrix[key]))||Math.abs(matrix.xx*matrix.yy-matrix.xy*matrix.yx)<.000001)throw Error('此文字的路径或变形暂不能安全拆分');
    if(!measurement)await finishEditing(request,saved);
    let uncertain=false;
    const perform=async context=>{
      if(context.isCancelled||!measurement&&Date.now()>request.expires_at_ms)throw Error('文本操作已取消');
      const before=await descriptor(request.target);
      if(!same(before,saved.row))throw Error('文字内容或样式已改变，请重新读取');
      const [flags]=await batch([{_obj:'multiGet',_target:{_ref:ref(request.target)},extendedReference:[['visible','group','layerEffects','opacity']],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}}]);
      if(typeof flags.visible!=='boolean'||typeof flags.group!=='boolean'||flags.group===true||flags.layerEffects&&Object.keys(flags.layerEffects).some(key=>!['_obj','scale'].includes(key)))throw Error('带剪贴或图层效果的文字暂不能安全拆分');
      const doc=ps.app.activeDocument,width=doc.width,height=doc.height,resolution=doc.resolution,selected=doc.activeLayers;
      const opacity=selected?.length===1&&selected[0].id===request.target.active_layer_id?selected[0].opacity:NaN;
      if(!Number.isFinite(opacity)||opacity<0||opacity>100||flags.opacity===undefined)throw Error('无法核对原文字透明度，未执行拆分');
      if(doc.id!==request.target.document_id||!Number.isFinite(width)||!Number.isFinite(height)||width<=0||height<=0)throw Error('无法读取文字画布尺寸');
      const tree=await readTree(doc),original=request.target.active_layer_id,index=tree.order.indexOf(original),parent=tree.rows.find(row=>row.layerID===original)?.parentLayerID;
      if(index<0||!Number.isInteger(parent))throw Error('文字位置已改变，请重新读取');
      const measuredGroups=[];
      const history=measurement?null:await context.hostControl.suspendHistory({documentID:doc.id,name:'拆分文字图层'}),created=[],positions=[];
      const property=target=>({_obj:'multiGet',_target:{_ref:ref(target)},extendedReference:[['layerID','textKey','parentLayerID']],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}});
      const opacityTo=(id,value)=>({_obj:'set',_target:[{_ref:'layer',_id:id}],to:{_obj:'layer',opacity:{_unit:'percentUnit',_value:value}},_options:{dialogOptions:'silent'}});
      const visibility=target=>({_obj:'multiGet',_target:{_ref:ref(target)},extendedReference:[['layerID','visible','opacity']],options:{failOnMissingProperty:false,failOnMissingElement:false},_options:{dialogOptions:'silent'}});
      let phase='完整文字';
      function ink(value) {
        const box=value?.boundingBox,keys=['left','top','right','bottom'];
        const values=keys.map(key=>pixels(box?.[key],resolution));
        if(values.some(value=>!Number.isFinite(value))||values[2]<=values[0]||values[3]<=values[1])throw Error('无法读取独立文字字形（'+phase+'；单位='+keys.map(key=>box?.[key]?._unit||'缺失').join('/')+'；DPI='+doc.resolution+'）');
        return values;
      }
      let prepareWrite=textWriteCommand(raw);
      const write=value=>batch([prepareWrite(value)]);
      let preparedOriginal=before;
      try {
        if(prepared&&(measurement||prepared.textKey!==before.textKey.textKey||plannedStyles(params).length)) {
          await write(prepared);
          preparedOriginal=await descriptor(request.target);
          if(preparedOriginal.textKey.textKey!==prepared.textKey||!stylesMatch(preparedOriginal.textKey,prepared,resolution)||!same(layout(preparedOriginal.textKey),layout(before.textKey)))throw Error('拆分前的文字或样式读回不一致');
          raw=preparedOriginal.textKey;prepareWrite=textWriteCommand(raw);
        }
        for(const group of groups) {
          if(context.isCancelled)throw Error('文本操作已取消');
          phase='复制分组 '+(created.length+1);
          await batch([{_obj:'duplicate',_target:ref(request.target),_options:{dialogOptions:'silent'}}]);
          const target=await capture();
          if(target.document_id!==doc.id||target.layer_ids.length!==1||tree.order.includes(target.active_layer_id)||created.includes(target.active_layer_id))throw Error('新文字图层身份未确认');
          created.push(target.active_layer_id);
          // Keep text layout active without painting the measurement copy.
          if(!flags.visible)await batch([{_obj:'show',_target:[{_ref:'layer',_id:target.active_layer_id}],_options:{dialogOptions:'silent'}}]);
          await batch([opacityTo(target.active_layer_id,0)]);
          const [fullRow]=await batch([property(target)]);
          if(fullRow.layerID!==target.active_layer_id||fullRow.parentLayerID!==parent||fullRow.textKey?.textKey!==raw.textKey||!stylesMatch(fullRow.textKey,raw,resolution))throw Error('新文字副本读取不一致');
          phase='完整文字';const sourceBox=ink(fullRow.textKey);
          let originalTop=null;
          if((shape.char._value==='box'||flow)&&group.from) {
            const originalBox=sourceBox,distance=2*(originalBox[3]-originalBox[1])+100;
            if(!Number.isFinite(resolution)||resolution<=0)throw Error('无法核对文字分辨率');
            const prefix=raw.textKey.slice(0,group.to),origins=Array.from({length:prefix.length+1},(_,i)=>Math.min(i,group.to-1)),probe=mappedText(raw,prefix,origins);
            // Preserve the real prefix's wrapping; move only its ink below the target to read that target's top.
            probe.textStyleRange=probe.textStyleRange.flatMap(range=>{
              if(range.from>=group.from)return [range];
              const shifted=clone(range),style=shifted.textStyle,baseline=style.baselineShift;
              const offset=baseline===undefined||baseline===0?0:pixels(baseline,resolution);
              if(!Number.isFinite(offset))throw Error('无法核对文字基线（单位='+String(baseline?._unit||'缺失')+'；DPI='+resolution+'）');
              shifted.to=Math.min(range.to,group.from);style.baselineShift={_unit:'pixelsUnit',_value:offset-distance};delete style.impliedBaselineShift;
              return range.to>group.from?[shifted,{...range,from:group.from}]:[shifted];
            });
            const outgoing=clone(probe);
            for(const range of outgoing.textStyleRange)if(range.from<group.from)range.textStyle.baselineShift={_unit:'pointsUnit',_value:range.textStyle.baselineShift._value*72/resolution};
            await write(outgoing);
            const [measured]=await batch([property(target)]);
            if(measured.textKey.textKey!==prefix||!stylesMatch(measured.textKey,probe,resolution))throw Error('文字基线测量读回不一致');
            phase='分组定位';originalTop=ink(measured.textKey)[1];
            if(originalTop<originalBox[1]-.05||originalTop>originalBox[3]+.05)throw Error('溢出文本框的文字暂不能安全拆分');
          }
          let expected=null;
          if(!flow) {
            const masked=raw.textKey.slice(0,group.from).replace(/[^\r]/g,' ')+group.text;
            const maskedOrigins=Array.from({length:masked.length+1},(_,index)=>Math.min(index,group.to-1));
            await write(mappedText(raw,masked,maskedOrigins));
            const [maskRow]=await batch([property(target)]);phase='位置参照';expected=ink(maskRow.textKey);
          }
          const origins=Array.from({length:group.text.length+1},(_,index)=>Math.min(group.from+index,group.to-1)),value=mappedText(raw,group.text,origins);
          await write(value);
          const [isolated]=await batch([property(target)]);phase='独立分组';const box=ink(isolated.textKey);
          if(isolated.parentLayerID!==parent)throw Error('拆分后的父组改变，已取消');
          if(!stylesMatch(isolated.textKey,value,resolution))throw Error('拆分后的文字样式改变，已取消');
          if(!flow&&(Math.abs((expected[2]-expected[0])-(box[2]-box[0]))>.05||Math.abs((expected[3]-expected[1])-(box[3]-box[1]))>.05))throw Error('保留位置的排版校验未通过，请改用逐行排列（'+expected.map((v,i)=>Math.round((v-box[i])*1000)/1000).join(',')+'）');
          if(!flow&&shape.char._value==='box'&&(originalTop??expected[1])+box[3]-box[1]>sourceBox[3]+.05)throw Error('溢出文本框的文字暂不能安全拆分');
          const localX=flow?0:expected[0]-box[0],localY=(originalTop??(flow?box[1]:expected[1]))-box[1],dx=matrix.xx*localX+matrix.yx*localY,dy=matrix.xy*localX+matrix.yy*localY;
          const click=clone(raw.textClickPoint);
          if(click?.horizontal?._unit!=='percentUnit'||click?.vertical?._unit!=='percentUnit'||!Number.isFinite(click.horizontal._value)||!Number.isFinite(click.vertical._value))throw Error('无法核对文字锚点');
          click.horizontal._value+=dx/width*100;click.vertical._value+=dy/height*100;
          await write({...value,textClickPoint:click});
          const [placed]=await batch([property(target)]),actualClick=placed.textKey.textClickPoint;
          if(placed.layerID!==target.active_layer_id||placed.parentLayerID!==parent||placed.textKey.textKey!==group.text||!stylesMatch(placed.textKey,value,resolution)||!Number.isFinite(actualClick?.horizontal?._value)||!Number.isFinite(actualClick?.vertical?._value)||
              !same(placed.textKey.antiAlias,raw.antiAlias)||!same(placed.textKey.textGridding,raw.textGridding)||!same(placed.textKey.orientation,raw.orientation)||!same(placed.textKey.transform,raw.transform)||Math.abs((actualClick?.horizontal?._value-click.horizontal._value)*width/100)>.05||Math.abs((actualClick?.vertical?._value-click.vertical._value)*height/100)>.05)throw Error('拆分位置或样式读回不一致');
          if(measurement)measuredGroups.push({from:group.from,to:group.to,text:placed.textKey});
          positions.push({layer_id:target.active_layer_id,dx,dy});
          context.reportProgress?.({value:positions.length/groups.length,commandName:'已定位 '+positions.length+'/'+groups.length+' 组文字'});
        }
        if(measurement)return measuredGroups;
        await batch([{_obj:'select',_target:[{_ref:'layer',_id:original}],makeVisible:false,_options:{dialogOptions:'silent'}}]);
        if(!same(await descriptor(request.target),preparedOriginal))throw Error('原文字已改变，已取消拆分');
        phase='替换原文字层';
        // Photoshop can reject opacity changes on hidden layers. Leave the source untouched for undo.
        await batch([...created.map(id=>opacityTo(id,opacity)),
          ...(!flags.visible?created.map(id=>({_obj:'hide',_target:[{_ref:'layer',_id:id}],_options:{dialogOptions:'silent'}})):[]),
          {_obj:'delete',_target:ref(request.target),_options:{dialogOptions:'silent'}},
          {_obj:'select',_target:[{_ref:'layer',_id:created[0]}],makeVisible:false,_options:{dialogOptions:'silent'}}]);
        const after=await readTree(doc),wanted=tree.order.slice();wanted.splice(index,1,...created);
        if(after.order.join(',')!==wanted.join(',')||created.some(id=>after.rows.find(row=>row.layerID===id)?.parentLayerID!==parent))throw Error('拆分图层顺序读回不一致');
        const visible=await batch(created.map(id=>visibility({...request.target,active_layer_id:id})));
        if(visible.some((row,i)=>row.layerID!==created[i]||row.visible!==flags.visible||!same(row.opacity,flags.opacity)))throw Error('拆分文字透明度或可见性读回不一致');
        await context.hostControl.resumeHistory(history,true);snapshot=null;
        return {verified:true,count:created.length,layer_ids:created,positions};
      } catch(error) {
        if(measurement)throw error; // The caller closes and verifies its owned measurement document.
        try {
          await context.hostControl.resumeHistory(history,false);
          await batch([{_obj:'select',_target:[{_ref:'layer',_id:original}],makeVisible:false,_options:{dialogOptions:'silent'}}]);
          const [restored]=await batch([visibility(request.target)]);
          if(restored.visible!==flags.visible||!same(restored.opacity,flags.opacity)||!same(await descriptor(request.target),before)||(await readTree(doc)).order.join(',')!==tree.order.join(','))throw Error('Text split restore mismatch');
        } catch(_) {uncertain=true;}
        throw Error(phase+'：'+String(error.message||error));
      }
    };
    try{return measurement?await perform(measurement.context):await ps.core.executeAsModal(perform,{commandName:'拆分文字图层',timeOut:0});}
    catch(error){if(uncertain){const unknown=Error('文字拆分恢复结果待核对');unknown.resultUnknown=true;throw unknown;}throw error;}
  }
  // A reference contains the original text. It must never be painted as a background under the draft.
  async function canvas(request,writePixels){
    const saved=snapshot, expected=request.text_canvas;
    if(!saved || expected.revision!==saved.revision || !Number.isSafeInteger(expected.history) ||
       !sameTarget(saved.target,request.target))return {stale:true};
    const current=async()=>sameTarget(await capture(),saved.target) && await historyID()===expected.history;
    if(!await current())return {stale:true};
    const doc=ps.app.activeDocument,w=doc.width,h=doc.height;
    if(![w,h].every(n=>Number.isSafeInteger(n)&&n>0))throw Error('画布尺寸无效');
    const frame={frame_id:request.id,document_id:doc.id,layer_id:saved.target.active_layer_id,
      source_width:w,source_height:h,history:expected.history};
    if(typeof ps.imaging?.getPixels!=='function'){
      if(!canProof(doc))return {unavailable:true};
      return ps.core.executeAsModal(async()=>{
        if(!await current())return {stale:true};
        const before=await proofStamp(doc);
        await options.saveProof(request,doc);
        if(!await current() || !same(before,await proofStamp(doc)))return {stale:true};
        return {...frame,width:w,height:h,encoding:'png',restored:true};
      },{commandName:'读取原画布',timeOut:0});
    }
    const scale=Math.min(1,1024/Math.max(w,h));
    const width=Math.max(1,Math.round(w*scale)),height=Math.max(1,Math.round(h*scale));
    const image=await ps.imaging.getPixels({documentID:doc.id,historyStateID:expected.history,
      sourceBounds:{left:0,top:0,right:w,bottom:h},targetSize:{width,height},
      componentSize:8,colorSpace:'RGB',colorProfile:'sRGB IEC61966-2.1',applyAlpha:false});
    try{
      const data=image.imageData,b=image.sourceBounds,level=image.level??0;
      if(!Number.isInteger(level)||level<0||level>30||!data||data.componentSize!==8||
         ![3,4].includes(data.components)||![data.width,data.height].every(n=>Number.isSafeInteger(n)&&n>=0&&n<=1024))
        throw Error('原画布像素格式无效');
      const rgba=new Uint8Array(width*height*4);
      if(data.width && data.height){
        const raw=await data.getData({chunky:true}),step=2**level;
        if(raw.length!==data.width*data.height*data.components || !b || ![b.left,b.top,b.right,b.bottom].every(Number.isFinite) ||
           b.left<0||b.top<0||b.right<=b.left||b.bottom<=b.top||b.right>Math.ceil(w/step)||b.bottom>Math.ceil(h/step))
          throw Error('原画布像素边界无效');
        const left=Math.min(width-1,Math.round(b.left*step*width/w)),top=Math.min(height-1,Math.round(b.top*step*height/h));
        const right=Math.max(left+1,Math.min(width,Math.round(b.right*step*width/w)));
        const bottom=Math.max(top+1,Math.min(height,Math.round(b.bottom*step*height/h)));
        for(let y=top;y<bottom;++y)for(let x=left;x<right;++x){
          const i=(Math.floor((y-top)*data.height/(bottom-top))*data.width+Math.floor((x-left)*data.width/(right-left)))*data.components;
          const j=(y*width+x)*4;
          rgba[j]=raw[i];rgba[j+1]=raw[i+1];rgba[j+2]=raw[i+2];rgba[j+3]=data.components===4?raw[i+3]:255;
        }
      }
      if(!await current())return {stale:true};
      await writePixels(rgba);
      return {...frame,width,height,encoding:'rgba'};
    }finally{image.imageData?.dispose();}
  }
  return {read,canvas,replace,split,prepareObject,finishObject,menuSource,fonts:availableFonts};
}

function createLayerView(ps,session,capture) {
  const isolations=new Map();
  const property=name=>({_obj:'get',_target:[{_ref:'property',_property:name},{_ref:'document',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'silent'}});
  const number=v=>typeof v==='number'?v:v?._value;
  async function batch(commands,options={}) {
    const result=await ps.action.batchPlay(commands,options);
    if(!Array.isArray(result)||result.length!==commands.length)throw Error('PS聚焦视图返回的命令数不匹配');
    for(let i=0;i<result.length;i++)if(!result[i]||result[i]._obj==='error'){
      const r=result[i],cmd=commands[i];
      throw Error(`Photoshop ${cmd._obj}[${i+1}] ${cmd._target?.[0]?._value || cmd._target?.[0]?._property || ''} (${r?.result ?? '?'}) ${r?.message || '未返回结果'}`);
    }
    return result;
  }
  async function menus() {
    const [result]=await batch([{_obj:'get',_target:[{_ref:'property',_property:'menuBarInfo'},{_ref:'application',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'silent'}}]);
    const found=[];
    function visit(value) {
      if(!value||typeof value!=='object')return;
      if(Number.isInteger(value.command)&&typeof value.checked==='boolean') {
        const name=String(value.name||value.title||'').replace(/&/g,'');
        if(/^(Layer Edges|图层边缘|Extras|显示额外内容|额外内容)$/i.test(name))found.push({...value,name});
      }
      for(const item of Object.values(value))if(item&&typeof item==='object')visit(item);
    }
    visit(result);
    const edge=found.filter(r=>/^(Layer Edges|图层边缘)$/i.test(r.name)),extras=found.filter(r=>/^(Extras|显示额外内容|额外内容)$/i.test(r.name));
    if(edge.length!==1||extras.length!==1)throw Error('无法核验PS原生图层边缘／额外内容状态');
    const ids=[edge[0].command,extras[0].command];
    // menuBarInfo caches checked flags; uiInfo reads the current native state.
    const states=await batch(ids.map(commandID=>({_obj:'uiInfo',_target:{_ref:'application',_enum:'ordinal',_value:'targetEnum'},command:'getCommandEnabled',commandID})));
    const live=states.map((r,i)=>{if(r.result?.commandID!==ids[i]||typeof r.result?.checked!=='boolean')throw Error('PS原生边缘实时状态不可用');return {command:ids[i],checked:r.result.checked};});
    return {edge:live[0],extras:live[1]};
  }
  async function view() {
    const [z,c]=await batch(['zoom','center'].map(property)),zoom=number(z.zoom),x=number(c.center?.horizontal),y=number(c.center?.vertical);
    if(!Number.isFinite(zoom)||zoom<=0||!Number.isFinite(x)||!Number.isFinite(y))throw Error('无法核验PS视图位置');
    return {zoom,x,y};
  }
  const zoomCommand=zoom=>({_obj:'set',_target:property('zoom')._target,to:{_obj:'zoom',zoom},_options:{dialogOptions:'silent'}});
  async function inspect() {return {menus:await menus(),view:await view()};}
  async function gradient(expected) {
    async function guard() {
      if(expected?.session!==session || expected.layer_ids?.length!==1)
        throw Error('渐变画布会话或图层选择已改变');
      const actual=await capture();
      if(actual.document_id!==expected.document_id || actual.active_layer_id!==expected.active_layer_id ||
          actual.layer_ids.length!==1 || actual.layer_ids[0]!==expected.layer_ids[0])
        throw Error('渐变画布目标已改变');
    }
    await guard();
    const doc=ps.app.activeDocument,layer=doc.activeLayers[0];
    const [transform,info]=await batch(['viewTransform','viewInfo'].map(property));
    const rect=value=>['left','top','right','bottom'].map(k=>number(value?.[k]));
    const matrix=Array.isArray(transform.viewTransform)?transform.viewTransform.map(number):[];
    const viewport=rect(info.viewInfo?.activeView?.globalBounds);
    const bounds=rect(layer.boundsNoEffects),dimensions=[doc.width,doc.height];
    if(matrix.length!==6 || ![...matrix,...viewport,...dimensions].every(Number.isFinite))
      throw Error('Photoshop 画布变换或视口不可用');
    const tool=ps.app.currentTool.id;
    await guard();
    return {matrix,viewport,document:dimensions,layer:bounds.every(Number.isFinite)?bounds:null,tool};
  }
  async function visibility(changes) {
    if(!changes.length)return;
    await batch(changes.map(({layer,show})=>({_obj:show?'show':'hide',_target:[{_ref:'layer',_id:layer.id}],_options:{dialogOptions:'silent'}})),{immediateRedraw:true});
    if(changes.some(({layer,show})=>layer.visible!==show))throw Error('图层可见性读回不一致');
  }
  async function frame(request,io) {
    const exitID=request.exit_isolation;
    const solo=request.frame_solo===true || !!exitID;
    if(solo && !exitID && !io)throw Error('临时独显需要按键释放通道');
    let finishPreview=null,rollback=null,restoreVisibility=null;
    const prepared=await ps.core.executeAsModal(async context=>{
      const expected=request.target;
      async function documentGuard() {
        const target=await capture();
        if(expected?.session!==session||target.session!==session||target.document_id!==expected.document_id)throw Error('聚焦文档已改变，未操作其他文档');
        return target;
      }
      async function guard() {
        if(context.isCancelled||Date.now()>request.expires_at_ms)throw Error('聚焦已取消或过期');
        const target=await documentGuard();
        if(target.active_layer_id!==expected.active_layer_id||target.layer_ids.join(',')!==expected.layer_ids?.join(','))throw Error('聚焦目标已改变，本次未执行');
      }
      let seq=0,lease=Date.now()+4000,phase=io?'preview':'commit';
      async function input() {
        if(!io)return;
        const packet=await io.read(),now=Date.now();
        if(packet){
          if(packet.id!==request.id||packet.session!==request.session||packet.token!==request.token||!Number.isSafeInteger(packet.seq)||packet.seq<seq||!Number.isFinite(packet.lease_until_ms)||packet.lease_until_ms>now+5000||!['preview','commit','cancel'].includes(packet.phase))throw Error('Invalid F gesture mailbox');
          seq=packet.seq;lease=packet.lease_until_ms;phase=packet.phase;
        }
        if(context.isCancelled||now>lease)phase='cancel';
      }
      await guard();await input();
      if(phase==='cancel')return {verified:true,cancelled:true,view_restored:true};
      const doc=ps.app.activeDocument,layers=Array.from(doc.activeLayers);
      if(!layers.length||layers.length>128||layers.map(l=>l.id).sort((a,b)=>a-b).join(',')!==expected.layer_ids.join(','))throw Error('聚焦最多支持128个选中图层');
      if(solo){
        const selected=new Set(expected.layer_ids),ancestors=new Set(),changes=[];
        // A tap toggles editable isolation. Only a hold opens a temporary preview.
        const until=Date.now()+250;
        while(phase==='preview' && Date.now()<until){
          await new Promise(resolve=>setTimeout(resolve,20));await input();
        }
        if(phase==='cancel')return {verified:true,cancelled:true,view_restored:true};
        const toggle=phase==='commit',record=toggle && isolations.get(doc.id),saved=record?.visibility;
        if(exitID && record?.id!==exitID)throw Error('图层隔离已结束或已切换文档');
        for(const layer of layers){
          for(let parent=layer.parent;parent && parent!==doc && parent.typename!=='Document';parent=parent.parent)
            ancestors.add(parent.id);
        }
        function collect(siblings,inSelectedGroup){
          for(const layer of siblings){
            if(saved){
              if(saved.has(layer.id) && layer.visible!==saved.get(layer.id))
                changes.push({layer,visible:layer.visible,show:saved.get(layer.id)});
              if(layer.layers?.length)collect(layer.layers,false);
              continue;
            }
            const chosen=selected.has(layer.id),ancestor=ancestors.has(layer.id);
            if(!chosen && !ancestor && inSelectedGroup)continue;
            const visible=layer.visible,show=chosen || ancestor;
            if(typeof visible!=='boolean')throw Error('图层可见性无法确认');
            if(visible!==show)changes.push({layer,visible,show});
            if(ancestor)collect(layer.layers,inSelectedGroup || chosen);
          }
        }
        collect(doc.layers,false);
        await guard();await input();
        if(phase==='cancel')return {verified:true,cancelled:true,view_restored:true};
        const previous=!toggle && changes.length?doc.activeHistoryState:null;
        const history=changes.length?await context.hostControl.suspendHistory({documentID:doc.id,name:toggle?(saved?'退出图层隔离':'进入图层隔离'):'临时独显所选图层'}):null;
        if(changes.length && history==null)throw Error('无法建立图层可见性恢复点');
        let committed=false;
        try{
          await input();
          if(phase==='cancel')return {verified:true,cancelled:true,view_restored:true};
          await visibility(changes);
          if(toggle){
            committed=true;
            return {verified:true,isolated:!saved,visibility_changes:changes.length};
          }
          await focus();
          committed=true;
        }finally{
          if(history!==null)try{
            await context.hostControl.resumeHistory(history,committed);
            await documentGuard();
            if(changes.some(({layer,visible,show})=>layer.visible!==(committed?show:visible)))throw Error('图层可见性恢复未确认');
          }catch(error){error.resultUnknown=true;throw error;}
          if(committed && toggle){
            if(saved)isolations.delete(doc.id);
            else isolations.set(doc.id,{id:request.id,visibility:new Map(changes.map(({layer,visible})=>[layer.id,visible]))});
          }else if(committed && history!==null){
            const shown=doc.activeHistoryState.id;
            const originals=new Map(changes.map(({layer,visible})=>[layer.id,visible]));
            restoreVisibility=()=>ps.core.executeAsModal(async()=>{
              const choice=await documentGuard();
              // Rewind only our own history step. Keep edits made while the canvas was interactive.
              if(doc.activeHistoryState.id===shown && previous.id!==shown){
                doc.activeHistoryState=previous;
                if(doc.activeHistoryState.id!==previous.id)throw Error('临时独显历史恢复未确认');
              }
              // Photoshop can exclude visibility and selection from history.
              const restore=[];
              function visit(layers){for(const layer of layers){
                if(originals.has(layer.id) && layer.visible!==originals.get(layer.id))restore.push({layer,show:originals.get(layer.id)});
                if(layer.layers?.length)visit(layer.layers);
              }}
              visit(doc.layers);await visibility(restore);
              const matches=target=>target.active_layer_id===choice.active_layer_id && target.layer_ids.join(',')===choice.layer_ids.join(',');
              if(!matches(await documentGuard())){
                const ids=choice.layer_ids.filter(id=>id!==choice.active_layer_id).concat(choice.active_layer_id);
                await batch(ids.map((id,i)=>({_obj:'select',_target:[{_ref:'layer',_id:id}],makeVisible:false,
                  ...(i?{selectionModifier:{_enum:'selectionModifierType',_value:'addToSelection'}}:{})})));
                if(!matches(await documentGuard()))throw Error('临时独显选择恢复未确认');
              }
            },{commandName:'恢复临时图层显隐',timeOut:0});
          }
        }
        return;
      }
      return focus();

      async function focus(){
        const boxes=[];
        for(const layer of layers) {
          if(typeof layer.visible!=='boolean')throw Error('图层可见性无法确认');
          for(let parent=layer;parent&&parent!==doc;parent=parent.parent)if(parent.visible===false)throw Error('不能显示隐藏的目标图层边界');
          const b=layer.boundsNoEffects,rect=['left','top','right','bottom'].map(k=>number(b?.[k]));
          if(!rect.every(Number.isFinite))throw Error('图层边界无法确认');
          if(rect[2]>rect[0]&&rect[3]>rect[1])boxes.push(rect);
        }
        if(!boxes.length)throw Error('所选图层没有可聚焦的内容边界');
        const bounds=[Math.min(...boxes.map(b=>b[0])),Math.min(...boxes.map(b=>b[1])),Math.max(...boxes.map(b=>b[2])),Math.max(...boxes.map(b=>b[3]))];
        const saved=await inspect();let changed=false;
        async function display(edge,extras) {
          let state=await menus();
          async function toggle(key) {
            await documentGuard();
            if(!await ps.core.performMenuCommand({commandID:state[key].command}))throw Error('PS原生边界显示命令不可用');
            state=await menus();
          }
          // With Extras off, the edge command only turns Extras on, leaving its own flag unchanged.
          if(state.edge.checked!==edge){
            if(!state.extras.checked)await toggle('extras');
            await toggle('edge');
          }
          if(state.extras.checked!==extras)await toggle('extras');
          if(state.edge.checked!==edge||state.extras.checked!==extras)throw Error('原生边界显示恢复未确认');
        }
        async function restoreView() {
          await documentGuard();
          await batch([zoomCommand(saved.view.zoom),{_obj:'set',_target:property('center')._target,to:{_obj:'center',horizontal:{_unit:'distanceUnit',_value:saved.view.x},vertical:{_unit:'distanceUnit',_value:saved.view.y}},_options:{dialogOptions:'silent'}}]);
          const restored=await view();
          if(Math.abs(restored.zoom-saved.view.zoom)>1e-6||Math.abs(restored.x-saved.view.x)>1||Math.abs(restored.y-saved.view.y)>1)throw Error('View restore mismatch');
        }
        try {
          await guard();changed=true;
          await batch([{_obj:'select',_target:[{_ref:'menuItemClass',_enum:'menuItemType',_value:'fitLayersOnScreen'}],_options:{dialogOptions:'silent'}}]);
          const fitted=await view(),zoom=Math.max(.0001,Math.min(4,fitted.zoom));
          if(zoom!==fitted.zoom){await guard();await batch([zoomCommand(zoom)]);}
          await display(true,true);await guard();const after=await inspect();
          if(Math.abs(after.view.zoom-zoom)>1e-6||!after.menus.edge.checked||!after.menus.extras.checked||Math.abs(after.view.x/zoom-fitted.x/fitted.zoom)>1||Math.abs(after.view.y/zoom-fitted.y/fitted.zoom)>1)throw Error('聚焦视图或原生边界读回不一致');
          rollback=()=>ps.core.executeAsModal(async()=>{await restoreView();await display(saved.menus.edge.checked,(await menus()).extras.checked && saved.menus.extras.checked);},{commandName:'恢复聚焦视图',timeOut:0});
          finishPreview=async()=>{
            const shown=Date.now();
            if(io)await io.applied({seq,view:after.view,native_layer_edges:true});
            do {
              await input();
              const current=await documentGuard();
              if(current.active_layer_id!==expected.active_layer_id||current.layer_ids.join(',')!==expected.layer_ids.join(','))phase='cancel';
              if(phase==='cancel'||phase==='commit'&&Date.now()-shown>=500)break;
              await new Promise(resolve=>setTimeout(resolve,40));
            } while(true);
            const finishView=async()=>{
              if(phase==='cancel')await restoreView();
              // F is a temporary highlight, including when upgrading from persistent 319 edges.
              await display(false,(await menus()).extras.checked && saved.menus.extras.checked);
            };
            await ps.core.executeAsModal(finishView,{commandName:'结束临时聚焦',timeOut:0});
            return {verified:true,bounds,zoom_percent:after.view.zoom*100,selection_count:layers.length,native_layer_edges:false,view_restored:phase==='cancel',cancelled:phase==='cancel'};
          };
          return null;
        } catch(error) {
          if(changed)try {await restoreView();await display(saved.menus.edge.checked,(await menus()).extras.checked && saved.menus.extras.checked);}
          catch(_){error.resultUnknown=true;}
          throw error;
        }
      }
    },{commandName:'聚焦所选图层',timeOut:0});
    if(!finishPreview)return prepared;
    // Native layer edges paint after the modal exits; holding F keeps this same request open.
    try{return await finishPreview();}
    catch(error){try{await rollback();}catch(_){error.resultUnknown=true;}throw error;}
    finally{if(restoreVisibility)try{await restoreVisibility();}catch(error){error.resultUnknown=true;throw error;}}
  }
  return {inspect,frame,gradient,isolationID:documentID=>isolations.get(documentID)?.id};
}
