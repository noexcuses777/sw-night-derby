"""Restore the locked CC0 recording subset used by audio_render.py."""
import hashlib
import json
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.parse import quote
from urllib.request import Request, urlopen

SCRIPT = Path(__file__).resolve().parent
DEST = SCRIPT.parent / 'AudioSource' / 'Instruments'
LOCK = json.loads((SCRIPT / 'audio_samples.json').read_text())


def check(data, row):
    prefix = f'blob {len(data)}\0'.encode()
    return len(data) == row['size'] and hashlib.sha1(prefix + data).hexdigest() == row['git_blob']


def fetch(row):
    target = DEST / row['file']
    if target.is_file() and check(target.read_bytes(), row):
        return
    url = 'https://raw.githubusercontent.com/sgossner/VSCO-2-CE/' + LOCK['revision'] + '/' + quote(row['source'])
    with urlopen(Request(url, headers={'User-Agent': 'OddDerby-audio'}), timeout=40) as response:
        data = response.read(row['size'] + 1)
    if not check(data, row):
        raise ValueError(f'Unexpected sample content: {target.name}')
    target.write_bytes(data)


if __name__ == '__main__':
    DEST.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(fetch, LOCK['samples']))
    print('Verified', len(LOCK['samples']), 'files,', sum(r['size'] for r in LOCK['samples']), 'bytes')
