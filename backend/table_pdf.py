"""Compose the table in document pixels and emit one transparent vector PDF."""
import atexit
from collections import OrderedDict
import json
import math
from queue import Empty, Queue
import subprocess
from threading import Lock, Thread
from io import BytesIO

from pypdf import PdfWriter
from pypdf.generic import DecodedStreamObject, DictionaryObject, NameObject, RectangleObject

from .paths import ROOT
from .text_object import source



_glyph_lock = Lock()
_glyph_cache = OrderedDict()
_glyph_process = None
_glyph_responses = None


def _receive_glyphs(stream, responses):
    try:
        while line := stream.readline(32 * 1024 * 1024 + 1):
            responses.put(line)
    except OSError:
        pass
    finally:
        responses.put(None)


def close_glyph_worker():
    global _glyph_process, _glyph_responses
    process = _glyph_process
    _glyph_process = _glyph_responses = None
    if process is None:
        return
    try:
        process.stdin.close()
    except OSError:
        pass
    try:
        process.wait(timeout=1)
    except subprocess.TimeoutExpired:
        process.terminate()
        process.wait(timeout=3)
    finally:
        process.stdout.close()


atexit.register(close_glyph_worker)


def _worker_glyphs(tool, cells, family):
    global _glyph_process, _glyph_responses
    if _glyph_process is None or _glyph_process.poll() is not None:
        close_glyph_worker()
        _glyph_process = subprocess.Popen([str(tool), '--table-glyphs-daemon'],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            creationflags=subprocess.CREATE_NO_WINDOW)
        _glyph_responses = Queue()
        Thread(target=_receive_glyphs, args=(_glyph_process.stdout, _glyph_responses),
               name='photoshop-table-glyphs', daemon=True).start()
    payload = {'family': family, 'cells': cells}
    _glyph_process.stdin.write(json.dumps(payload).encode('ascii') + b'\n')
    _glyph_process.stdin.flush()
    line = _glyph_responses.get(timeout=30)
    if line is None or len(line) > 32 * 1024 * 1024:
        raise ValueError('表格字形响应不完整或超出大小限制')
    value = json.loads(line)
    if not isinstance(value, dict) or type(value.get('status')) is not int:
        raise ValueError('表格字形响应格式无效')
    status = value['status']
    if status == 3 and family:
        return None
    if status:
        raise RuntimeError(value.get('message', '表格字形排版失败'))
    outlines = value.get('outlines')
    if not isinstance(outlines, list) or len(outlines) != len(cells):
        raise ValueError('表格字形数与草稿不一致')
    return outlines


def _number(value):
    if not math.isfinite(value):
        raise ValueError('表格坐标无效')
    return f'{value:.6f}'.rstrip('0').rstrip('.') or '0'


def _op(*parts):
    return ' '.join(_number(v) if isinstance(v, (int, float)) else v for v in parts)


def _rect(x, y, w, h, radius):
    r = max(0, min(radius, w / 2, h / 2))
    if not r:
        return _op(x, y, w, h, 're')
    right, bottom, k = x + w, y + h, r * .55228475
    return '\n'.join((_op(x+r, y, 'm', right-r, y, 'l'),
        _op(right-r+k, y, right, y+r-k, right, y+r, 'c', right, bottom-r, 'l'),
        _op(right, bottom-r+k, right-r+k, bottom, right-r, bottom, 'c', x+r, bottom, 'l'),
        _op(x+r-k, bottom, x, bottom-r+k, x, bottom-r, 'c', x, y+r, 'l'),
        _op(x, y+r-k, x+r-k, y, x+r, y, 'c h')))


def _color(rgb):
    return _op(*(v / 255 for v in rgb), 'rg')


def _fit_sides(sides, width, height, fraction):
    top, right, bottom, left = sides
    x = min(1, width*fraction/(left+right)) if left+right else 1
    y = min(1, height*fraction/(top+bottom)) if top+bottom else 1
    return top*y, right*x, bottom*y, left*x


def _cell_insets(style, width, height, density, rule, tags):
    default_margin = min(3*density, width/8, height/8) if tags else 0
    margin = style.get('margin_sides', (style.get('margin', default_margin),)*4)
    top, right, bottom, left = _fit_sides(margin, width, height, .8)
    width, height = width-right-left, height-top-bottom
    cell_rule = min(rule, width/12, height/12) if 'margin' in style or 'margin_sides' in style else rule
    default_padding = min(4*density,width/8,height/8)
    padding = min(style.get('padding',default_padding),width/3,height/3)
    content = (padding,)*4 if 'padding_sides' not in style else _fit_sides(style['padding_sides'],width,height,2/3)
    return (top,right,bottom,left),tuple(max(cell_rule,n) for n in content),cell_rule


def _one_shot_glyphs(tool, cells, text_family):
    try:
        options = ['--text-glyphs', text_family] if text_family else ['--table-glyphs']
        result = subprocess.run([str(tool), *options], input=json.dumps(cells).encode(),
                                capture_output=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
    except subprocess.TimeoutExpired as error:
        raise ValueError('表格排版超时') from error
    except FileNotFoundError as error:
        raise ValueError('缺少表格字形排版组件 ControlHost.exe') from error
    if text_family and result.returncode == 3:
        return None  # The selected physical font cannot render every character.
    if result.returncode:
        raise ValueError('表格字形排版失败 ' + result.stderr.decode('utf-8', 'replace')[:500])
    outlines = [json.loads(row) for row in result.stdout.splitlines()]
    if len(outlines) != len(cells):
        raise ValueError('表格字形数与草稿不一致')
    return outlines


def _glyphs(cells, *, text_family=None):
    if not cells:
        return []
    tool = ROOT / 'native/control/ControlHost.exe'
    if not tool.is_file():
        raise ValueError('缺少表格字形排版组件 ControlHost.exe')
    with _glyph_lock:
        keys = [(text_family, text) for text in cells]
        additions = list(dict.fromkeys(key for key in keys if key not in _glyph_cache))
        found = {key: _glyph_cache[key] for key in keys if key in _glyph_cache}
        if additions:
            missing = [text for _, text in additions]
            try:
                outlines = _worker_glyphs(tool, missing, text_family)
            except (Empty, OSError, ValueError):
                close_glyph_worker()
                outlines = _one_shot_glyphs(tool, missing, text_family)
            except RuntimeError as error:
                raise ValueError(str(error)) from error
            if outlines is None:
                return None
            found.update(zip(additions, outlines))
        for key in keys:
            _glyph_cache[key] = found[key]
            _glyph_cache.move_to_end(key)
        while len(_glyph_cache) > 512:
            _glyph_cache.popitem(last=False)
        return [found[key] for key in keys]


def _visible_cell(value):
    return any(not c.isspace() and c not in '\u200b\u200c\u200d\ufeff' for c in value)


def render(model, path, progress=None):
    source(model)
    rows, canvas = model['table'], model['canvas']
    style = model.get('style', {})
    width, height = canvas['width'], canvas['height']
    density = canvas['resolution'] / 72
    writer = PdfWriter()
    page = writer.add_blank_page(width/density, height/density)
    resources = DictionaryObject()
    page[NameObject('/Resources')] = DictionaryObject({NameObject('/XObject'): resources})
    unique = list(dict.fromkeys(value for row in rows for value in row if _visible_cell(value)))
    forms = {}
    if progress:
        progress('正在生成表格字形')
    family = style.get('font_family')
    outlines = _glyphs(unique, text_family=family) if family else _glyphs(unique)
    if outlines is None:
        raise ValueError('所选表格字体无法生成全部单元格的矢量字形，请选择包含这些字符的字体')
    for i, (value, outline) in enumerate(zip(unique, outlines, strict=True)):
        x, y, w, h = outline['bounds']
        if not all(math.isfinite(v) for v in (x,y,w,h)) or min(w,h)<=0:
            raise ValueError('单元格没有可见的矢量轮廓')
        glyph = DecodedStreamObject()
        glyph.set_data(outline['path'].encode('ascii'))
        glyph = glyph.flate_encode()
        glyph.update({NameObject('/Type'):NameObject('/XObject'),NameObject('/Subtype'):NameObject('/Form'),
                      NameObject('/BBox'):RectangleObject((x-.02,y-.02,x+w+.02,y+h+.02)),
                      NameObject('/Resources'):DictionaryObject()})
        name = NameObject(f'/C{i}')
        resources[name] = writer._add_object(glyph)
        forms[value] = name, x, y, w, h, outline.get('baseline', y+h)

    weights = style.get('weights', [1]*len(rows[0]))
    edges = [0]
    for weight in weights:
        edges.append(edges[-1]+width*weight/sum(weights))
    row_h = height / len(rows)
    rule = min(density, min(b-a for a,b in zip(edges,edges[1:]))/12, row_h/12)
    tags = style.get('mode')=='tags'
    separated = tags or style.get('margin',0)>0 or any(style.get('margin_sides',()))
    radius = style.get('radius',0)
    fill, alternate = style.get('fill'), style.get('alternate_fill')
    ops = [_op(1/density,0,0,-1/density,0,height/density,'cm')]
    def border(x,y,w,h,r,stroke=rule):
        ops.extend([_op(.125,'G',stroke,'w'),_rect(x+stroke/2,y+stroke/2,w-stroke,h-stroke,r-stroke/2)+' S'])
    if not separated:
        outer = min(radius,min(b-a for a,b in zip(edges,edges[1:]))/2,row_h/2)
        if fill:
            ops.extend([_color(fill),_rect(0,0,width,height,outer)+' f'])
        if alternate:
            ops.extend(['q',_rect(0,0,width,height,outer)+' W n',_color(alternate)])
            ops.extend(_op(0,r*row_h,width,row_h,'re f') for r in range(1,len(rows),2))
            ops.append('Q')
        border(0,0,width,height,outer)
        ops.extend(['q',_rect(0,0,width,height,outer)+' W n','.125 g'])
        ops.extend(_op(x-rule/2,0,rule,height,'re f') for x in edges[1:-1])
        ops.extend(_op(0,r*row_h-rule/2,width,rule,'re f') for r in range(1,len(rows)))
        ops.append('Q')
    font_size = style.get('font_size')
    vertical_align = style.get('vertical_align', 'top' if 'padding_sides' in style else 'center')
    nominal_scale = (font_size*density if font_size is not None else min(12*density,row_h*.55))/100
    if forms:
        above = max(b-y for _,_,y,_,_,b in forms.values())
        below = max(y+h-b for _,_,y,_,h,b in forms.values())
        baseline_offset = (above-below)*nominal_scale/2
    else:
        baseline_offset = 0
    for r,row in enumerate(rows):
        for c,value in enumerate(row):
            span = edges[c+1]-edges[c]
            margin, padding, cell_rule = _cell_insets(style, span, row_h, density, rule, tags)
            mt, mr, mb, ml = margin
            x,y,w,h = edges[c]+ml,r*row_h+mt,span-mr-ml,row_h-mt-mb
            pt, pr, pb, pl = padding
            bg = alternate if r%2 and alternate else fill
            if separated and (not tags or value in forms):
                if bg:
                    ops.extend([_color(bg),_rect(x,y,w,h,radius)+' f'])
                border(x,y,w,h,radius,cell_rule)
            if value not in forms:
                continue
            name,gx,gy,gw,gh,baseline = forms[value]
            scale = nominal_scale if font_size is not None else min(12*density,h*.55)/100
            shrink = min(1,(w-pl-pr)/(gw*scale),(h-pt-pb)/(gh*scale))
            if shrink < 1:
                scale *= shrink*.98
            if scale<1e-4:
                raise ValueError('表格单元格过小')
            align = style.get('alignments',['inherit']*len(row))[c]
            if align=='inherit':
                align = model.get('align','left')
            left = pl+(w-pl-pr-gw*scale)/2 if align=='center' else w-pr-gw*scale if align=='right' else pl
            tone = 1 if bg and sum(a*b for a,b in zip(bg,(.299,.587,.114)))<255*.42 else .125
            if vertical_align == 'top':
                top = pt
            elif vertical_align == 'bottom':
                top = h-pb-gh*scale
            else:
                top = pt+(h-pt-pb)/2+baseline_offset+(gy-baseline)*scale
                top = max(pt,min(h-pb-gh*scale,top))
            ink = _color(style['text_color']) if style.get('text_color') is not None else _op(tone,'g')
            ops.append(_op('q',ink,scale,0,0,scale,x+left-gx*scale,y+top-gy*scale,'cm',name,'Do Q'))
        if progress:
            progress(f'表格已排版 {r+1}/{len(rows)} 行')
    content = DecodedStreamObject()
    content.set_data(('\n'.join(ops)+'\n').encode('ascii'))
    page[NameObject('/Contents')] = writer._add_object(content.flate_encode())
    buffer = BytesIO()
    writer.write(buffer)
    if buffer.tell()>16777216:
        raise ValueError('表格 PDF 超出 16 MiB')
    with path.open('xb') as stream:
        stream.write(buffer.getbuffer())
    return path
