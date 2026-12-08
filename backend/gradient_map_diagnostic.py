"""PendingUxp identity and terminal validation for the private map diagnostic."""

import re


COMMAND = 'gradient.mapDiagnostic'
MIN_UXP = (0, 3, 196)
BINDING = {'document_id', 'fixture_id', 'grant_id', 'history_id', 'layer_id', 'source_layer_id',
           'original_document_id', 'original_history_id', 'original_layer_id'}
EXECUTION_EXIT = {'schema': 1, 'engine': 'uxp-modal', 'exited': True}


def positive(value):
    return type(value) is int and 0 < value < 2**53


def validated_record(value, session):
    if not isinstance(value, dict) or set(value) != {'binding', 'before_hex', 'target'}:
        raise ValueError('Invalid map diagnostic write payload')
    binding, hex_value = value['binding'], value['before_hex']
    if (not isinstance(binding, dict) or set(binding) != BINDING or
            any(not isinstance(binding[key], str) or not re.fullmatch('[0-9a-f]{32}', binding[key])
                for key in ('fixture_id', 'grant_id')) or
            any(not positive(binding[key]) for key in BINDING-{'fixture_id', 'grant_id'}) or
            binding['document_id'] == binding['original_document_id'] or binding['layer_id'] == binding['source_layer_id']):
        raise ValueError('Invalid isolated map binding')
    expected_target = dict(session=session, document_id=binding['document_id'], active_layer_id=binding['layer_id'],
                           layer_ids=[binding['layer_id']])
    target = value['target']
    if (not isinstance(target, dict) or target != expected_target or
            not all(positive(item) for item in (target['document_id'], target['active_layer_id'], *target['layer_ids'])) or
            not isinstance(hex_value, str) or
            re.fullmatch('0003000047636c73[0-9a-f]{312}', hex_value) is None or hex_value[144:148] != '1616' or
            not 0 < int(hex_value[264:272], 16) <= 0x7fffffff):
        raise ValueError('Invalid target or raw classical-map format')
    return {'binding': dict(binding), 'before_hex': hex_value, 'target': expected_target}


def request_record(request):
    value = request.get('gradient_map_write')
    if (request['operation'] != 'set_label' or request.get('command') != COMMAND or
            not isinstance(value, dict) or set(value) != {'binding', 'before_hex'}):
        raise ValueError('Map diagnostic requires the authenticated write channel')
    return validated_record(dict(value, target=request.get('target')), request['session'])


def permit(request, pending):
    record = request_record(request)
    identity = {key: request[key] for key in ('id', 'session', 'operation')}
    if pending is None or any(pending[key] != value for key, value in identity.items()) or pending.get('gradient_map_write') != record:
        raise ValueError('Map diagnostic permit requires a matching durable PendingUxp record')
    return dict(identity, schema=1, command=COMMAND, expires_at_ms=request['expires_at_ms'],
                grant_id=record['binding']['grant_id'], before_hex=record['before_hex'])


def validated_terminal(result, record):
    execution = result.get('execution_exit')
    exited = execution == EXECUTION_EXIT and type(execution['schema']) is int and execution['exited'] is True
    failed = result.get('phase') == 'failed'
    if failed and result.get('not_executed') is True and result.get('result_unknown') is False:
        return result.get('result') is None and (exited or
               result.get('error') == '请求在执行前已过期；未修改 Photoshop')
    proof = result.get('result')
    common = {'verified', 'mode', 'target', 'grant_id', 'before_hex', 'after_hex',
              'before_history', 'after_history', 'before_count', 'after_count'}
    before = record['before_hex']
    if (not isinstance(proof, dict) or not exited or proof.get('verified') is not True or
            set(proof) != (common if failed else common|{'previous_history'}) or
            proof['target'] != record['target'] or proof['grant_id'] != record['binding']['grant_id'] or
            proof['before_hex'] != before or proof['before_history'] != record['binding']['history_id'] or
            not all(positive(proof[key]) for key in ('before_history','after_history','before_count','after_count'))):
        return False
    if failed:
        return (result.get('result_unknown') is False and proof['mode'] == 'rolled-back' and proof['after_hex'] == before and
                proof['after_history'] == proof['before_history'] and proof['after_count'] == proof['before_count'])
    return (proof['mode'] == 'committed' and proof['after_hex'] == before[:144]+'dcdb'+before[148:] and
            proof['after_history'] != proof['before_history'] and positive(proof['previous_history']) and
            proof['previous_history'] == proof['before_history'] and
            proof['after_count'] == proof['before_count']+1)
