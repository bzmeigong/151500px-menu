const {nativeSelectionContext}=require('./layer-context.js');
const {readLayerEffects}=require('./core.js');

module.exports = function createLayerReadDiagnostics(ps,session,{stability,capture,selectionContext,
  readSelectionContext,nativePlan,inheritedLabels}) {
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
  return {feedbackReadComparison,styleReadComparison,labelInheritanceComparison,nativeReadComparison};
};
