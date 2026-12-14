"""Read a published lab angle via Photoshop's synchronous MxGV action.

Only a named, isolated two-layer fixture is accepted. No writes or pulses.
The caller owns setup, request evidence, timeouts, and teardown.
"""
import json


def read_sample(session, fixture, sequence, document, layer, *, begin=False):
    values = (session, fixture, sequence, document, layer)
    if not all(type(x) is int and 0 < x < 2**31 for x in values):
        raise ValueError('invalid probe identity')
    params = dict(labSession=session, labFixture=fixture, labSeq=sequence,
                  labDocument=document, labLayer=layer, labStage=0 if begin else 5,
                  labRefresh=2, labViewOnly=1, labX=0, labY=0)
    return """(function(p) {
    var s=stringIDToTypeID, d=app.activeDocument, label='PX8LI-'+p.labSession+'-'+p.labFixture;
    function verify(){
        if(app.documents.length!==1 || app.activeDocument.id!==p.labDocument ||
           d.name!==label || d.layers.length!==2 || d.activeLayer.id!==p.labLayer ||
           d.activeLayer.name!==label)throw Error('lab target changed');
        var h=new ActionReference();
        h.putEnumerated(s('historyState'),s('ordinal'),s('targetEnum'));
        return executeActionGet(h).getInteger(s('ID'));
    }
    var before=verify(), a=new ActionDescriptor(), k;
    for(k in p)if(p.hasOwnProperty(k))a.putInteger(s(k),p[k]);
    var start=$.hiresTimer, r=executeAction(charIDToTypeID('MxGV'),a,DialogModes.NO);
    var us=$.hiresTimer;
    if(before!==verify())throw Error('lab history changed');
    for(k in p)if(p.hasOwnProperty(k) && r.getInteger(s(k))!==p[k])throw Error('receipt mismatch '+k);
    if(r.getInteger(s('labStep'))!==20 || r.getInteger(s('labError'))!==0)throw Error('bad receipt');
    return [p.labSeq,p.labStage?r.getInteger(s('labSample')):0,
            p.labStage?r.getInteger(s('labAngle100')):0,before,us,
            p.labStage?r.getInteger(s('labNarrow')):0,p.labStage?r.getInteger(s('labTargetUs')):0,
            p.labStage?r.getInteger(s('labReadUs')):0,p.labStage?r.getInteger(s('labBodyUs')):0].join('|');
})(""" + json.dumps(params) + ');'


def read_burst(session, fixture, first_sequence, document, layer, count):
    """One JSX dispatch, one real MxGV event per sample. Never loop on a miss."""
    if type(count) is not int or not 1 <= count <= 12:
        raise ValueError('invalid burst size')
    calls = [read_sample(session, fixture, first_sequence + index, document, layer)
             for index in range(count)]
    return '(function(){var rows=[];\n' + ''.join(
        'rows.push(' + code.rstrip(';') + ');\n' for code in calls
    ) + 'return rows.join(",");})();'
