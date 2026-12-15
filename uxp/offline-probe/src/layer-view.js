function createLayerView(ps,session,capture,captureGradient=capture,interactiveNavigation=false) {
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
  async function view(withTransform=false,fit=false,immediate=false) {
    const props=withTransform?['zoom','center','viewTransform']:['zoom','center'];
    const commands=props.map(property);
    if(fit)commands.unshift({_obj:'select',_target:[{_ref:'menuItemClass',_enum:'menuItemType',_value:'fitLayersOnScreen'}],_options:{dialogOptions:'silent'}});
    const [z,c,t]=(await batch(commands,immediate?{synchronousExecution:true,...(fit && interactiveNavigation?{immediateRedraw:true}:{})}:{})).slice(fit?1:0),zoom=number(z.zoom),x=number(c.center?.horizontal),y=number(c.center?.vertical);
    if(!Number.isFinite(zoom)||zoom<=0||!Number.isFinite(x)||!Number.isFinite(y))throw Error('无法核验PS视图位置');
    return withTransform?{zoom,x,y,matrix:t.viewTransform?.map(number)}:{zoom,x,y};
  }
  function gradientFitZoom(doc,{zoom,matrix}) {
    // A rotated PS view can round the two projected document dimensions
    // independently. Its inverse transform then has unequal row lengths.
    const w=doc.width,h=doc.height;
    if(![w,h].every(n=>Number.isInteger(n)&&n>0&&n<=2560) ||
       !Array.isArray(matrix)||matrix.length!==6||!matrix.every(Number.isFinite))return zoom;
    const [a,b,c,d]=matrix;
    if(!b || a*d-b*c<=0 || Math.abs(a*b+c*d)>1e-7)return zoom;
    const sx=Math.hypot(a,c),sy=Math.hypot(b,d);
    if(Math.abs(sx-sy)<1e-7)return zoom;
    // zoom counts physical pixels, viewTransform uses logical coordinates.
    // Only correct a one-pixel rounding discrepancy at a known display scale.
    const scale=Math.round(sx*zoom);
    if((scale!==1 && scale!==2) || Math.abs(w*scale/sx-w*zoom)>1 ||
       Math.abs(h*scale/sy-h*zoom)>1)return zoom;
    let divisor=w,remainder=h;
    while(remainder)[divisor,remainder]=[remainder,divisor%remainder];
    // Keep both projections just inside a whole pixel, as in scrubby zoom.
    // Skip sparse grids and large jumps. Never relax the preview checks.
    const aligned=Math.round(zoom*divisor/scale)*scale*(1-1e-8)/divisor;
    return divisor>=8 && aligned>=.5 && aligned<=4 && Math.abs(aligned-zoom)<=zoom*.005?aligned:zoom;
  }
  const zoomCommand=zoom=>({_obj:'set',_target:property('zoom')._target,to:{_obj:'zoom',zoom},_options:{dialogOptions:'silent'}});
  async function inspect() {return {menus:await menus(),view:await view()};}
  async function gradientGuard(expected) {
      if(expected?.session!==session || expected.layer_ids?.length!==1)
        throw Error('渐变画布会话或图层选择已改变');
      const actual=await captureGradient();
      if(actual.document_id!==expected.document_id || actual.active_layer_id!==expected.active_layer_id ||
          actual.layer_ids.length!==1 || actual.layer_ids[0]!==expected.layer_ids[0])
        throw Error('渐变画布目标已改变');
  }
  async function gradient(expected) {
    await gradientGuard(expected);
    return readGradientView(expected);
  }
  // Only called immediately after a fresh document/selection check. Check
  // again after the host read so a selection change never unlocks handles.
  async function readGradientView(expected,select=null,zoom=false) {
    const doc=ps.app.activeDocument,layer=doc.activeLayers[0];
    const commands=['viewTransform','viewInfo'].map(property);
    if(select)commands.unshift(select);
    // Keep the initial guard before a possible tool change. For native Z,
    // read the active document and selection in the same synchronous batch
    // as the final transform instead of starting another host capture.
    if(zoom)commands.push(property('documentID'),property('targetLayersIDs'),
      {_obj:'get',_target:[{_ref:'property',_property:'layerID'},
        {_ref:'layer',_enum:'ordinal',_value:'targetEnum'}],_options:{dialogOptions:'silent'}});
    const [transform,info,active,selection,current]=(await batch(commands,{synchronousExecution:true})).slice(select?1:0);
    const rect=value=>['left','top','right','bottom'].map(k=>number(value?.[k]));
    const matrix=Array.isArray(transform.viewTransform)?transform.viewTransform.map(number):[];
    const viewport=rect(info.viewInfo?.activeView?.globalBounds);
    const bounds=rect(layer.boundsNoEffects),dimensions=[doc.width,doc.height];
    if(matrix.length!==6 || ![...matrix,...viewport,...dimensions].every(Number.isFinite))
      throw Error('Photoshop 画布变换或视口不可用');
    const tool=ps.app.currentTool.id;
    if(zoom){
      const ids=selection.targetLayersIDs,chosen=ps.app.activeDocument.activeLayers;
      if(active.documentID!==expected.document_id || doc.id!==active.documentID ||
         current.layerID!==expected.active_layer_id || layer.id!==current.layerID ||
         !Array.isArray(ids) || ids.length!==1 || ids[0]?._ref!=='layer' || ids[0]._id!==current.layerID ||
         ps.app.activeDocument.id!==active.documentID || chosen.length!==1 || chosen[0].id!==current.layerID)
        throw Error('渐变画布目标已改变');
    }else await gradientGuard(expected);
    return {matrix,viewport,document:dimensions,layer:bounds.every(Number.isFinite)?bounds:null,tool};
  }
  async function restoreTool(request) {
    const {target,previous_tool:previous,navigation_tool:temporary}=request;
    if(!['zoomTool','handTool','rotateTool'].includes(temporary) ||
       typeof previous!=='string' || !/^[a-zA-Z][a-zA-Z0-9_]{0,91}Tool$/.test(previous) || previous===temporary)
      throw Error('渐变导航工具无效');
    const fastZoom=interactiveNavigation && temporary==='zoomTool';
    const check=context=>{
      if(context?.isCancelled || Date.now()>request.expires_at_ms || !Number.isFinite(request.expires_at_ms))
        throw Error('导航已取消或过期');
    };
    const confirmed=(view,context)=>{
      check(context);
      if(view.tool!==previous || ps.app.currentTool.id!==previous)throw Error('原工具恢复未确认');
      return {verified:true,view};
    };
    // Spring-loaded Z often snaps back before the request reaches UXP.
    // In that case a guarded observation needs no Photoshop modal at all.
    if(fastZoom && ps.app.currentTool.id===previous){
      check();
      await gradientGuard(target);
      return confirmed(await readGradientView(target,null,true));
    }
    return ps.core.executeAsModal(async context=>{
      await gradientGuard(target);
      const current=ps.app.currentTool.id;
      check(context);
      if(current===previous)return confirmed(await readGradientView(target,null,fastZoom),context);
      if(current!==temporary || ps.app.currentTool.id!==temporary)throw Error('导航工具已改变');
      const select={_obj:'select',_target:[{_ref:previous}],_options:{dialogOptions:'dontDisplay'}};
      if(fastZoom)return confirmed(await readGradientView(target,select,true),context);
      await batch([select],{synchronousExecution:true});
      return confirmed(await gradient(target),context);
    },{commandName:'恢复渐变导航前的工具',timeOut:0,...(interactiveNavigation?{interactive:true}:{})});
  }
  async function visibility(changes) {
    if(!changes.length)return;
    await batch(changes.map(({layer,show})=>({_obj:show?'show':'hide',_target:[{_ref:'layer',_id:layer.id}],_options:{dialogOptions:'silent'}})),{immediateRedraw:true});
    if(changes.some(({layer,show})=>layer.visible!==show))throw Error('图层可见性读回不一致');
  }
  async function frame(request,io) {
    const exitID=request.exit_isolation;
    const solo=request.frame_solo===true || !!exitID;
    // Match the live gradient fit. The editor draws its own handles, so
    // leave Extras and Layer Edges untouched and finish on actual release.
    const overlay=request.gradient_frame===true && !solo && !!io && request.target?.layer_ids?.length===1;
    if(solo && !exitID && !io)throw Error('临时独显需要按键释放通道');
    let finishPreview=null,rollback=null,restoreVisibility=null;
    const prepared=await ps.core.executeAsModal(async context=>{
      const expected=request.target;
      async function documentGuard() {
        const target=await (overlay?captureGradient:capture)();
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
          const visible=layer.visible;
          if(typeof visible!=='boolean')throw Error('图层可见性无法确认');
          if(!visible)throw Error('不能显示隐藏的目标图层边界');
          for(let parent=layer.parent;parent&&parent!==doc;parent=parent.parent)if(parent.visible===false)throw Error('不能显示隐藏的目标图层边界');
          const b=layer.boundsNoEffects,rect=['left','top','right','bottom'].map(k=>number(b?.[k]));
          if(!rect.every(Number.isFinite))throw Error('图层边界无法确认');
          if(rect[2]>rect[0]&&rect[3]>rect[1])boxes.push(rect);
        }
        if(!boxes.length)throw Error('所选图层没有可聚焦的内容边界');
        const bounds=[Math.min(...boxes.map(b=>b[0])),Math.min(...boxes.map(b=>b[1])),Math.max(...boxes.map(b=>b[2])),Math.max(...boxes.map(b=>b[3]))];
        const saved=overlay?{view:await view(false,false,true)}:await inspect();let changed=false;
        async function restoreDisplay(){
          if(!overlay)await display(saved.menus.edge.checked,(await menus()).extras.checked && saved.menus.extras.checked);
        }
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
          // Keep the ordinary F path intact. During an overlay fit, read back
          // the command in the same modal turn instead of yielding for repaint.
          if(!overlay)await batch([{_obj:'select',_target:[{_ref:'menuItemClass',_enum:'menuItemType',_value:'fitLayersOnScreen'}],_options:{dialogOptions:'silent'}}]);
          const fitted=await view(overlay,overlay,overlay);
          const zoom=Math.max(.0001,Math.min(4,overlay?gradientFitZoom(doc,fitted):fitted.zoom));
          if(zoom!==fitted.zoom){await guard();await batch([zoomCommand(zoom)]);}
          if(!overlay)await display(true,true);
          await guard();
          const after=overlay?{view:zoom===fitted.zoom?{zoom,x:fitted.x,y:fitted.y}:await view()}:await inspect();
          if(Math.abs(after.view.zoom-zoom)>1e-6||(!overlay&&(!after.menus.edge.checked||!after.menus.extras.checked))||Math.abs(after.view.x/zoom-fitted.x/fitted.zoom)>1||Math.abs(after.view.y/zoom-fitted.y/fitted.zoom)>1)throw Error('聚焦视图或原生边界读回不一致');
          rollback=()=>ps.core.executeAsModal(async()=>{await restoreView();await restoreDisplay();},{commandName:'恢复聚焦视图',timeOut:0});
          finishPreview=async()=>{
            const shown=Date.now();
            if(io)await io.applied({seq,view:after.view,native_layer_edges:!overlay});
            do {
              await input();
              const current=await documentGuard();
              if(current.active_layer_id!==expected.active_layer_id||current.layer_ids.join(',')!==expected.layer_ids.join(','))phase='cancel';
              if(phase==='cancel'||phase==='commit'&&(overlay||Date.now()-shown>=500))break;
              await new Promise(resolve=>setTimeout(resolve,overlay?16:40));
            } while(true);
            const finishView=async()=>{
              if(phase==='cancel')await restoreView();
              // F is a temporary highlight, including when upgrading from persistent 319 edges.
              if(!overlay)await display(false,(await menus()).extras.checked && saved.menus.extras.checked);
            };
            if(!overlay||phase==='cancel')await ps.core.executeAsModal(finishView,{commandName:'结束临时聚焦',timeOut:0});
            // Only the committed, still-bound fit can supply the handle view.
            // A failed optional read must never replay or undo a completed fit.
            let finalView;
            if(overlay && phase==='commit' && request.return_gradient_view===true){
              try{finalView=await readGradientView(expected);}catch(_){}
            }
            return {verified:true,...(finalView?{gradient_view:finalView}:{}),bounds,zoom_percent:after.view.zoom*100,selection_count:layers.length,native_layer_edges:false,view_restored:phase==='cancel',cancelled:phase==='cancel'};
          };
          return null;
        } catch(error) {
          if(changed)try {await restoreView();await restoreDisplay();}
          catch(_){error.resultUnknown=true;}
          throw error;
        }
      }
    },{commandName:'聚焦所选图层',timeOut:0,...(overlay && interactiveNavigation?{interactive:true}:{})});
    if(!finishPreview)return prepared;
    // Native layer edges paint after the modal exits; holding F keeps this same request open.
    try{return await finishPreview();}
    catch(error){try{await rollback();}catch(_){error.resultUnknown=true;}throw error;}
    finally{if(restoreVisibility)try{await restoreVisibility();}catch(error){error.resultUnknown=true;throw error;}}
  }
  return {inspect,frame,gradient,restoreTool,isolationID:documentID=>isolations.get(documentID)?.id};
}

module.exports=createLayerView;
