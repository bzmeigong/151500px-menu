"""Persist view preferences without serializing any document or draft."""

from .settings import atomic_json
import json


DEFAULTS={'background':0,'rgb':[1.0,1.0,1.0],'zoom':1.0,'scope':0}


def new_text_style(value):
    if not isinstance(value,dict) or set(value)-{'font','family','size'}:
        raise ValueError('新建文字样式无效')
    for field,limit in (('font',200),('family',160)):
        if field in value and (not isinstance(value[field],str) or not 1<=len(value[field])<=limit or
                               any(ord(c)<32 for c in value[field])):
            raise ValueError('新建文字字体无效')
    if 'family' in value and 'font' not in value:
        raise ValueError('新建文字缺少字体名称')
    if 'size' in value and (type(value['size']) not in (int,float) or not .01<=value['size']<=1296):
        raise ValueError('新建文字字号无效')
    return dict(value)


def validate(value):
    if (not isinstance(value,dict) or set(value)-{'new_text_style'}!=set(DEFAULTS) or
            type(value['background']) is not int or not 0<=value['background']<=2 or
            type(value['scope']) is not int or not 0<=value['scope']<=3 or
            type(value['zoom']) not in (int,float) or not .25<=value['zoom']<=8 or
            not isinstance(value['rgb'],list) or len(value['rgb'])!=3 or
            any(type(channel) not in (int,float) or not 0<=channel<=1 for channel in value['rgb'])):
        raise ValueError('排版视图设置无效')
    result={**value,'rgb':list(value['rgb'])}
    if 'new_text_style' in value:result['new_text_style']=new_text_style(value['new_text_style'])
    return result


def load(path):
    try:
        value=json.loads(path.read_text('utf-8'))
        try:return validate(value)
        except ValueError:
            if not isinstance(value,dict) or 'new_text_style' not in value:raise
            return validate({key:item for key,item in value.items() if key!='new_text_style'})
    except (OSError,ValueError):return validate(DEFAULTS)


def save(path,value):
    preferences=validate(DEFAULTS if value is None else value)
    if 'new_text_style' not in preferences:
        previous=load(path).get('new_text_style')
        if previous:preferences['new_text_style']=previous
    atomic_json(path,preferences)
    return preferences


def validate_style(entry):
    from .text_tools import CHARACTER_STYLES,PARAGRAPH_STYLES,typography
    if not isinstance(entry,dict) or set(entry)!={'kind','values'} or entry['kind'] not in ('character','paragraph'):
        raise ValueError('排版预设格式无效')
    values=typography(entry['values'])
    fields=CHARACTER_STYLES if entry['kind']=='character' else PARAGRAPH_STYLES
    if set(values)-set(fields):raise ValueError('排版预设包含其他范围的属性')
    return {'kind':entry['kind'],'values':values}


def load_styles(path):
    try:
        raw=json.loads(path.read_text('utf-8'))
        if not isinstance(raw,dict) or len(raw)>64:raise ValueError('排版预设超出上限')
        return {name:validate_style(entry) for name,entry in raw.items()
                if 1<=len(name)<=48 and not any(ord(c)<32 for c in name)}
    except (OSError,ValueError):return {}


def save_style(path,name,entry):
    if not isinstance(name,str) or not 1<=len(name.strip())<=48 or any(ord(c)<32 for c in name):
        raise ValueError('请输入 1 至 48 个字符的样式名称')
    styles=load_styles(path)
    name=name.strip()
    if name not in styles and len(styles)>=64:raise ValueError('排版预设最多可保存 64 个')
    styles[name]=validate_style(entry)
    atomic_json(path,styles)
    return styles
