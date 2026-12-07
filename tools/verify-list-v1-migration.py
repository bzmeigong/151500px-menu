"""Verify pinned 0.4.290 PSD fixtures offline, or explicitly run their protected maintenance profiles."""
import argparse
import asyncio
import hashlib
import json
import os
import uuid
import shutil
import sys
import time
from contextlib import contextmanager
from pathlib import Path
from runpy import run_path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from backend.text_list_migration_acceptance import FIXTURES,PublishedListControl,editor_body_draft,fixture_source
from backend import legacy_mixed_acceptance as mixed_gate
from backend import text_list,text_object
from backend.settings import atomic_json
def line_boxes(path):
    from PIL import Image
    with Image.open(path) as image:
        if 'A' not in image.getbands():raise ValueError('分组排版对照图缺少透明通道')
        alpha=image.getchannel('A').point(lambda opacity:255 if opacity>=32 else 0)
        result=[];start=None
        for y in range(alpha.height+1):
            present=y<alpha.height and alpha.crop((0,y,alpha.width,y+1)).getbbox() is not None
            if present and start is None:start=y
            if not present and start is not None:
                left,_,right,_=alpha.crop((0,start,alpha.width,y)).getbbox()
                result.append([left,start,right,y]);start=None
        if not result:raise ValueError('空的文字排版图')
        return result


PROFILES=[(mode,dpi) for mode in ('low','normal') for dpi in (72,300)]


def outer(action):
    token=os.environ['LIST_V1_OUTER_TOKEN']
    ident=uuid.uuid4().hex
    print(json.dumps({'action':action,'id':ident,'token':token,'pid':int(os.environ['LIST_V1_OUTER_PID'])}),flush=True)
    reply=json.loads(sys.stdin.readline())
    if reply.get('id')!=ident or reply.get('token')!=token or reply.get('ok') is not True:
        raise RuntimeError(reply.get('error','External WinPS response identity mismatch'))
    return reply['data']


def check_snapshot(state,backup,pid):
    if (state['version']!='24.0.1' or state['documents']!=1 or int(backup['pid'])!=pid or
            hashlib.sha256(Path(backup['backup']).read_bytes()).hexdigest().lower()!=backup['sha256'].lower()):
        raise RuntimeError('Current backup or original inventory differs')
    expected='|'.join(map(str,[backup['original'],backup['layer'],str(backup['saved']).lower(),backup['history'],backup['layers']]))
    if state['stamp']!=expected or state['name']!=backup['name']:
        raise RuntimeError('Original no longer matches layered backup')


@contextmanager
def resource_profile(mode,baseline,path,call=outer):
    before=call('resources')
    if before!=baseline or before[1]!=32 or before[0].bit_count()<2:
        raise RuntimeError('Original normal resources changed before profile')
    record={'profile':mode,'original':before,'state':'checking'}
    atomic_json(path,record)
    try:
        active=call('low') if mode=='low' else before
        if mode=='low' and (active[1]!=0x4000 or active[0].bit_count()!=2 or active[0]&before[0]!=active[0]):
            raise RuntimeError('Wrong low resource profile')
        record.update(state='active',active=active);atomic_json(path,record)
        def verify():
            if call('resources')!=active:raise RuntimeError('Resource profile changed before the sample finished')
        yield verify
        verify()
    finally:
        record['state']='restore-requested';atomic_json(path,record)
        final=call('restore') if mode=='low' else call('resources')
        record.update(final=final,state='restored' if final==baseline else 'changed')
        atomic_json(path,record)
        if final!=baseline:raise RuntimeError('Original resources could not be verified')


def visible_differences(first,second):
    from PIL import Image,ImageChops
    with Image.open(first) as left,Image.open(second) as right:
        if left.size!=right.size or 'A' not in left.getbands() or 'A' not in right.getbands():
            raise ValueError('PNG dimensions or alpha channels differ')
        left,right=left.convert('RGBA'),right.convert('RGBA')
        def changed(a,b):
            diff=ImageChops.difference(a,b)
            mask=diff.getchannel(0)
            for channel in diff.split()[1:]:
                mask=ImageChops.lighter(mask,channel)
            return mask.width*mask.height-mask.histogram()[0]
        counts={'alpha':changed(left.getchannel('A'),right.getchannel('A'))}
        for label,color in (('black',0),('white',255)):
            background=Image.new('RGBA',left.size,(color,color,color,255))
            counts[label]=changed(Image.alpha_composite(background,left).convert('RGB'),
                                  Image.alpha_composite(background,right).convert('RGB'))
        return counts


def collect_visual(directory,detail,dpi):
    info=detail.get('legacy_layout') or {}
    owner=detail.get('native_test_files')
    if not owner:return None
    work=Path(owner).resolve(strict=True)
    mixed='-mixed-' in detail.get('profile','')
    labels=('before','expected','after') if mixed else ('before','after')
    for label in labels:
        path=work/(label+'.png')
        if label+'_png' in info and Path(info[label+'_png']).resolve()!=path:
            raise RuntimeError('Appearance artifact belongs to another profile')
        if path.is_file():
            if path.resolve(strict=True).parent!=work:
                raise RuntimeError('Appearance artifact points outside the fixture')
            shutil.copyfile(path,directory/path.name)
    if mixed and not (directory/'before.png').is_file():return None
    paths=[directory/(label+'.png') for label in (('expected','after') if mixed else ('before','after'))]
    if not all(path.exists() for path in paths):return None
    before,after=map(line_boxes,paths)
    max_error=max(abs(a-b) for one,two in zip(before,after) for a,b in zip(one,two))
    counts=visible_differences(*paths)
    result={'before':before,'after':after,'dpi':dpi,'max_pixel_delta':max_error,
            'same_line_geometry':len(before)==len(after) and max_error<=max(1,round(dpi/72)),
            'different_pixels':counts,'visible_identical':not any(counts.values())}
    result['pass']=result['same_line_geometry'] and result['visible_identical']
    if mixed:
        result['reference']='edited-published-pdf'
        result['edit_changed_pixels']=visible_differences(directory/'before.png',paths[0])
        result['pass']=result['pass'] and any(result['edit_changed_pixels'].values())
    atomic_json(directory/'pixel-compare.json',result)
    return result


def evidence_root(output,published_control,prerender=False,mixed=False,native_route=False,editor_edit=False):
    path=output.resolve()
    if editor_edit:return path.with_name(path.name+'-native-editor-edit')
    if native_route:return path.with_name(path.name+'-native-route')
    if mixed:return path.with_name(path.name+'-mixed-edit')
    if prerender:return path.with_name(path.name+'-published-prerender')
    return path.with_name(path.name+'-published-control') if published_control else path


def require_completed(detail):
    if (detail.get('phase')!='completed' or detail.get('original_request_pending') is not False
            or detail.get('read_request_pending') or detail.get('cleanup')!='verified-closed-and-original-restored'):
        raise RuntimeError('Native migration has not passed; inspect maintenance.json')


async def live(args,fixtures):
    from tornado.httpclient import HTTPRequest
    from tornado.websocket import websocket_connect
    from backend.uxp_bridge import UxpTransport
    api=run_path(str(ROOT/'tools/run-quiet-acceptance.py'))
    initial=api['status']();service=initial['service']['pid'];data=Path(initial['data_dir'])
    _,hello=UxpTransport(data/'config.json')._discover()
    pid=int(os.environ['LIST_V1_OUTER_PID'])
    backup=json.loads(args.backup_receipt.read_bytes())
    def guard():
        s=api['status']()
        _,pulse=UxpTransport(data/'config.json')._discover()
        if (s['version']!=args.version or s['service']['pid']!=service or Path(s['data_dir'])!=data or
                s['photoshop']['uxp_version']!=args.uxp or pulse['session']!=hello['session'] or
                not s['photoshop']['uxp_ready'] or not s['uxp']['matches_builtin'] or s['photoshop']['busy'] or
                s['photoshop']['uxp_recovery']['active'] or s['stability']['active'] or s['stability']['cleanup_available'] or
                s['menu']['visible'] or (data/'uxp-pending.json').exists()):
            raise RuntimeError('Live Photoshop or pending state changed')
        check_snapshot(outer('snapshot'),backup,pid)
    guard()
    if args.sample!='undo' and not args.native_editor_edit:
        from PIL import Image
        Image.init()  # Require the offline comparator before requesting appearance work.
    root=evidence_root(args.output,args.published_control,args.published_prerender,args.mixed_edit,args.native_route,args.native_editor_edit)
    root.mkdir(parents=True,exist_ok=False)
    mixed_fixture=args.mixed_edit or args.native_editor_edit
    staged=data/'acceptance-fixtures'/('list-v1-mixed' if mixed_fixture else 'list-v1')
    staged.mkdir(parents=True,exist_ok=True)
    for dpi,src in fixtures.items():
        if mixed_fixture:
            assets=mixed_gate.locked_assets(src,dpi)
            directory=staged/str(dpi);directory.mkdir(exist_ok=True)
            for name,value in assets.items():
                target=directory/name
                if not target.exists():
                    with target.open('xb') as output:output.write(value)
            mixed_gate.locked_assets(staged,dpi)
            continue
        dest=staged/FIXTURES[dpi][0]
        if not dest.exists():
            with dest.open('xb') as output:output.write(src.read_bytes())
        source,prior=fixture_source(dest,dpi)
        if args.published_prerender:
            control=PublishedListControl(ROOT/'tools/fixtures/list-v1',dpi,source,prior)
            output=staged/f'published-{dpi}.pdf'
            if not output.exists():control.write(output,source,prior)
            PublishedListControl(staged,dpi,source,prior)
    baseline=outer('resources')
    timings=[]
    samples=('undo',) if args.native_editor_edit else (args.sample,) if args.sample else ('undo','appearance')
    matrix=((mode,dpi,sample) for mode,dpi in PROFILES if dpi in fixtures for sample in samples)
    for mode,dpi,sample in matrix:
        guard()
        directory=root/mode/str(dpi)/sample;directory.mkdir(parents=True)
        with resource_profile(mode,baseline,directory/'resources.json') as verify_resources:
            ws=await websocket_connect(HTTPRequest('ws://127.0.0.1:15151/websocket',headers={'Origin':'http://127.0.0.1:15151'}))
            try:
                guard();verify_resources()
                started=time.monotonic()
                prefix='text-object-list-v1-'
                profile=prefix+('editor-native-' if args.native_editor_edit else 'native-' if args.native_route else 'mixed-' if args.mixed_edit else
                                'prerender-' if args.published_prerender else 'control-' if args.published_control else '')
                profile+=('appearance-' if sample=='appearance' else '')+str(dpi)
                state={'phase':'start-submitted','request_id':uuid.uuid4().hex,'session':hello['session'],'pid':pid,'service':service,'profile':profile,'resources':mode,'dpi':dpi,'resend':False}
                atomic_json(directory/'driver.json',state)
                reply=await asyncio.wait_for(api['request'](ws,'stability.start',_request_id=state['request_id'],profile=profile),20)
                state.update(phase='running',run_id=reply['run_id']);atomic_json(directory/'driver.json',state)
                deadline=time.monotonic()+500
                while reply['active']:
                    if time.monotonic()>deadline:raise RuntimeError('Deadline exceeded; inspect original run without resubmission')
                    await asyncio.sleep(.5);verify_resources()
                    reply=await asyncio.wait_for(api['request'](ws,'stability.status'),8)
                    if reply['run_id']!=state['run_id']:raise RuntimeError('Maintenance run changed')
                detail=await asyncio.wait_for(api['request'](ws,'stability.export'),15)
                if detail['run_id']!=state['run_id']:raise RuntimeError('Unexpected exported report')
                atomic_json(directory/'maintenance.json',detail)
                elapsed=round((time.monotonic()-started)*1000)
                state.update(phase='report-received',reported_phase=detail.get('phase'),elapsed_ms=elapsed)
                atomic_json(directory/'driver.json',state)
                if detail.get('profile')!=profile:raise RuntimeError('Unexpected exported profile')
                trace={key:value for key,value in detail.items() if key.startswith('legacy_') or
                       key in ('run_id','profile','phase','error','native_request','original_request_pending')}
                atomic_json(directory/(sample+'-trace.json'),trace)
            finally:ws.close()
        comparison=collect_visual(directory,detail,dpi) if sample=='appearance' else None
        require_completed(detail)
        info=detail.get('legacy_sample',{})
        if (info.get('purpose')!=sample or info.get('dpi')!=dpi or info.get('input_sha256')!=(mixed_gate.HOST_FIXTURES[dpi][0] if mixed_fixture else FIXTURES[dpi][1])
                or info.get('session')!=hello['session'] or not info.get('task_id')):
            raise RuntimeError('Maintenance sample belongs to a different request or fixture')
        if args.mixed_edit and (info.get('expected_pdf')!=mixed_gate.DIGESTS[dpi][3] or
                detail.get('legacy_source_comparison',{}).get('edited_source_verified') is not True):
            raise RuntimeError('Missing mixed-style source or reference verification')
        if args.native_route or args.native_editor_edit:
            exported=detail.get('legacy_source_comparison',{})
            mode='native-editor' if args.native_editor_edit else 'native-only'
            if (exported.get('mode'),exported.get('route'),exported.get('before_schema'),
                    exported.get('after_schema'))!=(mode,'native-list-v1',2,1):
                raise RuntimeError('Missing native-only legacy source migration proof')
            if args.native_editor_edit and (info.get('edit_method')!='TextTools.apply' or
                    exported.get('edited_source_verified') is not True):
                raise RuntimeError('Missing the verified old-list editor body edit')
        if sample=='appearance':
            if comparison is None or not comparison['pass']:
                raise RuntimeError('Source and updated appearance differ or are missing; review the two PNGs')
        elif detail.get('legacy_single_undo',{}).get('one_undo') is not True:
            raise RuntimeError('Missing native single-undo receipt')
        guard()
        state.update(phase='verified',elapsed_ms=elapsed);atomic_json(directory/'driver.json',state)
        timings.append({'profile':mode,'dpi':dpi,'sample':sample,'document_id':info['document_id'],'task_id':info['task_id'],'elapsed_ms':elapsed,'directory':str(directory)})
        atomic_json(root/'timings.json',timings)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--fixture-72',type=Path);p.add_argument('--fixture-300',type=Path)
    p.add_argument('--live',action='store_true')
    p.add_argument('--dpi',type=int,choices=(72,300))
    p.add_argument('--sample',choices=('undo','appearance'),help='Run one independent evidence sample (default: both)')
    modes=p.add_mutually_exclusive_group()
    modes.add_argument('--mixed-edit',action='store_true',help='Use the pinned synthetic mixed Chinese/list-v1 edit samples')
    modes.add_argument('--native-route',action='store_true',help='Require the normal native writer without Edge fallback')
    modes.add_argument('--native-editor-edit',action='store_true',
                       help='Run one pinned CJK body edit through TextTools.apply and verify Undo')
    modes.add_argument('--published-prerender',action='store_true',help='Use the two pinned published PDF samples')
    modes.add_argument('--published-control',action='store_true',
                   help='Use the published schema 2 update and save evidence in OUTPUT-published-control')
    p.add_argument('--version');p.add_argument('--uxp');p.add_argument('--backup-receipt',type=Path);p.add_argument('--output',type=Path)
    args=p.parse_args()
    fixtures={72:args.fixture_72,300:args.fixture_300}
    if args.dpi:fixtures={args.dpi:fixtures[args.dpi]}
    if args.native_editor_edit and args.sample not in (None,'undo'):
        p.error('--native-editor-edit holds the independent Undo sample only')
    for dpi,path in fixtures.items():
        if args.mixed_edit or args.native_editor_edit:
            if path:p.error('This profile uses only the packaged synthetic fixture')
            path=ROOT/'tools/fixtures/list-v1-mixed';fixtures[dpi]=path
            assets=mixed_gate.locked_assets(path,dpi)
            model=json.loads(assets['source.json']);expected=json.loads(assets['expected.json'])
            if args.native_editor_edit:
                evidence={'scope':'offline pinned editor-body edit','expected_text':editor_body_draft(model)}
            else:
                edit=mixed_gate.edit_parameters(model,'offline')
                if edit['value']!=expected['layer']['text']['textKey']:raise ValueError('Fixed mixed edit mismatch')
                evidence={'scope':'offline synthetic mixed source and published PDF','published_reference':mixed_gate.DIGESTS[dpi][3]}
            print(json.dumps({'dpi':dpi,'fixture_sha256':mixed_gate.HOST_FIXTURES[dpi][0],**evidence}),
                file=sys.stderr if args.live else sys.stdout)
            continue
        if not path:p.error('Supply the pinned historical PSD for each selected resolution')
        model,digest=fixture_source(path,dpi)
        info={}
        if args.published_prerender:
            control=PublishedListControl(ROOT/'tools/fixtures/list-v1',dpi,model,digest)
            info={'profile':'published-prerender','locked_input_sha256':hashlib.sha256(control.pdf).hexdigest(),
                  'canonical_source_sha256':hashlib.sha256(text_object.source(model)).hexdigest()}
        print(json.dumps({**info,'dpi':dpi,'fixture_sha256':FIXTURES[dpi][1],'render_sha256':digest,
              'schema':model['schema'],'paragraphs':len(model['layer']['text']['paragraphStyleRange']),
              'start':text_list.read(model['layer']['xmp'])['start'],'scope':'offline source and embedded PDF'},ensure_ascii=False),file=sys.stderr if args.live else sys.stdout)
    if args.live:
        if not all((args.version,args.uxp,args.backup_receipt,args.output)):p.error('Live mode requires version, UXP, layered backup receipt and new output directory')
        if not os.environ.get('LIST_V1_OUTER_TOKEN'):p.error('Run tools/run-list-v1-migration.ps1 from system Windows PowerShell -STA for live tests')
        asyncio.run(live(args,fixtures))

if __name__=='__main__':main()
