// Standalone lab, never shipped. Only accepts a new request for this load's named test fixture.
const {app,core,action}=require('photoshop');
const {entrypoints,storage}=require('uxp');
const session=1+Math.floor(Math.random()*1000000000);
let seq=0,folder,active=false,latest=0,blocked=false;
const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
const integer=x=>Number.isSafeInteger(x)&&x>0&&x<2147483647;
function target(r){
    if(Date.now()>=r.expiry)throw Error('expired fixture');
    const d=app.activeDocument;
    const label='PX8LI-'+session+'-'+r.fixture;
    if(app.documents.length!==1||!d||d.id!==r.doc||d.name!==label||
       d.layers.length!==2||d.activeLayers.length!==1||
       d.activeLayers[0].id!==r.layer||d.activeLayers[0].name!==label)
        throw Error('wrong test fixture');
    return d;
}
async function save(name,result){
    const file=await folder.createFile(name,{overwrite:true});
    await file.write(JSON.stringify({...result,session,time:Date.now()}));
}
async function read(name){
    try{return JSON.parse(await (await folder.getEntry(name)).read());}
    catch(_){return null;}
}
async function native(r,stage,x=0,y=0,serial=0){
    const key=r.fixture+'-'+stage+(serial?'-'+serial:'');
    target(r);
    const expected={labSession:session,labFixture:r.fixture,labSeq:++seq,
        labDocument:r.doc,labLayer:r.layer,labStage:stage,labRefresh:r.refresh||0,
        labViewOnly:1,labX:x,labY:y};
    await save(key+'-dispatch.json',expected);
    target(r);
    const before=Date.now();
    const [m]=await action.batchPlay([{_obj:'$MxGV',...expected,_options:{dialogOptions:'dontDisplay'}}],{});
    const ms=Date.now()-before;
    await save(key+'-sdk.json',{...m,ms});
    if(!m||!Object.keys(expected).every(k=>expected[k]===m[k])||
       m.labError!==0||m.labStep!==20||m.labMidpoint!==0){
        blocked=true;
        await save(key+'-unknown.json',{expected,received:m});
        throw Error('native stage failed');
    }
    return {...m,ms};
}
function differences(a,b,path='',out=[]){
    if(a===b || out.length>=10)return out;
    if(!a || !b || typeof a!=='object' || typeof b!=='object'){
        out.push(path+(/\.transferSpec\.name$/.test(path)?' '+JSON.stringify([a,b]).slice(0,128):typeof a==='number'&&typeof b==='number'?' delta '+(b-a):' changed'));
    }else{
        for(const k of new Set([...Object.keys(a),...Object.keys(b)]))differences(a[k],b[k],path+'.'+k,out);
    }
    return out;
}
function stable(value){
    if(Array.isArray(value))return value.map(stable);
    if(value && typeof value==='object')
        return Object.fromEntries(Object.keys(value).sort().map(k=>[k,stable(value[k])]));
    return value;
}
// Full layer reads include empty shadow slots. Serializing their default
// contour through batchPlay can change its name. Leave only absent, disabled
// singleton slots to Photoshop. Compare the complete readback including them.
function effectPayload(fx){
    const payload={...fx,_obj:'layerEffects'};
    for(const key of ['innerShadowMulti','dropShadowMulti']){
        const list=fx[key],shadow=list?.[0],curve=shadow?.transferSpec;
        if(Array.isArray(list)&&list.length===1&&shadow?.enabled===false&&shadow.present===false&&
           ['Linear','$$/Contours/Defaults/Linear=Linear'].includes(curve?.name)&&Object.keys(curve).every(k=>k==='_obj'||k==='name'))delete payload[key];
    }
    return payload;
}
async function snapshot(r,stage){
    target(r);
    const layer=[{_ref:'layer',_id:r.layer},{_ref:'document',_id:r.doc}];
    const [row,view,history]=await action.batchPlay([
        {_obj:'get',_target:layer},
        {_obj:'get',_target:[{_property:'viewTransform'},{_ref:'document',_id:r.doc}]},
        {_obj:'get',_target:[{_ref:'historyState',_enum:'ordinal',_value:'targetEnum'}]}
    ],{});
    target(r);
    const matrix=view?.viewTransform;
    if(row?.layerID!==r.layer || !Number.isInteger(history?.ID) ||
       !Array.isArray(matrix)||matrix.length!==6||!matrix.every(Number.isFinite)||
       matrix[0]<=0 || matrix[3]<=0 || matrix[1]!==0 || matrix[2]!==0 ||
       // Fractional zoom rounds the two raster dimensions independently.
       Math.abs(2/matrix[0]-2/matrix[3])>1/1400+1/1050)
        throw Error('invalid layer or rotated view');
    const opacity=r.kind==='opacity';
    const fx=row.layerEffects;
    const effect=r.kind==='multi'||r.kind==='overlay';
    const fill=r.kind==='multi'?fx?.gradientFillMulti?.[0]:effect?fx?.gradientFill:row.adjustment?.[0];
    const stops=fill?.gradient?.colors;
    if((r.kind==='multi' && fx?.gradientFillMulti?.length!==2) ||
       (!effect && (row.adjustment?.length!==1||fill?._obj!=='gradientLayer')) ||
       stops?.length!==3 || !stops.every((s,i)=>s.location===i*2048) ||
       stops[1].midpoint!==(opacity?45:[45,70,30][stage]) ||
       (opacity && row.opacity!==[255,153,51][stage]))throw Error('fixture gradient mismatch');
    const midpoint=stops[1].midpoint;
    stops[1].midpoint=0;
    const guard=JSON.stringify(stable([row.adjustment,fx,row.AGMStrokeStyleInfo,row.hasVectorMask,
        row.layerFXVisible,row.layerLocking,row.boundsNoEffects,opacity?null:row.opacity,row.mode]));
    stops[1].midpoint=midpoint;
    if(r.baseline && history.ID!==r.baseline.history)throw Error('history changed');
    if(r.baseline && guard!==r.baseline.guard)
        throw Error('protected fields '+differences(JSON.parse(r.baseline.guard),JSON.parse(guard)).join(','));
    if(opacity)return {guard,history:history.ID,view:matrix,midpoint,opacity:row.opacity,
        command:{_obj:'set',_target:layer,to:{_obj:'layer',opacity:{_unit:'percentUnit',_value:stage===0?60:20}},
                 _options:{dialogOptions:'dontDisplay'}}};
    return {guard,history:history.ID,view:matrix,midpoint,stops,
        command:{_obj:'set',_target:effect?[{_ref:'property',_property:'layerEffects'},...layer]:
            [{_ref:'contentLayer',_enum:'ordinal',_value:'targetEnum'}],
            to:effect?effectPayload(fx):fill,_options:{dialogOptions:'dontDisplay'}}};
}
async function bridgeFrame(r,stage){
    const before=await snapshot(r,stage?stage-1:0);
    if(!stage)r.baseline={guard:before.guard,history:before.history};
    else{
        if(r.kind!=='opacity')before.stops[1].midpoint=stage===1?70:30;
        await save(r.fixture+'-'+stage+'-write.json',{fixture:r.fixture,doc:r.doc,layer:r.layer,stage});
        target(r);
        const [reply]=await action.batchPlay([before.command],{});
        if(!reply||reply._obj==='error')throw Error(reply?.message||'bridge write failed');
    }
    const result=await native(r,stage);
    const after=await snapshot(r,stage);
    if(!after.view.every((n,i)=>Math.abs(n-before.view[i])<1e-6))
        throw Error('viewport changed during refresh');
    return {...result,labMidpoint:after.midpoint,opacity:after.opacity,view:after.view,history:after.history};
}
// Accept absolute samples so that superseded mouse moves can be dropped.
// Never drop the pointer-up sample. View coordinates are document pixels.
function viewArgs(v){
    if(!integer(v.serial)||typeof v.final!=='boolean')throw Error('bad navigation sequence');
    if(v.phase==='zoom'&&Number.isInteger(v.zoom)&&v.zoom>=5000&&v.zoom<=40000)return [v.zoom,0];
    if(v.phase==='pan'&&Number.isInteger(v.x)&&v.x>=0&&v.x<=140000&&
        Number.isInteger(v.y)&&v.y>=0&&v.y<=105000)return [v.x,v.y];
    throw Error('invalid view parameters');
}
async function navigate(r){
    const until=Math.min(Date.now()+30000,r.expiry);
    let serial=0,index=0;
    while(Date.now()<until){
        const v=await read('advance.json');
        if(!v||v.session!==session||v.fixture!==r.fixture||v.serial===serial){
            await sleep(12);continue;
        }
        if(v.phase==='abort')throw Error('observer abort');
        if(!integer(v.serial)||v.serial<serial||v.phase!==['before','zoom','pan','second'][index])
            throw Error('out of order navigation');
        serial=v.serial;
        if(index===3)return;
        if(index){
            const [x,y]=viewArgs(v);
            await native(r,index+2,x,y,serial);
            // The release barrier below validates the complete layer. During
            // tracking the SDK verifies doc + selected layer before every move.
            if(!v.final)continue;
        }
        const {view,history,midpoint,opacity}=await snapshot(r,1);
        await save(r.fixture+'-'+v.phase+'.json',{fixture:r.fixture,view,history,midpoint,opacity,serial});
        index++;
    }
    throw Error('navigation lease ended');
}
async function measure(r,stage){
    const start=Date.now(),result=await bridgeFrame(r,stage);
    await save(r.fixture+'-'+stage+'.json',{...result,route:r.route,totalMs:Date.now()-start});
}
async function run(r){
    target(r);
    await core.executeAsModal(async ctx=>{
        target(r);
        if(r.mode==='read' && r.route==='angle'){
            const historyId=async()=>{
                target(r);
                const [item]=await action.batchPlay([{
                    _obj:'get',_target:[{_ref:'historyState',_enum:'ordinal',_value:'targetEnum'}]
                }],{});
                if(!integer(item?.ID))throw Error('Missing history ID');
                return item.ID;
            };
            const history=await historyId();
            await native(r,0);
            for(let i=1;i<=12;i++){
                const reply=await native(r,5,0,0,i);
                target(r);
                if(await historyId()!==history ||
                   reply.labNarrow!==(reply.labSeq&1) ||
                   ![reply.labTargetUs,reply.labReadUs,reply.labBodyUs,reply.labSample].every(
                     n=>Number.isSafeInteger(n)&&n>=0) ||
                   !Number.isSafeInteger(reply.labAngle100) || Math.abs(reply.labAngle100)>18000)
                    throw Error('Invalid angle probe response');
            }
            return;
        }
        if(r.mode==='read'){await measure(r,0);return;}
        const id=await ctx.hostControl.suspendHistory({documentID:r.doc,name:'Gradient Lab'});
        let commit=false;
        try{
            await measure(r,0);
            await measure(r,1);
            await navigate(r);
            await measure(r,2);
            for(;;){
                target(r);
                const a=await read('advance.json');
                if(a?.fixture===r.fixture && a.session===session){
                    if(a.phase==='finish')break;
                    if(a.phase==='abort')throw Error('observer abort');
                }
                await sleep(40);
            }
            target(r);
            commit=r.mode==='commit';
        }finally{
            await ctx.hostControl.resumeHistory(id,commit);
        }
    },{commandName:'Gradient Lab',interactive:true});
}
async function tick(){
    if(active||blocked)return;
    active=true;
    try{
        const r=await read('request.json');
        if(!r||r.session!==session||!integer(r.fixture)||r.fixture<=latest||
            !integer(r.doc)||!integer(r.layer)||!(r.route==='bridge'||r.route==='angle'&&r.mode==='read')||
            !['fill','shape','overlay','multi','opacity'].includes(r.kind)||
            !['commit','cancel','read'].includes(r.mode)||![2,4].includes(r.refresh)||
            !Number.isSafeInteger(r.expiry)||r.expiry<=Date.now()||r.expiry>Date.now()+60000)return;
        delete r.baseline;
        latest=r.fixture;
        let error='';
        try{await run(r);}catch(e){error=String(e);}
        await save(r.fixture+'-exit.json',{fixture:r.fixture,mode:r.mode,error,blocked});
    }finally{active=false;}
}
async function init(){
    folder=await storage.localFileSystem.getDataFolder();
    await save('ready.json',{ready:true});
    setInterval(()=>tick().catch(e=>console.warn(String(e))),150);
}
entrypoints.setup({commands:{status:async()=>core.showAlert('Gradient Lab '+session)}});
init().catch(e=>console.warn(String(e)));
