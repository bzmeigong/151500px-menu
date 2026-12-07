"""Compare the old WPF and DirectWrite outline engines in an isolated folder."""
import argparse
from hashlib import file_digest
import json
from pathlib import Path
import re
import struct
from queue import Empty, Queue
from statistics import median
import subprocess
from threading import Thread
from time import perf_counter
import zlib

from pypdf import PdfReader, PdfWriter
from pypdf.generic import DecodedStreamObject, NameObject


SAMPLES = {
    'latin-kerning': ['AVATAR  office', 'WAVE 14  (123.45)'],
    'cjk-punctuation': ['中英文，表格（123）', '《中文》：標點。'],
    'cjk-extension': ['𠀀和㐀'],
    'line-breaks': ['AV\r\n中英文，\r\n第三行'],
}


def decode(raw):
    value = json.loads(raw)
    if value['status'] != 0:
        raise ValueError(value.get('message', 'Outline engine declined the sample'))
    return value['outlines']


def collect(exe, daemon, single, cells, wpf, attempts):
    request = {'family': None, 'cells': cells}
    start = perf_counter()
    cold = subprocess.run([str(exe), single], input=json.dumps(cells if wpf else request).encode('ascii')+b'\n',
                          capture_output=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
    cold_ms = (perf_counter()-start)*1000
    if cold.returncode:
        raise ValueError(cold.stderr.decode('utf-8', 'replace')[:500] or f'Glyph host exited with {cold.returncode}')
    reference = [json.loads(line) for line in cold.stdout.splitlines()] if wpf else decode(cold.stdout)
    times = []
    with subprocess.Popen([str(exe), daemon], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW) as process:
        results = Queue()
        def read_lines():
            for line in process.stdout:
                results.put(line)
            results.put(None)
        Thread(target=read_lines, daemon=True).start()
        try:
            for _ in range(attempts+1):
                start = perf_counter()
                process.stdin.write(json.dumps(request).encode('ascii')+b'\n')
                process.stdin.flush()
                reply = results.get(timeout=15)
                if not reply or decode(reply) != reference:
                    raise ValueError('Warm outlines differ from the cold response')
                times.append((perf_counter()-start)*1000)
        finally:
            process.stdin.close()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.terminate()
                process.wait(timeout=3)
    return reference, {'cold_ms': cold_ms, 'daemon_first_ms':times[0], 'warm_ms': times[1:],
                       'warm_median_ms':median(times[1:]),
                       'outline_bytes':sum(len(record['path']) for record in reference)}


def page_size(outlines):
    width = max(row['bounds'][0]+row['bounds'][2] for records in outlines for row in records)
    height = max(row['bounds'][1]+row['bounds'][3] for records in outlines for row in records)
    return max(220, round(width*.50+80)), max(120, round(height*.50+70))


def sample_pdf(path, outlines, width, row_height):
    height = row_height*len(outlines)
    writer = PdfWriter()
    page = writer.add_blank_page(width, height)
    commands = []
    for i, row in enumerate(outlines):
        # Anchor both engines to the same line baseline on the comparison page.
        baseline = round(row_height*.74)
        y = height - i*row_height - baseline + row['baseline']*.5
        commands.extend((f'q .5 0 0 -.5 36 {y:.6f} cm', row['path'], 'Q'))
    content = DecodedStreamObject()
    content.set_data('\n'.join(commands).encode('ascii'))
    page[NameObject('/Contents')] = writer._add_object(content.flate_encode())
    with path.open('xb') as stream:
        writer.write(stream)
    if len(PdfReader(path).pages) != 1:
        raise ValueError('Comparison PDF has an unexpected page count')
    return path.stat().st_size


def image(poppler, pdf, dpi):
    rendered = subprocess.run([poppler, '-gray', '-singlefile', '-r', str(dpi), str(pdf)],
                               check=True, timeout=15, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
    match = re.match(rb'P5\s+(\d+)\s+(\d+)\s+255(?:\r\n|\n)', rendered.stdout)
    if match is None:
        raise ValueError('Unexpected grayscale raster header')
    width, height = map(int,match.groups())
    pixels = rendered.stdout[match.end():]
    if len(pixels) != width*height:
        raise ValueError('Incomplete grayscale raster')
    write_png(pdf.with_suffix('.png'),width,height,pixels)
    return width, height, pixels


def write_png(path, width, height, pixels):
    def chunk(kind, data):
        return struct.pack('>I', len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    header = struct.pack('>2I5B',width,height,8,0,0,0,0)
    rows = b''.join(b'\0'+pixels[i:i+width] for i in range(0,len(pixels),width))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',header)+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))


def sha256(path):
    with path.open('rb') as source:
        return file_digest(source,'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--wpf', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--pdftoppm', default='pdftoppm.exe')
    parser.add_argument('--dpi', type=int, choices=(72,144,300), default=144)
    parser.add_argument('--attempts', type=int, default=5, choices=range(1,21))
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    report = {'native_sha256':sha256(args.native), 'wpf_sha256':sha256(args.wpf), 'dpi':args.dpi, 'samples':{}}
    for name, cells in SAMPLES.items():
        result = {'cells':cells}
        report['samples'][name] = result
        outlines = {}
        for label, exe, mode, single in [
                ('wpf',args.wpf,'--table-glyphs-daemon','--table-glyphs'),
                ('directwrite',args.native,'--glyph-outlines-daemon','--glyph-outlines')]:
            try:
                outlines[label], result[label] = collect(exe, mode, single, cells, label=='wpf', args.attempts)
            except (Empty,ValueError,OSError,subprocess.SubprocessError) as error:
                result[label] = {'error':str(error)}
        if len(outlines) != 2:
            continue
        pair = [outlines[label] for label in ('wpf','directwrite')]
        result['metrics'] = [{label:{key:record[key] for key in ('bounds','advance','baseline')}
                              for label, record in zip(('wpf','directwrite'), rows, strict=True)}
                             for rows in zip(*pair,strict=True)]
        width, height = page_size(pair)
        images = []
        for label, records in zip(('wpf','directwrite'),pair,strict=True):
            path = args.output/f'{name}-{label}.pdf'
            result[label]['pdf_bytes'] = sample_pdf(path,records,width,height)
            images.append(image(args.pdftoppm,path,args.dpi))
        (width,height,wpf),(native_width,native_height,native)=images
        if (width,height)!=(native_width,native_height):
            raise ValueError('Comparison PDF pixel dimensions differ')
        diff = bytes(abs(before-after) for before,after in zip(wpf,native,strict=True))
        result['different_pixels'] = len(diff)-diff.count(0)
        result['image_pixels'] = width*height
        write_png(args.output/f'{name}-diff.png',width,height,diff)
    (args.output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    print(args.output/'report.json')


if __name__ == '__main__':
    main()
