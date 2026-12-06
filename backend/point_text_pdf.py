"""Compose simple horizontal point type in its original document coordinates."""
import math
import re
from io import BytesIO

from pypdf import PdfWriter
from pypdf.generic import DecodedStreamObject, NameObject

from .table_pdf import _color, _glyphs, _op
from .text_object import page_bounds


# PostScript names of regular Windows faces. The shaper additionally checks the
# installed physical family and character map before returning any geometry.
FAMILIES = {'MicrosoftYaHei': 'Microsoft YaHei', 'SimSun': 'SimSun', 'SimHei': 'SimHei',
            'ArialMT': 'Arial', 'Calibri': 'Calibri', 'TimesNewRomanPSMT': 'Times New Roman'}


def _value(mapping, key):
    field = mapping.get(key)
    return field.get('_value') if isinstance(field, dict) else field


def _pixels(field, density):
    if isinstance(field, dict) and field.get('_unit') in ('pixelsUnit', 'pointsUnit'):
        size = field.get('_value')
        if type(size) in (int, float):
            return size * (density if field['_unit'] == 'pointsUnit' else 1)
    return 0


def _uniform(raw, key):
    runs = []
    for row in raw[key+'Range']:
        layers = []
        style = row[key]
        while isinstance(style, dict):
            layers.append(style)
            style = style.get('baseParentStyle')
        if style is not None:
            return {}
        merged = {}
        for parent in reversed(layers):
            merged.update(parent)
        merged.pop('baseParentStyle', None)
        runs.append(merged)
    return runs[0] if all(run == runs[0] for run in runs) else {}


def _identity(transform):
    return isinstance(transform, dict) and all(
        transform.get(k, v) == v for k, v in dict(xx=1, yy=1, xy=0, yx=0, tx=0, ty=0).items())


def layout(model):
    canvas = model['canvas']
    if model['schema'] != 1 or (canvas['mode'], canvas['depth'], canvas['profile']) != ('RGB', 8, 'sRGB IEC61966-2.1'):
        return None
    raw = model['layer']['text']
    lines = raw['textKey'].split('\r')
    # Use the Photoshop compositor for complex scripts, bidi, IVS, emoji and
    # fallback fonts until the installed shaper can reproduce their metrics.
    if (len(lines) > 96 or not any(line.strip() for line in lines) or
            any(len(line) > 2048 or not re.fullmatch(r'[ -~\u3000-\u303f\u3400-\u9fff\uff01-\uff60]*', line) for line in lines)):
        return None
    shapes = raw.get('textShape', [])
    if (not isinstance(shapes, list) or len(shapes) != 1 or not isinstance(shapes[0], dict) or
            _value(shapes[0], 'char') != 'paint' or _value(raw, 'orientation') != 'horizontal' or
            _value(shapes[0], 'orientation') not in (None, 'horizontal') or
            _value(raw, 'textGridding') not in (None, 'none') or
            not _identity(shapes[0].get('transform', {})) or not _identity(raw.get('transform', {})) or
            any(shapes[0].get('base', {}).get(k, 0) for k in ('horizontal', 'vertical')) or
            raw.get('kerningRange') or _value(raw.get('warp', {}), 'warpStyle') not in (None, 'warpNone')):
        return None
    style, paragraph = _uniform(raw, 'textStyle'), _uniform(raw, 'paragraphStyle')
    family = FAMILIES.get(style.get('fontPostScriptName'))
    if not family or style.get('fontAvailable') is not True or style.get('fill') is not True:
        return None
    disabled = (
            'stroke', 'syntheticBold', 'syntheticItalic', 'italics', 'tracking', 'baselineShift', 'characterRotation',
            'ruby', 'enableWariChu', 'mojiZume', 'jiDori', 'stylisticSets', 'swash', 'fractions', 'kana',
            'connectionForms', 'alternateLigatures', 'altligature', 'contextualLigatures', 'stylisticAlternates',
            'oldStyle', 'ordinals', 'ornaments', 'proportionalMetrics', 'titling', 'justificationAlternates',
            'diacXOffset', 'diacYOffset', 'tcyLeftRight', 'tcyUpDown')
    if any(_value(style, key) for key in disabled):
        return None
    expected = dict(horizontalScale=100, verticalScale=100, baseline='normal', fontCaps='normal',
                    otbaseline='normal', figureStyle='normal', strikethrough='strikethroughOff',
                    underline='underlineOff', autoKern='metricsKern', leftAki=-1, rightAki=-1,
                    dirOverride='dirOverrideDefault', japaneseAlternate='defaultForm', ligature=True)
    if any(_value(style, key) != val for key, val in expected.items()):
        return None
    # Future host typography fields require the original compositor until their
    # effect is understood. Stroke/warichu attributes here are inert because the
    # corresponding features have already been checked above.
    other = set('''_obj autoLeading baselineDirection color diacVPos digitSet fill fillFirst fillOverPrint
        fontAvailable fontName fontPostScriptName fontScript fontStyleName fontTechnology gridAlignment
        impliedBaselineShift impliedFontSize kashidas leading lineCap lineDashoffset lineJoin lineWidth
        markYDistFromBaseline miterLimit noBreak size strokeColor strokeOverPrint styleSheetHasParent
        textLanguage underlineOffset wariChuCount wariChuJustification wariChuLineGap wariChuOrphan
        wariChuScale wariChuWidow'''.split())
    if style.keys() - other - expected.keys() - set(disabled):
        return None
    align = _value(paragraph, 'align')
    if (align not in ('left', 'center', 'right') or _value(paragraph, 'directionType') != 'dirLeftToRight' or
            any(_value(paragraph, k) for k in ('firstLineIndent','startIndent','endIndent','spaceBefore','spaceAfter','hangingRoman'))):
        return None
    point = raw.get('textClickPoint', {})
    if any(point.get(k, {}).get('_unit') != 'percentUnit' for k in ('horizontal', 'vertical')):
        return None
    density = canvas['resolution']/72
    size = _pixels(style.get('size'), density)
    leading = (size * paragraph.get('autoLeadingPercentage', 0) if style.get('autoLeading')
               else _pixels(style.get('leading'), density))
    color = style.get('color', {})
    rgb = [color.get(k) for k in ('red', 'grain', 'blue')]
    if (size <= 0 or len(lines) > 1 and leading <= 0 or color.get('_obj') != 'RGBColor' or
            any(type(v) not in (int, float) or not 0 <= v <= 255.001 for v in rgb)):
        return None
    return (lines, family, size/100, leading, align, rgb,
            canvas['width']*_value(point, 'horizontal')/100, canvas['height']*_value(point, 'vertical')/100)


def render(model, plan, path, previous=None, progress=None):
    lines, family, scale, leading, align, rgb, x, y = plan
    unique = list(dict.fromkeys(line for line in lines if line.strip()))
    if progress:
        progress('正在生成文字轮廓')
    outlines = _glyphs(unique, text_family=family)
    if outlines is None:
        return None
    glyphs = dict(zip(unique, outlines, strict=True))
    ink, commands = [], [_color(rgb)]
    for index, line in enumerate(lines):
        if line in glyphs:
            shape = glyphs[line]
            gx, gy, width, height = shape['bounds']
            dx = x - shape['advance']*scale*{'left': 0, 'center': .5, 'right': 1}[align]
            dy = y + index*leading - shape['baseline']*scale
            ink.append((dx+gx*scale, dy+gy*scale, dx+(gx+width)*scale, dy+(gy+height)*scale))
            commands.extend((_op('q',scale,0,0,scale,dx,dy,'cm'),shape['path'],'Q'))
        if progress:
            progress(f'文字已排版 {index+1}/{len(lines)} 行')
    canvas = model['canvas']
    left, top, right, bottom = bounds = [max(0,math.floor(min(v[0] for v in ink))-2),
        max(0,math.floor(min(v[1] for v in ink))-2), min(round(canvas['width']),math.ceil(max(v[2] for v in ink))+2),
        min(round(canvas['height']),math.ceil(max(v[3] for v in ink))+2)]
    if right-left < 2 or bottom-top < 2:
        return None
    if previous and previous[0]<=left and previous[1]<=top and previous[2]>=right and previous[3]>=bottom:
        left, top, right, bottom = bounds = previous
    page_bounds(bounds, canvas)
    density = canvas['resolution']/72
    commands.insert(0,_op(1/density,0,0,-1/density,-left/density,bottom/density,'cm'))
    writer = PdfWriter()
    page = writer.add_blank_page((right-left)/density,(bottom-top)/density)
    content = DecodedStreamObject()
    content.set_data('\n'.join(commands).encode('ascii'))
    page[NameObject('/Contents')] = writer._add_object(content.flate_encode())
    buffer = BytesIO()
    writer.write(buffer)
    if buffer.tell() > 16777216:
        return None
    with path.open('xb') as output:
        output.write(buffer.getbuffer())
    return bounds
