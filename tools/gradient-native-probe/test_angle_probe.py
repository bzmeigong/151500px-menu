"""Exercise the ExtendScript read gate and response checks without a host."""
import json
import subprocess
import unittest

from angle_probe import read_burst, read_sample


class AngleProbe(unittest.TestCase):
    def test_identity_and_bounds(self):
        for value in (True, -1, 0, 2**31, '1'):
            with self.assertRaises(ValueError):
                read_sample(7, value, 1, 9, 2)
        for count in (0, 13, True):
            with self.assertRaises(ValueError):
                read_burst(7, 8, 1, 9, 2, count)
        with self.assertRaises(ValueError):
            read_burst(7, 8, 2**31-1, 9, 2, 2)

    def test_dispatch(self):
        scripts = [read_sample(7, 8, 1, 9, 2, begin=True),
                   read_burst(7, 8, 2, 9, 2, 2)]
        harness = r"""
const assert=require('node:assert/strict');
const name='PX8LI-7-8', d={name,id:9,layers:[{},{}],activeLayer:{id:2,name}};
const app={documents:[d],activeDocument:d}, DialogModes={NO:0}, $={hiresTimer:15};
const stringIDToTypeID=x=>x,charIDToTypeID=x=>x;
class ActionReference{putEnumerated(){}}
class ActionDescriptor{
    putInteger(k,v){this[k]=v}
    getInteger(k){assert(Object.hasOwn(this,k));return this[k]}
}
let history=33,change=false,stale=false,seqs=[];
function executeActionGet(){return {getInteger:()=>history}}
function executeAction(id,a){
    assert.equal(id,'MxGV');assert.equal(a.labViewOnly,1);
    assert([0,5].includes(a.labStage));
    seqs.push(a.labSeq);
    if(change)history++;
    if(stale)a.labLayer++;
    return Object.assign(a,{labStep:20,labError:0,labSample:0,labAngle100:0,labNarrow:a.labSeq%2,labTargetUs:3,labReadUs:1,labBodyUs:5});
}
const [start,read]=JSON.parse(process.argv[1]);
assert.equal(eval(start),'1|0|0|33|15|0|0|0|0');
assert.equal(eval(read),'2|0|0|33|15|0|3|1|5,3|0|0|33|15|1|3|1|5');
app.documents.push({});
assert.throws(()=>eval(read),/target changed/);
app.documents.pop();d.activeLayer.id=5;
assert.throws(()=>eval(read),/target changed/);
assert.deepEqual(seqs,[1,2,3]);
d.activeLayer.id=2;stale=true;
assert.throws(()=>eval(read),/receipt mismatch/);
stale=false;change=true;
assert.throws(()=>eval(read),/history changed/);
assert.deepEqual(seqs,[1,2,3,2,2]);
"""
        subprocess.run(['node', '-e', harness, json.dumps(scripts)], check=True)


if __name__ == '__main__':
    unittest.main()
