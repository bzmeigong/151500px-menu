"""Width-preserving ideograph edits within an otherwise unchanged shaped PDF page."""
from io import BytesIO

from pypdf import PdfReader,PdfWriter
from pypdf.generic import ArrayObject,ByteStringObject,ContentStream,NameObject
from . import text_list


def substitute(data,previous,changed,directory,exe):
    from .legacy_mixed_pdf import directwrite,font_codes,inherited,line_breaks,require
    from .windows_font_subset import embed_truetype,verify_embedded_font
    prior=previous['layer'];updated=changed['layer']
    old=prior['text'];new=updated['text'];before=old['textKey'];after=new['textKey']
    # Preserve the whole shaped stream, including ActualText, bidi order, and
    # mark positioning. Only one independent, width-neutral ideograph may change.
    require(previous['canvas']==changed['canvas'] and text_list.read(prior['xmp'])==text_list.read(updated['xmp']))
    require(len(before)==len(after) and {k:v for k,v in old.items() if k!='textKey'}==
            {k:v for k,v in new.items() if k!='textKey'})
    changes=[i for i,(a,b) in enumerate(zip(before,after)) if a!=b]
    require(len(changes)==1);at=changes[0]
    is_cjk=lambda ch:'\u4e00'<=ch<='\u9fff'
    require(0<at<len(before)-1 and is_cjk(after[at]) and all(is_cjk(c) for c in before[at-1:at+2]))
    left=at-1;right=at+2
    while left>0 and is_cjk(before[left-1]) and at-left<8:left-=1
    while right<len(before) and is_cjk(before[right]) and right-at<9:right+=1
    anchor=before[left:right];wanted=after[left:right]
    require(before.find(anchor)==left and before.find(anchor,left+1)==-1 and line_breaks(anchor)==line_breaks(wanted))
    pos=len(before[:at].encode('utf-16-le'))//2
    run=next(r for r in old['textStyleRange'] if r['from']<=pos<r['to'])
    style=inherited(run['textStyle']);family=style['fontPostScriptName']
    require(not style.get('syntheticBold') and not style.get('syntheticItalic') and style.get('fontAvailable') is not False)
    reader=PdfReader(BytesIO(data),strict=True)
    require(not reader.is_encrypted and len(reader.pages)==1)
    page=reader.pages[0];fonts=page['/Resources']['/Font']
    require(not page.get('/Annots') and not page.get('/AA'))
    names=[k for k,v in fonts.items() if v.get_object().get('/Subtype')=='/Type0' and
           str(v.get_object().get('/BaseFont','')).split('+')[-1].lstrip('/')==family]
    require(len(names)==1);name=names[0];font=fonts[name]
    size,codes,widths,default=font_codes(font);require(size==2)
    # Pair the logical source with one unique run in the actual embedded page;
    # never rewrite shared mappings or text inside an accessible replacement.
    contents=page.get_contents();require(contents is not None and len(contents.get_data())<=4*1024*1024)
    tokens=[];indices=[];selected=None;em=None;scopes=[];graphics=[]
    supported={b'Tf',b'Tm',b'Td',b'Tj',b'TJ',b'BT',b'ET',b'BDC',b'BMC',b'EMC',
               b'q',b'Q',b'cm',b're',b'W',b'W*',b'n',b'rg',b'RG',b'g',b'G',b'gs'}
    for i,(args,op) in enumerate(contents.operations):
        require(op in supported)
        if op==b'q':graphics.append((selected,em))
        elif op==b'Q':require(graphics);selected,em=graphics.pop()
        elif op==b'Tf':selected,em=args
        elif op in (b'BDC',b'BMC'):
            scopes.append((op==b'BDC' and isinstance(args[1],dict) and '/ActualText' in args[1]) or args[0]=='/ReversedChars')
        elif op==b'EMC':require(scopes);scopes.pop()
        elif op in (b'Tj',b'TJ'):
            if selected!=name or any(scopes):
                tokens.append('\0');indices.append(None);continue
            chunks=args[0] if op==b'TJ' else args
            for j,chunk in enumerate(chunks):
                if isinstance(chunk,(int,float)):continue
                raw=chunk.original_bytes if hasattr(chunk,'original_bytes') else bytes(chunk)
                require(len(raw)%size==0)
                for byte in range(0,len(raw),size):
                    code=int.from_bytes(raw[byte:byte+size],'big')
                    tokens.append(codes.get(code,'\0'));indices.append((i,j,byte,code,em))
    require(not scopes and not graphics and len(tokens)<=40000)
    drawn=''.join(tokens);first=drawn.find(anchor)
    require(first>=0 and drawn.find(anchor,first+1)==-1)
    i,j,byte,original,em=indices[first+at-left]
    alternatives=[code for code,ch in codes.items() if ch==after[at]]
    require(len(alternatives)<=1)
    face=directwrite({family:[anchor,wanted]},directory,exe)[family]
    require(face['truetype'] and all(abs(a-b)<.001 for a,b in zip(face['positions'][anchor],face['positions'][wanted],strict=True)))
    verify_embedded_font(font,face,codes)
    writer=PdfWriter(clone_from=reader);output=writer.pages[0];stream=ContentStream(output.get_contents(),writer)
    ops=stream.operations;args,op=ops[i];chunks=args[0] if op==b'TJ' else args
    chunk=chunks[j];raw=chunk.original_bytes if hasattr(chunk,'original_bytes') else bytes(chunk)
    require(int.from_bytes(raw[byte:byte+size],'big')==original)
    if alternatives:
        replacement=alternatives[0]
        require(widths.get(original,default)==widths.get(replacement,default))
        chunks[j]=ByteStringObject(raw[:byte]+replacement.to_bytes(size,'big')+raw[byte+size:])
    else:
        # Keep all other scripts, clusters and text matrices verbatim. The
        # additional face carries the same physical outlines and hint tables.
        cp=ord(after[at]);require(abs(widths.get(original,default)-face['glyphs'][str(cp)]['width'])<.001)
        output_fonts=output['/Resources']['/Font']
        resource=next(NameObject('/LegacyEdit'+str(i)) for i in range(64) if '/LegacyEdit'+str(i) not in output_fonts)
        output_fonts[resource]=embed_truetype(writer,face,font)
        prefix=list(chunks[:j]);suffix=list(chunks[j+1:])
        if byte:prefix.append(ByteStringObject(raw[:byte]))
        if byte+size<len(raw):suffix.insert(0,ByteStringObject(raw[byte+size:]))
        def paint(items):
            if not items:return []
            return [([ArrayObject(items)],b'TJ')] if op==b'TJ' else [(items,b'Tj')]
        ops[i:i+1]=paint(prefix)+[([resource,em],b'Tf'),([ByteStringObject(cp.to_bytes(2,'big'))],b'Tj'),
                                  ([name,em],b'Tf')]+paint(suffix)
    stream.operations=ops;output.replace_contents(stream)
    result=BytesIO();writer.write(result);require(result.tell()<=16777216)
    return result.getvalue()
