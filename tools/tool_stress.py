"""Exercise tool rollover inside a verified, isolated Photoshop test document."""
import json
import time
from pathlib import Path


GAPS = (40, 90, 160)
PAIRS = ('AT', 'TA', 'TV', 'VT', 'AV', 'VA')
TOOLS = {'A': {'pathComponentSelectTool', 'directSelectTool'},
         'T': {'typeCreateOrEditTool', 'typeVerticalCreateOrEditTool'},
         'V': {'moveTool'}}


def exercise(keys, verify_focus, read_tool, output, rounds=1, switch_back=None):
    """Caller owns the document, foreground lease, original tool and CPU restore."""
    failures = []
    with output.open('x', encoding='utf-8') as log:
        def publish(row):
            log.write(json.dumps(row) + '\n')
            log.flush()
            if not row.get('ok'):
                failures.append(row)
                print(row, flush=True)

        def send(event):
            verify_focus()
            if not keys.FOREGROUND_TARGET or keys.foreground_pid() != keys.FOREGROUND_TARGET[1]:
                raise RuntimeError('Photoshop foreground changed')
            keys._send_inputs([event])

        for batch in range(rounds):
            if switch_back:
                switch_back()
            for gap in GAPS:
                for pair in PAIRS:
                    row = dict(batch=batch, gap=gap, pair=pair)
                    try:
                        verify_focus()
                        keys.send('B')
                        time.sleep(.28)
                        row['before'] = read_tool()
                        if row['before'] != 'paintbrushTool':
                            raise RuntimeError('Unexpected baseline tool')
                        down, up = keys.key_events(pair[0])
                        second, release = keys.key_events(pair[1])
                        send(down)
                        start = time.perf_counter()
                        try:
                            time.sleep(gap / 1000)
                            send(second)
                            try:
                                row['gap_ms'] = round((time.perf_counter()-start)*1000, 1)
                                time.sleep(.038)
                                send(up)
                                up = None
                                time.sleep(.058)
                            finally:
                                send(release)
                        finally:
                            if up is not None:
                                send(up)
                        start = time.perf_counter()
                        time.sleep(.27)
                        row['first'] = read_tool()
                        row['read_ms'] = round((time.perf_counter()-start)*1000, 1)
                        expected = TOOLS[pair[1]]
                        if batch or row['first'] not in expected:
                            time.sleep(max(0, .55-(time.perf_counter()-start)))
                            row['settled'] = read_tool()
                        row['ok'] = row['first'] in expected and row.get('settled', row['first']) in expected
                    except Exception as exc:
                        publish(dict(row, error=type(exc).__name__, detail=str(exc)))
                        raise
                    publish(row)
            print('round', batch+1, 'total', (batch+1)*18, 'misses', len(failures), flush=True)
    return failures


def verify_report(path, rounds):
    rows = [json.loads(line) for line in path.read_text('utf-8').splitlines()]
    expected = [(index, gap, pair) for index in range(rounds) for gap in GAPS for pair in PAIRS]
    if rounds < 1 or len(rows) != len(expected):
        raise ValueError(f'{path} incomplete run ({len(rows)} of {len(expected)})')
    for line, (row, spec) in enumerate(zip(rows, expected), 1):
        index, gap, pair = spec
        valid = TOOLS[pair[1]]
        if ((row.get('batch'), row.get('gap'), row.get('pair')) != spec or
                row.get('before') != 'paintbrushTool' or row.get('ok') is not True or
                row.get('first') not in valid or
                ((index or 'settled' in row) and row.get('settled') not in valid)):
            raise ValueError(f'{path} line {line} failed {spec} {row}')
    return len(rows)


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description='Verify complete Photoshop tool-switch logs in recorded order.')
    parser.add_argument('reports', type=Path, nargs='+')
    parser.add_argument('--rounds', type=int, default=3)
    args = parser.parse_args()
    for report in args.reports:
        print(report, verify_report(report, args.rounds), 'passed')
