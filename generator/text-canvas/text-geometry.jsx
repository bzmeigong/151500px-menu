(function(){
    try {
    var d=app.activeDocument,l=d.activeLayer,s=stringIDToTypeID;
    if(l.typename!=='ArtLayer'||l.kind!==LayerKind.TEXT)return '';
    var r=new ActionReference();
    r.putProperty(s('property'),s('textKey'));r.putEnumerated(s('layer'),s('ordinal'),s('targetEnum'));
    var a=executeActionGet(r).getObjectValue(s('textKey')),t=l.textItem,shapes=a.getList(s('textShape'));
    if(shapes.count!==1||typeIDToStringID(a.getEnumerationValue(s('orientation')))!=='horizontal')return '';
    if(a.hasKey(s('warp'))&&typeIDToStringID(a.getObjectValue(s('warp')).getEnumerationValue(s('warpStyle')))!=='warpNone')return '';
    // An axis-aligned canvas editor cannot represent rotated or skewed text,
    // but uniform Ctrl+T scaling can be projected accurately into doc pixels.
    function uniformScale(desc){
        if(!desc.hasKey(s('transform')))return 1;
        var m=desc.getObjectValue(s('transform'));
        var xx=m.getDouble(s('xx')),yy=m.getDouble(s('yy'));
        if(Math.abs(m.getDouble(s('xy')))>=.00001||Math.abs(m.getDouble(s('yx')))>=.00001)return 0;
        if(Math.abs(xx-yy)>=.0001||xx<=.01||yy<=.01)return 0;
        return xx;
    }
    var shape0=shapes.getObjectValue(0);
    var scaleA=uniformScale(a),scaleS=uniformScale(shape0);
    if(scaleA<=0||scaleS<=0)return '';
    var scale=scaleA*scaleS;
    var docW=d.width.as('px'),docH=d.height.as('px');
    var box=t.kind===TextType.PARAGRAPHTEXT;
    var x=0,y=0,w=0,h=0,havePos=false;
    if(a.hasKey(s('textClickPoint'))){
        var click=a.getObjectValue(s('textClickPoint'));
        if(click.hasKey(s('horizontal'))&&click.hasKey(s('vertical'))&&
           click.getUnitDoubleType(s('horizontal'))===s('percentUnit')&&
           click.getUnitDoubleType(s('vertical'))===s('percentUnit')){
            x=click.getUnitDoubleValue(s('horizontal'))*docW/100;
            y=click.getUnitDoubleValue(s('vertical'))*docH/100;
            havePos=true;
        }
    }
    if(!havePos){
        var p=t.position;
        x=p[0].as('px');y=p[1].as('px');
    }
    if(box){
        if(shape0.hasKey(s('bounds'))){
            var b=shape0.getObjectValue(s('bounds'));
            var ptToPx=d.resolution/72;
            function boundPx(key){
                if(b.getType(key)===DescValueType.UNITDOUBLE){
                    var u=b.getUnitDoubleType(key),v=b.getUnitDoubleValue(key);
                    return u===s('pixelsUnit')?v:v*ptToPx;
                }
                return b.getDouble(key)*ptToPx;
            }
            var bl=boundPx(s('left')),bt=boundPx(s('top')),br=boundPx(s('right')),bb=boundPx(s('bottom'));
            w=(br-bl)*scale;h=(bb-bt)*scale;
            if(havePos){x+=bl*scale;y+=bt*scale;}
        }else{
            w=t.width.as('pt')*d.resolution/72*scale;
            h=t.height.as('pt')*d.resolution/72*scale;
        }
    }
    var em=0;
    try {
        var ranges=a.getList(s('textStyleRange'));
        if(ranges.count>0){
            var st=ranges.getObjectValue(0).getObjectValue(s('textStyle'));
            if(st.hasKey(s('size'))){
                var szType=st.getUnitDoubleType(s('size')),szVal=st.getUnitDoubleValue(s('size'));
                em=(szType===s('pixelsUnit')?szVal:szVal*d.resolution/72)*scale;
            }
        }
    }catch(_){}
    if(!(em>0))em=t.size.as('pt')*d.resolution/72*scale;
    var color=t.color.rgb;
    return [box?'box':'point',x,y,box?w:0,box?h:0,em,color.red,color.green,color.blue].join('|');
    }catch(e){return '';}
})()
