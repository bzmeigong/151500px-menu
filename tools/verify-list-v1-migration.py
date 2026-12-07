"""Verify pinned 0.4.290 PSD fixtures offline, or explicitly run their protected maintenance profiles."""
import argparse
import asyncio
import hashlib
import json
import shutil
import sys
import time
from contextlib import nullcontext
from pathlib import Path
from runpy import run_path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from backend.text_list_migration_acceptance import FIXTURES,fixture_source
from backend import text_list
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


def check_snapshot(app,backup,pid):
    if (app.Version!='24.0.1' or app.Documents.Count!=1 or int(backup['pid'])!=pid or
            hashlib.sha256(Path(backup['backup']).read_bytes()).hexdigest().lower()!=backup['sha256'].lower()):
        raise RuntimeError('Current backup or original inventory differs')
    current=app.DoJavaScript("""(function(){
        var d=app.activeDocument,s=stringIDToTypeID,r=new ActionReference();r.putEnumerated(s('historyState'),s('ordinal'),s('targetEnum'));
        var history=executeActionGet(r).getInteger(s('ID'));
        return [d.id,d.activeLayer.id,d.saved,history,d.layers.length].join('|');
    })()""")
    if (current!='|'.join(map(str,[backup['original'],backup['layer'],str(backup['saved']).lower(),backup['history'],backup['layers']]))
            or app.ActiveDocument.Name!=backup['name']):raise RuntimeError('Original no longer matches layered backup')


def verify_visual(directory,detail):
    info=detail['legacy_layout'];dpi=info['dpi']
    for key in ('before','after'):
        src=Path(info[key+'_png']).resolve(strict=True)
        if src.parent!=Path(detail['native_test_files']).resolve(strict=True) or src.name!=key+'.png':
            raise RuntimeError('Appearance artifact does not belong to the completed profile')
        shutil.copyfile(src,directory/(key+'.png'))
    before,after=(line_boxes(directory/(label+'.png')) for label in ('before','after'))
    max_error=max(abs(a-b) for one,two in zip(before,after) for a,b in zip(one,two))
    result={'before':before,'after':after,'dpi':dpi,'max_pixel_delta':max_error,
            'pass':len(before)==len(after) and max_error<=max(1,round(dpi/72))}
    atomic_json(directory/'pixel-compare.json',result)
    if not result['pass']:raise RuntimeError('Migrated line count or ink bounds differ; review both PNGs')


async def live(args,fixtures):
    import win32com.client
    from tornado.httpclient import HTTPRequest
    from tornado.websocket import websocket_connect
    from quiet_ps_session import ResourceLease
    from backend.stability_metrics import host_scope
    from backend.uxp_bridge import UxpTransport
    api=run_path(str(ROOT/'tools/run-quiet-acceptance.py'))
    initial=api['status']();service=initial['service']['pid'];data=Path(initial['data_dir'])
    _,hello=UxpTransport(data/'config.json')._discover()
    pid,_=host_scope()
    app=win32com.client.GetActiveObject('Photoshop.Application.170')
    backup=json.loads(args.backup_receipt.read_bytes())
    def guard():
        s=api['status']()
        _,pulse=UxpTransport(data/'config.json')._discover()
        if (s['version']!=args.version or s['service']['pid']!=service or Path(s['data_dir'])!=data or
                s['photoshop']['uxp_version']!=args.uxp or pulse['session']!=hello['session'] or
                not s['photoshop']['uxp_ready'] or not s['uxp']['matches_builtin'] or s['photoshop']['busy'] or
                s['photoshop']['uxp_recovery']['active'] or s['stability']['active'] or s['stability']['cleanup_available'] or
                s['menu']['visible'] or (data/'uxp-pending.json').exists() or host_scope()[0]!=pid):
            raise RuntimeError('Live Photoshop or pending state changed')
        check_snapshot(app,backup,pid)
    guard()
    from PIL import Image
    Image.init()  # Require the offline comparator before requesting Photoshop work.
    root=args.output.resolve()
    root.mkdir(parents=True,exist_ok=False)
    staged=data/'acceptance-fixtures'/'list-v1'
    staged.mkdir(parents=True,exist_ok=True)
    for dpi,src in fixtures.items():
        dest=staged/FIXTURES[dpi][0]
        if not dest.exists():
            with dest.open('xb') as output:output.write(src.read_bytes())
        fixture_source(dest,dpi)
    for dpi in (72,300):
        guard()
        directory=root/str(dpi);directory.mkdir()
        lease=ResourceLease(pid,directory/'resources.json',seconds=600) if dpi==72 else nullcontext()
        with lease as resource:
            ws=await websocket_connect(HTTPRequest('ws://127.0.0.1:15151/websocket',headers={'Origin':'http://127.0.0.1:15151'}))
            try:
                profile='text-object-list-v1-'+str(dpi)
                state={'phase':'start-submitted','session':hello['session'],'pid':pid,'service':service,'profile':profile,'resend':False}
                atomic_json(directory/'driver.json',state)
                reply=await asyncio.wait_for(api['request'](ws,'stability.start',profile=profile),20)
                state.update(phase='running',run_id=reply['run_id']);atomic_json(directory/'driver.json',state)
                deadline=time.monotonic()+500
                while reply['active']:
                    if time.monotonic()>deadline:raise RuntimeError('Deadline exceeded; inspect original run without resubmission')
                    await asyncio.sleep(.5)
                    reply=await asyncio.wait_for(api['request'](ws,'stability.status'),8)
                    if reply['run_id']!=state['run_id']:raise RuntimeError('Maintenance run changed')
                detail=await asyncio.wait_for(api['request'](ws,'stability.export'),15)
                if detail['run_id']!=state['run_id']:raise RuntimeError('Unexpected exported report')
                atomic_json(directory/'maintenance.json',detail)
                if (detail['phase']!='completed' or detail.get('original_request_pending') or
                        detail['cleanup']!='verified-closed-and-original-restored'):
                    raise RuntimeError('Native migration has not passed; inspect maintenance.json')
                if resource is not None and resource.expired:raise RuntimeError('Low resource lease expired')
            finally:ws.close()
        guard();verify_visual(directory,detail)
        state.update(phase='verified');atomic_json(directory/'driver.json',state)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--fixture-72',required=True,type=Path);p.add_argument('--fixture-300',required=True,type=Path)
    p.add_argument('--live',action='store_true')
    p.add_argument('--version');p.add_argument('--uxp');p.add_argument('--backup-receipt',type=Path);p.add_argument('--output',type=Path)
    args=p.parse_args()
    fixtures={72:args.fixture_72,300:args.fixture_300}
    for dpi,path in fixtures.items():
        model,digest=fixture_source(path,dpi)
        print(json.dumps({'dpi':dpi,'fixture_sha256':FIXTURES[dpi][1],'render_sha256':digest,
              'schema':model['schema'],'paragraphs':len(model['layer']['text']['paragraphStyleRange']),
              'start':text_list.read(model['layer']['xmp'])['start'],'scope':'offline source and embedded PDF'},ensure_ascii=False))
    if args.live:
        if not all((args.version,args.uxp,args.backup_receipt,args.output)):p.error('Live mode requires version, UXP, layered backup receipt and new output directory')
        asyncio.run(live(args,fixtures))

if __name__=='__main__':main()
