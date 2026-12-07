"""Reflow simple historical lists with the actual vector glyphs and spacing embedded in their PDF."""
import math
import re
from io import BytesIO

from pypdf import PdfReader, PdfWriter
from pypdf.generic import ArrayObject, ByteStringObject, ContentStream, DictionaryObject, FloatObject, NameObject, NumberObject

from . import text_list


def _require(condition):
    if not condition:
        raise ValueError('原嵌入 PDF 的列表或字形几何无法完整核验')


def _unicode_map(font):
    _require(font['/Subtype']=='/Type3' and font['/CharProcs'])
    cmap=font['/ToUnicode'].get_data().decode('ascii')
    mapping={}
    for count,kind,body in re.findall(r'(\d+) begin(bfchar|bfrange)\s+(.*?)endbf(?:char|range)',cmap,re.S):
        rows=body.strip().splitlines()
        _require(len(rows)==int(count) and len(rows)<=256)
        for row in rows:
            codes=re.findall(r'<([\da-fA-F]+)>',row)
            _require(len(codes)==(2 if kind=='bfchar' else 3))
            values=[int(s,16) for s in codes]
            start=values[0];end=start if kind=='bfchar' else values[1]
            _require(0<=start<=end<=255 and 0<=values[-1]<=127)
            for code in range(start,end+1):
                _require(code not in mapping)
                mapping[code]=chr(values[-1]+code-start)
    return mapping


def _words_from_runs(page):
    fonts=page['/Resources']['/Font']
    _require(len(fonts)==1 and not page.rotation and page.user_unit==1)
    name=next(iter(fonts));font=fonts[name];cmap=_unicode_map(font)
    content=page.get_contents()
    _require(content is not None and len(content.get_data())<=4*1024*1024 and not page.get('/Annots') and not page.get('/AA'))
    runs=[];prefix=[];style=[];groups=[];selected=None
    scale=None;size=None;x=y=0.0;begun=False;in_text=False;current_group=None
    tagged=False
    for args,op in content.operations:
        if not begun:
            _require(op in (b'q',b'cm',b're',b'W*',b'W',b'n',b'BT'))
            prefix.append((args,op));begun=op==b'BT';in_text=begun
            continue
        if op==b'BDC':
            _require(current_group is None and in_text and args[0]=='/NonStruct')
            current_group=[];groups.append(current_group)
        elif op==b'EMC':
            _require(current_group is not None and current_group)
            current_group=None
        elif op in (b'rg',b'gs',b'g',b'Tf'):
            _require(not tagged)
            style.append((args,op))
            if op==b'Tf':
                _require(args[0]==name)
                size=float(args[1])
        elif op==b'Tm':
            a,b,c,d,x,y=map(float,args)
            _require(a==d and 0<a<=10 and b==c==0 and (scale is None or a==scale))
            scale=a;selected=None
        elif op==b'Td':
            _require(scale is not None)
            x+=float(args[0])*scale;y+=float(args[1])*scale;selected=None
        elif op in (b'TJ',b'Tj'):
            _require(scale and size and current_group is not None)
            tagged=True
            if selected is None:
                selected={'x':x,'y':y,'glyphs':[]}
                runs.append(selected);current_group.append(selected)
            glyphs=selected['glyphs']
            for chunk in (args[0] if op==b'TJ' else args):
                if isinstance(chunk,(float,int)):
                    _require(glyphs)
                    glyphs[-1][1]+=float(chunk)
                else:
                    raw=chunk.original_bytes if hasattr(chunk,'original_bytes') else bytes(chunk)
                    glyphs.extend([[c,0.0] for c in raw])
        elif op==b'ET':
            _require(in_text and current_group is None);in_text=False
        else:
            _require(op==b'Q' and not in_text)
    _require(runs and not in_text and scale and size and len(groups)<=2048)
    advances={c:float(font['/Widths'][c-int(font['/FirstChar'])]) for c in cmap}
    pairs={};symbols={}
    for run in runs:
        glyphs=run['glyphs']
        value=''.join(cmap[c] for c,k in glyphs)
        run['text']=value
        for i,(c,adjust) in enumerate(glyphs):
            ch=value[i]
            _require(symbols.setdefault(ch,c)==c and math.isfinite(adjust))
            if i+1<len(value):
                # The printed advances differ by a few millionths of an em
                # after PDF decimal serialization.
                old=pairs.setdefault(value[i:i+2],adjust)
                _require(abs(old-adjust)<.02)
            else:
                _require(abs(adjust)<.02)
    return groups,prefix+style,scale,size,advances,pairs,symbols


def _list_rows(model):
    raw=model['layer']['text']
    _require(text_list.read(model['layer']['xmp']) is not None and len(raw['textShape'])==1)
    _require(len(raw['textStyleRange'])==1 and raw['textShape'][0]['char']['_value']=='box')
    lines=raw['textKey'].split('\r')
    _require(len(lines)==len(raw['paragraphStyleRange']) and 1<=len(lines)<=1024)
    result=[]
    for line in lines:
        match=re.fullmatch(r'( *)([^\s]+)\t([!-~]+(?: [!-~]+)*)',line)
        _require(match and len(match[1])%4==0)
        result.append((len(match[1])//4,match[2],match[3]))
    return result


def reflow(data,source,changed):
    """Only reuse a page whose original lines, font and spacing can be reconstructed."""
    try:
        return _reflow(data,source,changed)
    except (IndexError,KeyError,TypeError,AttributeError,OverflowError) as error:
        raise ValueError('旧 PDF 的嵌入字体或列表结构不受支持') from error


def _reflow(data,source,changed):
    _require(100<=len(data)<=16*1024*1024 and source['canvas']==changed['canvas'])
    old=source['layer']['text'];new=changed['layer']['text']
    _require({k:v for k,v in old.items() if k not in ('textKey','textStyleRange','paragraphStyleRange')}==
             {k:v for k,v in new.items() if k not in ('textKey','textStyleRange','paragraphStyleRange')})
    old_rows=_list_rows(source);new_rows=_list_rows(changed)
    _require(old['textStyleRange'][0]['textStyle']==new['textStyleRange'][0]['textStyle'])
    paragraph=old['paragraphStyleRange'][0]['paragraphStyle']
    _require(all(r['paragraphStyle']==paragraph for r in old['paragraphStyleRange']+new['paragraphStyleRange']))
    reader=PdfReader(BytesIO(data),strict=True)
    _require(not reader.is_encrypted and len(reader.pages)==1)
    page=reader.pages[0]
    groups,prefix,scale,size,advances,pairs,symbols=_words_from_runs(page)
    _require(len(groups)==2*len(old_rows))
    edge=source['canvas']['width']*old['textClickPoint']['horizontal']['_value']/100
    rect=old['textShape'][0]['bounds']
    _require(all(type(rect[k]) in (int,float) for k in ('right','left')))
    density=72/source['canvas']['resolution']
    canvas_width=source['canvas']['width']*density;canvas_height=source['canvas']['height']*density
    _require(abs(float(page.mediabox.width)-canvas_width)<1 and abs(float(page.mediabox.height)-canvas_height)<1)
    right=(edge+rect['right']-rect['left'])*density
    top=source['canvas']['height']*old['textClickPoint']['vertical']['_value']/100
    bottom=canvas_height-(top+rect['bottom']-rect['top'])*density
    size_points=size*scale
    levels={};markers={};baselines=[];reference=[]
    for index,(level,mark,body) in enumerate(old_rows):
        marked,lines=groups[2*index:2*index+2]
        _require(len(marked)==1 and marked[0]['text']==mark and abs(marked[0]['y']-lines[0]['y'])<.01)
        x=lines[0]['x']
        _require(abs(levels.setdefault(level,x)-x)<.01 and all(abs(row['x']-x)<.01 for row in lines))
        _require(abs(markers.setdefault((level,mark),marked[0]['x'])-marked[0]['x'])<.01)
        row_text=[run['text'].rstrip(' ') for run in lines]
        _require(' '.join(row_text)==body)
        reference.append(row_text);baselines.extend(row['y'] for row in lines)
    _require(len(baselines)>=2)
    step=baselines[0]-baselines[1]
    _require(step>0 and all(abs(a-b-step)<.02 for a,b in zip(baselines,baselines[1:])))

    def encoded(text):
        _require(all(ch in symbols for ch in text))
        arr=ArrayObject();chunk=bytearray();width=0
        for i,ch in enumerate(text):
            # Spaces are separate shaping runs at a break opportunity. A new
            # word may reuse only glyph pairs whose exact spacing was observed.
            pair=text[i:i+2]
            _require(len(pair)==1 or ' ' in pair or pair in pairs)
            adjust=pairs.get(pair,0)
            code=symbols[ch];width+=advances[code]-adjust;chunk.append(code)
            if adjust:
                arr.append(ByteStringObject(bytes(chunk)));chunk.clear();arr.append(FloatObject(adjust))
        if chunk:arr.append(ByteStringObject(bytes(chunk)))
        return arr,width*size_points/1000

    def wrap(level,body):
        _require(level in levels)
        limit=right-levels[level]
        gap=encoded(' ')[1]
        result=[];words=[];width=0
        for word in body.split(' '):
            word_width=encoded(word)[1];_require(word_width<=limit+.01)
            if words:
                around=pairs.get(words[-1][-1]+' ',0)+pairs.get(' '+word[0],0)
                advance=gap+word_width-around*size_points/1000
                if width+advance>limit+.01:
                    result.append(' '.join(words));words=[];width=0
            width=width+advance if words else word_width
            words.append(word)
        return result+[' '.join(words)]

    _require([wrap(level,body) for level,mark,body in old_rows]==reference)
    if old_rows==new_rows:return data
    ops=list(prefix);cursor=baselines[0];group_id=0
    def emit(x,lines):
        nonlocal group_id
        ops.append(([NameObject('/NonStruct'),DictionaryObject({NameObject('/MCID'):NumberObject(group_id)})],b'BDC'))
        for line_index,text in enumerate(lines):
            ops.append(([FloatObject(v) for v in (scale,0,0,scale,x,cursor-line_index*step)],b'Tm'))
            ops.append(([encoded(text)[0]],b'TJ'))
        ops.append(([],b'EMC'));group_id+=1
    for level,mark,body in new_rows:
        _require((level,mark) in markers)
        lines=wrap(level,body)
        _require(cursor-(len(lines)-1)*step>max(0,bottom))
        emit(markers[level,mark],[mark]);emit(levels[level],[s+' ' for s in lines[:-1]]+lines[-1:])
        cursor-=len(lines)*step
    ops.extend([([],b'ET'),([],b'Q')])
    writer=PdfWriter()
    target=writer.add_page(page)
    target.pop('/StructParents',None)
    stream=ContentStream(None,writer);stream.operations=ops
    target.replace_contents(stream)
    out=BytesIO();writer.write(out)
    return out.getvalue()
