"""Embed the exact local TrueType face and its original hints through Windows FontSub."""
import ctypes
from ctypes import c_ushort, c_ulong, c_void_p, POINTER
import math
from pathlib import Path
import struct

from pypdf.generic import ArrayObject, DecodedStreamObject, DictionaryObject, FloatObject, NameObject, NumberObject, TextStringObject


def subset(face, characters):
    path = Path(face['file'])
    if not path.is_absolute() or not 12 <= path.stat().st_size <= 96 * 1024 * 1024:
        raise ValueError('无法确认本地字体文件')
    data = path.read_bytes()
    codes = (c_ushort * len(characters))(*(ord(ch) for ch in characters))
    # Use system32 explicitly, including from a frozen application.
    fontsub = ctypes.CDLL('fontsub.dll', winmode=0x800)
    crt = ctypes.CDLL('msvcrt.dll', winmode=0x800)
    allocate = fontsub.CreateFontPackage
    allocate.restype = c_ulong
    allocate.argtypes = ([c_void_p, c_ulong, POINTER(c_void_p), POINTER(c_ulong), POINTER(c_ulong)]
                         + [c_ushort] * 6 + [POINTER(c_ushort), c_ushort] + [c_void_p] * 4)
    result = c_void_p()
    capacity, written = c_ulong(), c_ulong()
    flags = 1 | (4 if data.startswith(b'ttcf') else 0)
    error = allocate(data, len(data), ctypes.byref(result), ctypes.byref(capacity), ctypes.byref(written),
                     flags, face['face_index'], 0, 0, 3, 1, codes, len(codes), crt.malloc, crt.realloc, crt.free, None)
    try:
        if error or not result or not 0 < written.value <= min(capacity.value, 16 * 1024 * 1024):
            raise ValueError('Windows 未能生成可核验的中文字体子集')
        return ctypes.string_at(result.value, written.value)
    finally:
        if result:
            crt.free.argtypes = [c_void_p]
            crt.free(result)


def sfnt_tables(data):
    entries = {}
    for i in range(struct.unpack_from('>H', data, 4)[0]):
        tag, _, offset, length = struct.unpack_from('>4sIII', data, 12 + i * 16)
        if offset + length > len(data):
            raise ValueError('字体表越界')
        entries[tag] = data[offset:offset + length]
    return entries


def unicode_glyphs(data, codes):
    raw = sfnt_tables(data)[b'cmap']
    word = lambda buff, at: struct.unpack_from('>H', buff, at)[0]
    for i in range(word(raw, 2)):
        platform, encoding, pos = struct.unpack_from('>HHI', raw, 4 + 8 * i)
        if (platform, encoding) == (3, 1) and word(raw, pos) == 4:
            break
    else:
        raise ValueError('Windows 字体子集没有 BMP Unicode 映射')
    table = raw[pos:]
    count = word(table, 6) // 2
    end = 14
    start = end + count * 2 + 2
    delta = start + count * 2
    ranges = delta + count * 2
    result = {}
    for code in sorted(codes):
        i = next((i for i in range(count) if word(table, end + i * 2) >= code), None)
        if i is None or word(table, start + i * 2) > code:
            raise ValueError('字体子集缺少所选文字')
        offset = word(table, ranges + i * 2)
        shift = word(table, delta + i * 2)
        glyph = code
        if offset:
            glyph = word(table, ranges + i * 2 + offset + 2 * (code - word(table, start + i * 2)))
        result[code] = (glyph + shift) % 65536 if glyph else 0
        if not result[code]:
            raise ValueError('字体子集映射为空字形')
    return result


def pdf_dictionary(**values):
    return DictionaryObject({NameObject('/' + key): value for key, value in values.items()})


def pdf_stream(writer, data, **values):
    stream = DecodedStreamObject()
    stream.set_data(data)
    stream.update(pdf_dictionary(**values))
    return writer._add_object(stream.flate_encode())


def unicode_map(writer, mapping, digits):
    lines = ['/CIDInit /ProcSet findresource begin', '12 dict begin', 'begincmap',
             '/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def',
             '/CMapName /TextObjectUCS def', '/CMapType 2 def', '1 begincodespacerange',
             '<' + '0' * digits + '> <' + 'F' * digits + '>', 'endcodespacerange']
    items = sorted(mapping.items())
    for index in range(0, len(items), 100):
        batch = items[index:index + 100]
        lines += [f'{len(batch)} beginbfchar', *(f'<{code:0{digits}X}> <{ord(ch):04X}>' for code, ch in batch), 'endbfchar']
    lines += ['endcmap', 'CMapName currentdict /CMap defineresource pop', 'end', 'end']
    return pdf_stream(writer, '\n'.join(lines).encode('ascii'))


def verify_embedded_font(font, face, codes):
    physical = subset(face, sorted(chr(int(k)) for k in face['glyphs']))
    new = sfnt_tables(physical)
    child = font['/DescendantFonts'][0].get_object()
    old = sfnt_tables(child['/FontDescriptor']['/FontFile2'].get_data())
    if any(old.get(key) != new.get(key) for key in (b'prep', b'fpgm', b'cvt ', b'gasp')):
        raise ValueError('已安装字体与旧 PDF 的屏幕提示程序不同')
    used = {cid: ch for cid, ch in codes.items() if str(ord(ch)) in face['glyphs']}
    ids = unicode_glyphs(physical, map(ord, used.values()))
    cidmap = child.get('/CIDToGIDMap', '/Identity')
    explicit = None if cidmap == '/Identity' else cidmap.get_object().get_data()

    def outline(tables, gid):
        long = struct.unpack_from('>h', tables[b'head'], 50)[0]
        size = 4 if long else 2
        fmt = '>II' if long else '>HH'
        start, end = struct.unpack_from(fmt, tables[b'loca'], gid * size)
        if not long:
            start *= 2
            end *= 2
        if not 0 <= start <= end <= len(tables[b'glyf']):
            raise ValueError('原字体轮廓范围无效')
        return tables[b'glyf'][start:end]

    for cid, ch in used.items():
        original = cid if explicit is None else struct.unpack_from('>H', explicit, 2 * cid)[0]
        a, b = outline(old, original), outline(new, ids[ord(ch)])
        short, longer = sorted((a, b), key=len)
        if not longer.startswith(short) or len(longer)-len(short)>3 or any(longer[len(short):]):
            raise ValueError('本机字体与原 PDF 的实际 TrueType 字形不同')
    face['verified_subset'] = physical


def embed_truetype(writer, face, original_font):
    chars = sorted(chr(int(code)) for code in face['glyphs'])
    binary = face['verified_subset']
    glyphs = unicode_glyphs(binary, map(ord, chars))
    cids = bytearray((max(glyphs) + 1) * 2)
    widths = ArrayObject()
    for ch in chars:
        code = ord(ch)
        cids[code * 2:code * 2 + 2] = glyphs[code].to_bytes(2, 'big')
        widths.extend([NumberObject(code), ArrayObject([FloatObject(face['glyphs'][str(code)]['width'])])])
    base = NameObject('/PXLIST+' + face['font'])
    h = face['em']
    header = sfnt_tables(binary)[b'head']
    box = [value * 1000 / h for value in struct.unpack_from('>hhhh', header, 36)]
    original_descriptor = original_font['/DescendantFonts'][0].get_object()['/FontDescriptor']
    # Adobe PDF Library uses the original stem weight for glyph antialiasing.
    stem_width = float(original_descriptor.get('/StemV', 80))
    if not math.isfinite(stem_width) or stem_width < 0:
        raise ValueError('历史 TrueType 字体的字干宽度无效')
    descriptor = pdf_dictionary(Type=NameObject('/FontDescriptor'), FontName=base, Flags=NumberObject(4),
        FontBBox=ArrayObject(map(FloatObject, box)), ItalicAngle=NumberObject(0), Ascent=FloatObject(1000 * face['ascent'] / h),
        Descent=FloatObject(-1000 * face['descent'] / h), CapHeight=FloatObject(1000 * face['cap_height'] / h),
        StemV=FloatObject(stem_width), FontFile2=pdf_stream(writer, binary, Length1=NumberObject(len(binary))))
    child = pdf_dictionary(Type=NameObject('/Font'), Subtype=NameObject('/CIDFontType2'), BaseFont=base,
        CIDSystemInfo=pdf_dictionary(Registry=TextStringObject('Adobe'), Ordering=TextStringObject('Identity'), Supplement=NumberObject(0)),
        FontDescriptor=writer._add_object(descriptor), W=widths, CIDToGIDMap=pdf_stream(writer, bytes(cids)))
    root = pdf_dictionary(Type=NameObject('/Font'), Subtype=NameObject('/Type0'), BaseFont=base, Encoding=NameObject('/Identity-H'),
        DescendantFonts=ArrayObject([writer._add_object(child)]), ToUnicode=unicode_map(writer, {ord(ch): ch for ch in chars}, 4))
    return writer._add_object(root)
