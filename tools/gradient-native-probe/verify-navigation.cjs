// Inspect a saved observer run offline. Never send a Photoshop command here.
const fs = require('node:fs');
const path = require('node:path');
const {isDeepStrictEqual: equal} = require('node:util');

function failures(rows, reference, kind = 'fill') {
    const opacity = kind === 'opacity';
    const reasons = [];
    const requireCheck = (ok, reason) => { if (!ok) reasons.push(reason); };
    const record = rows.find(r => r.exit);
    if (!record || !Array.isArray(record.base) || !Array.isArray(record.end)) return ['missing observation'];
    const {base, end, exit} = record;
    requireCheck(!exit.blocked && exit.error === '' && ['cancel','commit'].includes(exit.mode), 'no verified transaction');
    requireCheck(base.length === 5 && base[4] === (opacity ? 255 : 45) && equal(base.slice(0,2),end.slice(0,2)), 'layer identity');
    const views = rows.filter(r => r.view);
    const valid = views.length === 3 && views.every(r =>
        r.fixture === exit.fixture && r.session === exit.session && r.history === base[3] &&
        (opacity ? r.opacity === 153 && r.midpoint === 45 : r.midpoint === 70) && Array.isArray(r.view) && r.view.length === 6 && r.view.every(Number.isFinite));
    requireCheck(valid, 'preview history or target');
    if (valid) {
        const [a,b,c] = views.map(r => r.view);
        requireCheck(a[0] !== b[0] && a[3] !== b[3], 'zoom did not change scale');
        requireCheck(equal(b.slice(0,4),c.slice(0,4)) && !equal(b.slice(4),c.slice(4)), 'pan did not translate viewport');
    }
    for (const stage of [1,2]) requireCheck(rows.some(r => r.stage === stage && r.changed > 0), 'no visible frame ' + stage);
    const before = rows.find(r => r.before), after = rows.find(r => r.after);
    requireCheck(before && after && Array.isArray(before.bounds) && before.bounds.length === 4 &&
        equal(before.bounds, after.bounds), 'layer bounds changed or unobserved');
    if (exit.mode === 'cancel') {
        requireCheck(equal(base,end) && before && after && before.before === after.after, 'cancel left an edit');
    } else if (exit.mode === 'commit') {
        requireCheck(end[2] === base[2]+1 && end[4] === (opacity ? 51 : 30) && rows.some(r => equal(r.undo,base)), 'single undo failed');
    }
    if (reference) {
        for (const key of ['base','preview1','Z','SPACE','preview2','restored']) {
            requireCheck(reference[key] === true, 'reference mismatch: '+key);
        }
        requireCheck(valid && equal(views[2].view, record.matrix), 'viewport drift after edit');
        requireCheck(['Z','SPACE'].every(key => rows.some(r => r.gesture === key && r.delta > 0)), 'stale navigation frame');
    }
    return reasons;
}
module.exports = failures;
if (require.main === module) {
    const files = process.argv.slice(2);
    const read = name => JSON.parse(fs.readFileSync(name, 'utf8'));
    let direct, restored;
    if (files[0] === '--frames') {
        [,direct,restored] = files.splice(0,3);
        if (read(path.join(direct,'request.json')).mode !== 'direct' ||
            read(path.join(restored,'request.json')).mode !== 'cancel')
            throw Error('Expected independent direct and cancel reference runs');
    }
    if (!files.length) throw Error('Provide an observer result.json');
    for (const file of files) {
        const folder = path.dirname(file);
        const request = path.join(path.dirname(file), 'request.json');
        const req = fs.existsSync(request) && read(request);
        const rows = read(file);
        const reference = path.join(folder, 'compare.json');
        let frames = null;
        if (direct) {
            const refKind = dir => read(path.join(dir,'request.json')).kind || 'fill';
            if ((req.kind || 'fill') !== refKind(direct) || refKind(restored) !== refKind(direct) ||
                [direct, restored].some(dir => path.resolve(dir) === path.resolve(folder)))
                throw Error('Missing independent matching reference');
            const inputs = ['zoom','pan'].map(phase => fs.existsSync(path.join(folder,phase+'-input.json')));
            if (inputs[0] !== inputs[1]) throw Error('Incomplete navigation input trace');
            const exit = rows.find(r => r.exit)?.exit;
            const bridge = req.route === 'bridge';
            if ((!bridge && req.route !== 'view') || req.fixture !== exit?.fixture || req.session !== exit?.session ||
                req.mode !== exit?.mode) throw Error('Unmatched view request');
            let seq = 0;
            for (const stage of [0,1,3,4,2]) {
                const phase = ['','','','zoom','pan'][stage];
                const nav = phase && bridge && read(path.join(folder,req.fixture+'-'+phase+'.json'));
                const prefix = path.join(folder,req.fixture+'-'+stage+(nav ? '-'+nav.serial : ''));
                const sent = read(prefix+'-dispatch.json'), reply = read(prefix+'-sdk.json');
                const expected = {labSession:req.session,labFixture:req.fixture,labDocument:req.doc,
                    labLayer:req.layer,labStage:stage,labRefresh:req.refresh || 0,labSeq:sent.labSeq};
                if (bridge) {
                    expected.labViewOnly = 1;
                    expected.labX = stage === 3 ? 20000 : stage === 4 ? 60000 : 0;
                    expected.labY = stage === 4 ? 45000 : 0;
                    if (nav) {
                        if (!rows.some(r => equal(r,nav))) throw Error('Missing final navigation receipt');
                        const input = path.join(folder,phase+'-input.json');
                        if (fs.existsSync(input)) {
                            const samples = read(input), last = samples.at(-1);
                            if (!last?.final || last.serial !== nav.serial || samples.some((s,i) =>
                                s.phase !== phase || s.session !== req.session || s.fixture !== req.fixture ||
                                (i && s.serial <= samples[i-1].serial) || (s.final && s !== last)) ||
                                (stage === 3 ? last.zoom !== expected.labX : last.x !== expected.labX || last.y !== expected.labY))
                                throw Error('Lost or reordered pointer release');
                            // Superseded motion may never be dispatched. Every dispatched
                            // sample, even between frames, must have a matching receipt.
                            for (const sample of samples.slice(0,-1)) {
                                const key=path.join(folder,req.fixture+'-'+stage+'-'+sample.serial);
                                if (!fs.existsSync(key+'-dispatch.json')) continue;
                                const move=read(key+'-dispatch.json'), ack=read(key+'-sdk.json');
                                const match={...expected,labSeq:move.labSeq,
                                    labX:stage===3?sample.zoom:sample.x,labY:stage===3?0:sample.y};
                                if (!Number.isSafeInteger(move.labSeq) || move.labSeq<=seq ||
                                    Object.keys(match).some(k=>move[k]!==match[k]||ack[k]!==match[k]) ||
                                    ack.labStep!==20 || ack.labError!==0 || ack.labMidpoint!==0)
                                    throw Error('Unverified tracking sample');
                                seq=move.labSeq;
                            }
                        }
                    } else {
                        const frame = read(prefix+'.json');
                        if (frame.labSeq !== sent.labSeq || frame.history !== rows.find(r=>r.exit).base[3] ||
                            (req.kind === 'opacity' ? frame.opacity !== [255,153,51][stage] :
                                frame.labMidpoint !== [45,70,30][stage])) throw Error('Changed frame or history');
                    }
                }
                if (!Number.isSafeInteger(sent.labSeq) || sent.labSeq <= seq ||
                    Object.keys(expected).some(key => sent[key] !== expected[key] || reply[key] !== expected[key]) ||
                    reply.labError !== 0 || reply.labStep !== 20 || reply.labMidpoint !== (bridge ? 0 : [45,70,30,70,70][stage]))
                    throw Error('Unmatched SDK receipt at stage '+stage);
                seq = sent.labSeq;
            }
            const png = (dir,key) => fs.readFileSync(path.join(dir,key+'.png'));
            frames = {};
            for (const key of ['base','preview1','Z','SPACE','preview2'])
                frames[key] = png(folder,key).equals(png(direct,key));
            if (req.mode === 'commit') frames.preview2 &&= png(folder,'final').equals(png(direct,'preview2'));
            frames.restored = png(folder,req.mode === 'commit' ? 'undo' : 'final').equals(png(restored,'final'));
        } else if (req.route === 'bridge') {
            throw Error('Bridge verification requires --frames and two reference folders');
        } else if (req.route === 'view') {
            frames = fs.existsSync(reference) ? read(reference) : {};
        }
        const reasons = failures(rows, frames, req.kind);
        console.log(path.basename(path.dirname(file)), reasons);
        if (reasons.length) process.exitCode = 1;
    }
}
