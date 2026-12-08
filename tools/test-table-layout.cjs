const assert=require('node:assert/strict');
const createTableTools=require('../uxp/offline-probe/src/table.js');

async function main(){
  const ps={constants:{DocumentMode:{RGB:'rgb'},BitsPerChannelType:{EIGHT:8}}};
  const {prepareTable}=createTableTools(ps,'session',{});
  const doc={width:600,height:400,resolution:144,mode:'rgb',bitsPerChannel:8,colorProfileName:'sRGB IEC61966-2.1'};
  const row={history:81,XMPMetadataAsUTF8:''};
  const cells=[['标题\n第二行','尾部\n'],['甲','乙']];
  const params={cells,layout:{width:210,height:110,align:'center'}};
  const prepared=await prepareTable({request:{},params,row,doc,tableOnly:true});
  assert.equal(prepared.kind,'new-table');
  assert.deepEqual(prepared.source.table,cells);
  assert.deepEqual(prepared.source.canvas,{width:210,height:110,resolution:144,mode:'RGB',depth:8,profile:doc.colorProfileName});
  assert.equal(prepared.anchor_history,81);
  for(const cell of ['A\rB','A\tB','A\0B','A\vB']){
    await assert.rejects(prepareTable({request:{},params:{cells:[[cell]]},row,doc,tableOnly:true}),/表格单元格无效/);
  }
  const astral='😀'.repeat(128);
  const atLimit=Array.from({length:24},()=>Array(12).fill(astral));
  const full=await prepareTable({request:{},params:{cells:atLimit},row,doc,tableOnly:true});
  assert.deepEqual(full.source.table,atLimit);
  for(const bad of [[],[[]],[[astral+'A']],[[false]],[['x'],[]],
      [...atLimit,atLimit[0]],atLimit.map(r=>[...r,'outside'])]){
    await assert.rejects(prepareTable({request:{},params:{cells:bad},row,doc,tableOnly:true}),/表格单元格无效/);
  }

  const legacyCells=atLimit.slice(0,12).map(r=>r.slice(0,8));
  const existingCanvas={width:310,height:260,resolution:144,mode:'RGB',depth:8,profile:doc.colorProfileName};
  const legacySource={schema:3,canvas:existingCanvas,table:legacyCells,align:'right'};
  const objectRender='a'.repeat(64);
  const legacyRow={...row,XMPMetadataAsUTF8:'old-xmp',smartObjectMore:{transform:[0,0,310,0,310,260,0,260]}};
  const updated=await prepareTable({request:{},params:{cells:legacyCells,object_source:legacySource,object_render:objectRender},
    row:legacyRow,doc,existing:true});
  assert.equal(updated.kind,'smart-object');
  assert.equal(updated.before_render,objectRender);
  assert.equal(updated.before_xmp,legacyRow.XMPMetadataAsUTF8);
  assert.deepEqual(updated.transform,legacyRow.smartObjectMore.transform);
  assert.deepEqual(updated.source,legacySource);
  console.log('Table preparation preserves LF source and rejects other control characters');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
