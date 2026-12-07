const assert = require('node:assert/strict');
const createLabels = require('../uxp/offline-probe/labels.js');

function fixture(ids, change = value => value) {
  const calls = [];
  const stats = {domReads: 0};
  const doc = {id: 51, get activeLayers() {
    stats.domReads++;
    return ids.map(id => ({id}));
  }};
  const active = ids.at(-1);
  const selection = () => ({targetLayersIDs: ids.map(_id => ({_ref: 'layer', _id}))});
  const api = createLabels({app: {documents: [doc], activeDocument: doc}, action: {async batchPlay(descriptors) {
    calls.push(descriptors.map(({_target, _options}) => [_target, _options?.dialogOptions]));
    if (descriptors.length === 1) return [{layerID: active}];
    assert.equal(descriptors.length, 5);
    const last = selection();
    last.targetLayersIDs.reverse();
    return change([{documentID: 51}, selection(), {layerID: active}, last, {documentID: 51}], doc);
  }}}, 's', {hostVersion: '24.0.1'});
  return {api, calls, stats};
}

const ordinal = (property, object = 'document') => [[{_ref: 'property', _property: property},
  {_ref: object, _enum: 'ordinal', _value: 'targetEnum'}], 'silent'];

(async () => {
  for (const ids of [[1], [1, 2, 3, 4, 5]]) {
    const {api, calls, stats} = fixture(ids);
    const result = await api.captureKnownStyleTarget();
    assert.deepEqual(result, {binding: 'native-am', target: {session: 's', document_id: 51,
      active_layer_id: ids.at(-1), layer_ids: ids}});
    assert.deepEqual(calls, [[ordinal('documentID'), ordinal('targetLayersIDs'), ordinal('layerID', 'layer'),
      ordinal('targetLayersIDs'), ordinal('documentID')]]);
    assert.equal(stats.domReads, 0);
  }

  const compatibility = fixture([1, 2, 3], rows => (rows[3] = {_obj: 'error'}, rows));
  assert.deepEqual(await compatibility.api.captureKnownStyleTarget(), {binding: 'compatibility',
    target: {session: 's', document_id: 51, active_layer_id: 3, layer_ids: [1, 2, 3]}});
  assert.equal(compatibility.calls.length, 2);
  assert.ok(compatibility.stats.domReads > 0);

  const ordinary = fixture([1, 2, 3]);
  assert.deepEqual((await ordinary.api.captureSelection()).layer_ids, [1, 2, 3]);
  assert.equal(ordinary.calls.length, 1);
  assert.deepEqual(ordinary.calls[0][0][0][0], {_ref: 'property', _property: 'layerID'});
  assert.ok(ordinary.stats.domReads > 0);

  for (const change of [
    rows => (rows[4].documentID = 52, rows),
    rows => (rows[3].targetLayersIDs.pop(), rows),
    rows => (rows[2].layerID = 9, rows),
    rows => (rows[1].targetLayersIDs.push(rows[1].targetLayersIDs[0]), rows),
    rows => (rows[1].targetLayersIDs[0]._ref = 'document', rows),
    rows => (rows[3].targetLayersIDs.length = 0, rows),
    () => {throw Error('Photoshop aborted this batch');}
  ]) {
    const f = fixture([1, 2, 3], change);
    await assert.rejects(f.api.captureKnownStyleTarget(), /已改变|身份无效|aborted/);
    assert.equal(f.calls.length, 1);
    assert.equal(f.stats.domReads, 0);
  }

  const stale = fixture([1], (rows, doc) => (rows[3] = {_obj: 'error'}, doc.id = 52, rows));
  await assert.rejects(stale.api.captureKnownStyleTarget(), /已改变/);
  assert.ok(stale.stats.domReads > 0);
  console.log('PASS known style target: one AM batch, exact documents/selection/active, fallback without rebinding');
})().catch(error => {console.error(error); process.exitCode = 1;});
