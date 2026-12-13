"""Emit the Windows PIPL resource accepted by Photoshop 24."""
import json
from pathlib import Path
from struct import pack
import sys


def pascal(value):
    data = value.encode('ascii')
    return bytes([len(data)]) + data


def property_bytes(key, data, vendor=b'MIB8'):
    padded = data + bytes((-len(data)) % 4)
    return vendor + fourcc(key) + pack('<II', 0, len(padded)) + padded


manifests = json.loads(Path(__file__).with_name('PiPLs.json').read_text('utf-8'))['PiPLs']


def fourcc(value):
    return value.encode('ascii')[::-1]


directory = Path(sys.argv[1])
for manifest, resource in zip(manifests, ('FilterProbe', 'FilterReply')):
    component_version = (
        manifest['ComponentVersionShortNum'] << 16
        | manifest['ComponentVersionMinorRevNum'] << 8
        | manifest['ComponentVersionDotRevNum']
    )
    is_filter = manifest['Kind'] == 'Filter'
    properties = {
        'kind': b'MFB8' if is_filter else b'ZIL8',
        'name': pascal(manifest['Name']),
        'catg': pascal(manifest['Category']),
        'vers': pack('<I', manifest['Version'] << 16 | manifest['SubVersion']),
        'cmpt': pack('<I', component_version) + manifest['ComponentName'].encode('ascii') + b'\0',
        '8664': manifest['CodeEntryPointWin64'].encode('ascii') + b'\0',
    }
    if is_filter:
        terminology = manifest['HasTerminology']
        properties.update({
            'enbl': manifest['EnableInfo'].encode('ascii') + b'\0',
            'mode': bytes([0x10, 0, 0, 0]),
            'hstm': pack('<I4s4sH', 0, fourcc(terminology['ClassID']), fourcc(terminology['EventID']), 128) + b'\0',
        })
    else:
        properties['prst'] = pack('<I', 1)
        if 'HasTerminology' in manifest:
            term = manifest['HasTerminology']
            cls, event = fourcc(term['ClassID']), fourcc(term['EventID'])
            properties['enbl'] = b'true\0'
            properties['hstm'] = pack('<I4s4sH', 0, cls, event, 129) + b'\0'
            (directory/'FilterReply.aete').write_bytes(
                pack('<5H', 1, 1, 0, 0, 1) +
                pascal('Gradient View') + pascal('') + cls + pack('<3H', 1, 1, 1) +
                pascal('Gradient View') + pascal('') + cls + event +
                fourcc('null') + pascal('') + pack('<H', 0) +
                fourcc('#ImR') + pascal('') + pack('<5H', 0xa000, 0, 0, 0, 0)
            )
    encoded = [property_bytes(key, data) for key, data in properties.items()]
    if not is_filter:
        encoded.append(property_bytes('AcpM', pack('<I', 1), b'EBDA'))
    (directory/f'{resource}.pipl').write_bytes(pack('<HII', 1, 0, len(encoded)) + b''.join(encoded))

manifest = manifests[0]
terminology = manifest['HasTerminology']
(directory/'FilterProbe.aete').write_bytes(
    pack('<5H', 1, 1, 0, 0, 1) +
    pascal('151500px Diagnostics') + pascal('') + fourcc('MxTS') + pack('<3H', 0, 0, 1) +
    pascal(manifest['Name']) + pascal('') + fourcc(terminology['ClassID']) + fourcc(terminology['EventID']) +
    fourcc('null') + pascal('') + pack('<H', 0) +
    fourcc('#ImR') + pascal('') + pack('<5H', 0xb000, 0, 0, 0, 0)
)
