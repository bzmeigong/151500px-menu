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

test('persistent launch notices follow the live connection and UXP status', () => {
  const ready={phase:'ready',message:'Photoshop 已启动，UXP 已就绪'};
  const started={phase:'started',message:'Photoshop 已启动，但 UXP 尚未就绪；请检查插件管理'};
  const disconnected={connected:false,uxp_ready:false};
  const waiting={connected:true,uxp_ready:false};
  const connected={connected:true,uxp_ready:true};
  for(const state of [disconnected,waiting,connected]){
    assert.equal(photoshopStartupMessage(ready,state),'');
    assert.equal(photoshopStartupMessage({phase:'already-running',message:'Photoshop 已运行，未重复启动'},state),'');
    for(const phase of ['starting','waiting-uxp','unknown','failed'])
      assert.equal(photoshopStartupMessage({phase,message:'backend message'},state),'backend message');
  }
  assert.equal(photoshopStartupMessage(started,disconnected),'');
  assert.equal(photoshopStartupMessage(started,waiting),started.message);
  assert.equal(photoshopStartupMessage(started,connected),'');
});
