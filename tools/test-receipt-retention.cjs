const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const code=process.argv.includes('--baseline')?require('node:child_process').execFileSync('git',['show','HEAD:uxp/offline-probe/main.js'],{encoding:'utf8'}):fs.readFileSync('uxp/offline-probe/main.js','utf8');
const body=code.slice(code.indexOf('async function finishResponse('),code.indexOf('async function updateLayerContext('));
const files=new Map(),deleted=[];
const prefixes=['result-','mask-preview-','mask-preview-status-','preview-progress-','execution-','legacy-prepared-','legacy-result-','legacy-exited-'];
function family(id){
  return [...prefixes.map(p=>p+id+'.json'),...['hash-request','before-hash-request','rollback-hash-request'].map(p=>'text-object-'+p+'-'+id+'.json'),
    ...['hash-response','before-hash-response','rollback-hash-response'].map(p=>'text-object-'+p+'-'+id+'.txt'),
    ...['before-current','rollback'].map(p=>'text-object-'+p+'-'+id+'.pdf')];
}
const folder={async getEntry(name){if(!files.has(name))throw Error('missing');return {async delete(){deleted.push(name);files.delete(name);}};}};
const ctx={record:async(f,n,v)=>{files.set(n,v);},completedReceipts:[],pendingResponse:null,activeExecution:null};
vm.createContext(ctx);vm.runInContext(body+';this.finish=finishResponse;',ctx);
async function complete(id,unknown=false){
  for(const file of family(id))files.set(file,{id});
  await ctx.finish(folder,{id,session:'s',phase:unknown?'failed':'completed',result_unknown:unknown});
}
(async()=>{
  // Original unknown/accepted and previous-session evidence must stay intact.
  await complete('unknown',true);
  for(const file of family('previous-session'))files.set(file,{phase:'accepted'});
  for(let i=0;i<160;i++)await complete(String(i));
  for(let i=0;i<160;i++)for(const file of family(i))
    assert.equal(files.has(file),i>=96,file+' retention');
  for(const id of ['unknown','previous-session'])for(const file of family(id))
    assert.ok(files.has(file),'preserve '+file);
  assert.equal(ctx.completedReceipts.length,64);
  console.log('PASS 160 completions keep 64 receipt families, including progress/exit; unknown/previous-session proof preserved');
})().catch(e=>{console.error(e);process.exitCode=1;});
