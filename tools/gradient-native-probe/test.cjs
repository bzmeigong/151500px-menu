// Standalone test for the lab request gate. No Photoshop or real mailbox.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const failures = require('./verify-navigation.cjs');

async function test(mismatch) {
    const view = (scale,tx) => ({session:1,fixture:2,history:137,midpoint:70,view:[scale,0,0,scale,tx,0]});
    const base = [2,2,4,137,45], bounds = [0,0,1400,1050];
    const exit = {session:1,fixture:2,error:'',blocked:false,mode:'cancel'};
    const good = [{before:'Name Change',bounds}, {stage:1,changed:400},
        view(2,0),view(1,0),view(1,36),{stage:2,changed:430}];
    assert.deepEqual(failures([...good,{after:'Name Change',bounds},{base,end:base,exit}]), []);
    const frames = {base:true,preview1:true,Z:true,SPACE:true,preview2:true,restored:true};
    const nav = [...good, {gesture:'Z',delta:300}, {gesture:'SPACE',delta:200},
        {after:'Name Change',bounds},{base,end:base,exit,matrix:view(1,36).view}];
    assert.deepEqual(failures(nav,frames), []);
    assert.deepEqual(failures(nav,{...frames,SPACE:false}), ['reference mismatch: SPACE']);
    assert.deepEqual(failures(nav,{...frames,restored:undefined}), ['reference mismatch: restored']);
    assert.deepEqual(failures(nav.filter(r => r.gesture !== 'Z'),frames), ['stale navigation frame']);
    assert.deepEqual(failures(nav.map(r => r.exit ? {...r,matrix:view(1,37).view} : r),frames),
        ['viewport drift after edit']);
    const moved = failures([...good,{after:'Move',bounds:[0,0,1472,1052]},{base,end:[2,2,5,138,45],exit}]);
    assert.deepEqual(moved, ['layer bounds changed or unobserved','cancel left an edit']);
    const files = new Map(), sent = [];
    let tick, drop = false;
    const navigation = [];
    const folder = {
        createFile: async name => ({write: async value => files.set(name, JSON.parse(value))}),
        getEntry: async name => ({read: async () => JSON.stringify(name==='advance.json' && navigation.length ? navigation.shift() : files.get(name))})
    };
    const doc = {id: 9, layers: [{}, {}], activeLayers: [{id: 7}]};
    const app = {documents: [doc], activeDocument: doc};
    const actions = [];
    let midpoint = 45, history = 123, angleFault = '';
    const action = {
        async batchPlay([command], options) {
            actions.push([command._obj, options.immediateRedraw]);
            if(command._obj==='$MxGV'){
                sent.push(command.labStage);
                if(drop)return [mismatch?{...command,labSeq:0,labStep:20,labError:0,labMidpoint:0}:undefined];
                if(command.labStage===5){
                    if(angleFault==='history')history++;
                    return [{...command,labStep:20,labError:0,labMidpoint:0,
                        labNarrow:command.labSeq&1,labTargetUs:63,labReadUs:74,labBodyUs:151,
                        labSample:command.labSeq,labAngle100:angleFault==='range'?18001:-3501}];
                }
                return [{...command,labStep:20,labError:0,labMidpoint:0}];
            }
            if (command._obj === 'set') {
                midpoint = command.to.gradient.colors[1].midpoint;
                return [{}];
            }
            if(command._target[0]._ref==='historyState')return [{ID:history}];
            const colors = [0,2048,4096].map(location => ({location, midpoint:location===2048?midpoint:50}));
            if(command._target.length===2)return [{layerID:7,adjustment:[{_obj:'gradientLayer',gradient:{colors}}]},
                {viewTransform:[1.68168168168,0,0,1.681345076,0,0]},{ID:123}];
            return [{adjustment: [{_obj: 'gradientLayer', gradient: {colors}}]}];
        }
    };
    const commits = [];
    const core = {
        executeAsModal: async fn => fn({hostControl: {
            suspendHistory: async () => 1,
            resumeHistory: async (id, commit) => {
                commits.push(commit);
                if (!commit) midpoint = 45;
            }
        }})
    };
    const uxp = {entrypoints: {setup() {}}, storage: {localFileSystem: {getDataFolder: async () => folder}}};
    const api = {};
    vm.runInNewContext(fs.readFileSync(__dirname + '/main.js', 'utf8')+';Object.assign(api,{effectPayload,viewArgs})', {
        api,
        require: name => name === 'uxp' ? uxp : {app, action, core},
        setInterval: fn => { tick = fn; }, setTimeout: (fn,ms) => setTimeout(fn,ms===5000?100:5), clearTimeout, console
    });
    await new Promise(resolve => setImmediate(resolve));
    const {session} = files.get('ready.json');
    async function request(fixture, patch = {}) {
        doc.name = doc.activeLayers[0].name = 'PX8LI-' + session + '-' + fixture;
        files.set('request.json', {session, fixture, doc: 9, layer: 7, route:'bridge',kind:'fill',refresh:2,mode: 'read', expiry: Date.now()+5000, ...patch});
        await tick();
    }
    await request(1, {session: session + 1});
    await request(1, {expiry: Date.now() - 1});
    await request(1, {route: 'unknown'});
    await request(1, {route: 'view', refresh: -1});
    await request(1, {route: 'native', refresh: 2});
    assert.equal(files.has('1-exit.json'), false);
    await request(1, {route: 'uxp', mode: 'direct'});
    await request(1, {layer: 8});
    assert.match(files.get('1-exit.json').error, /wrong test fixture/);
    await request(1);
    assert.deepEqual(sent, []);
    await request(2);
    await request(2);
    assert.deepEqual(sent, [0]);
    assert.equal(files.get('2-exit.json').error, '');
    await request(3, {route:'native'});
    assert.equal(files.has('3-exit.json'),false);
    files.set('advance.json', {session, fixture: 4, phase: 'abort'});
    await request(4, {mode:'commit'});
    assert.match(files.get('4-exit.json').error,/observer abort/);
    assert.deepEqual(commits,[false]);
    assert.equal(midpoint,45);
    assert.deepEqual(actions.filter(a=>a[0]==='set'),[['set',undefined]]);
    assert.deepEqual(sent,[0,0,1]);
    const inactive={enabled:false,present:false,transferSpec:{name:'Linear'}};
    const fx={dropShadowMulti:[inactive],innerShadowMulti:[{...inactive,present:true}]};
    assert.equal(api.effectPayload(fx).dropShadowMulti,undefined);
    assert.equal(api.effectPayload(fx).innerShadowMulti,fx.innerShadowMulti);
    assert.equal(fx.dropShadowMulti.length,1);
    for (const change of [{enabled:true},{transferSpec:{name:'Private'}},{transferSpec:{name:'Linear',curve:[]}}]) {
        const list=[{...inactive,...change}];
        assert.equal(api.effectPayload({dropShadowMulti:list}).dropShadowMulti,list);
    }
    const config={route:'bridge',kind:'fill',mode:'commit',refresh:2};
    await request(5,{...config,kind:'unknown'});
    assert.equal(files.has('5-exit.json'),false);
    const zoom={phase:'zoom',serial:2,zoom:20000,final:true};
    assert.throws(()=>api.viewArgs({...zoom,zoom:40001}));
    assert.throws(()=>api.viewArgs({...zoom,phase:'pan',x:-1,y:0}));
    navigation.push({...zoom,fixture:5,session});
    await request(5,config);
    assert.match(files.get('5-exit.json').error,/out of order/);
    assert.equal(midpoint,45);
    navigation.push(...[{phase:'before',serial:1},{...zoom,final:false,zoom:11892},
        {...zoom,serial:6},{phase:'pan',serial:8,x:60000,y:45000,final:true},
        {phase:'second',serial:9},{phase:'finish',serial:10}].map(p=>({...p,fixture:6,session})));
    await request(6,config);
    assert.equal(files.get('6-exit.json').error,'');
    assert.equal(files.get('6-2-sdk.json').labStage,2);
    assert.equal(files.get('6-zoom.json').serial,6);
    assert.equal(files.get('6-pan.json').serial,8);
    assert.deepEqual(sent.slice(-6),[0,1,3,3,4,2]);
    assert.deepEqual(commits,[false,false,true]);
    assert.equal(midpoint,30);
    sent.length=0;
    midpoint=45;
    const angle={route:'angle'};
    await request(7,{...angle,mode:'commit'});
    await request(7,{...angle,mode:'cancel'});
    assert.equal(files.has('7-exit.json'),false);
    await request(7,angle);
    assert.equal(files.get('7-exit.json').error,'');
    assert.deepEqual(sent,[0,...Array(12).fill(5)]);
    assert.equal(files.get('7-5-12-sdk.json').labAngle100,-3501);
    for(const [fixture,fault] of [[8,'range'],[9,'history']]){
        angleFault=fault;
        sent.length=0;
        await request(fixture,angle);
        assert.match(files.get(fixture+'-exit.json').error,/Invalid angle probe response/);
        assert.deepEqual(sent,[0,5]);
    }
    assert.deepEqual(commits,[false,false,true]);
    sent.length=0;
    drop = true;
    await request(10);
    assert.equal(files.get('10-exit.json').blocked, true);
    assert.equal(files.get('10-0-unknown.json').expected.labFixture,10);
    await request(11);
    assert.deepEqual(sent, [0]);
    console.log('Gradient probe request guards passed');
}
test(false).then(()=>test(true)).catch(error => { console.error(error); process.exitCode = 1; });
