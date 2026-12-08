import assert from 'node:assert/strict';
import test from 'node:test';
import {photoshopAction, photoshopStartupMessage} from '../src/photoshop-start.mjs';
import {translate} from '../src/i18n.mjs';

test('existing Photoshop can be opened while old unknown startup stays protected for a closed host', () => {
  const unknown={phase:'unknown',active:true,message:'上次启动结果待核对；未重复启动'};
  assert.deepEqual(photoshopAction({connected:true},unknown),{label:'打开 Photoshop',disabled:false,starting:false});
  assert.deepEqual(photoshopAction({connected:false},unknown),{label:'启动 Photoshop',disabled:true,starting:false});
  assert.equal(photoshopAction({connected:true,busy:true},unknown).disabled,true);
  assert.equal(photoshopStartupMessage(unknown),unknown.message);
});

test('cold startup remains busy and status labels are translated', () => {
  for(const phase of ['starting','waiting-uxp']){
    const startup={phase,active:true};
    assert.deepEqual(photoshopAction({},startup),{label:'正在启动…',disabled:true,starting:true});
    assert.equal(photoshopAction({connected:true},startup).disabled,true);
  }
  assert.equal(photoshopAction().disabled,false);
  assert.equal(photoshopStartupMessage({phase:'idle',message:'尚未请求启动 Photoshop'}),'');
  assert.equal(translate(photoshopAction({connected:true}).label,'en'),'Open Photoshop');
  assert.equal(translate('当前版本高于最新正式版','en'),'The current version is newer than the latest stable release');
});
