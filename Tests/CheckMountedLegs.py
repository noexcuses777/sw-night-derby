"""Summarise final game-pose garment clearance from a native -FestivalActs run."""
import argparse
import hashlib
import json
import math
import re
from pathlib import Path


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('log', type=Path)
    args.add_argument('--output', type=Path, required=True)
    args.add_argument('--minimum', type=float, help='optional failure threshold in model centimetres')
    options = args.parse_args()
    pattern = re.compile(r'Mount skin type=(\d+) t=([\d.-]+) act=(-?\d+) phase=([\d.-]+) thigh=([\d.-]+) shin=([\d.-]+) boot=([\d.-]+) cm')
    text = options.log.read_text(encoding='utf-8-sig', errors='replace')
    parts = ('thigh','shin','boot')
    samples = {}
    for match in pattern.finditer(text):
        entrant,clock,act,phase,*values = match.groups()
        point = dict(time=float(clock), act=int(act),phase=float(phase))
        data = samples.setdefault(int(entrant),{part:[] for part in parts})
        for part, value in zip(parts, values):
            data[part].append((float(value), point))
    expected = {1,2,3,5,6,7,9,10,11,13,14}
    if set(samples) != expected:
        raise ValueError(f'Missing mounted costume diagnostics: {expected - set(samples)}')
    report = {}
    for entrant, data in sorted(samples.items()):
        summary = {}
        for part, rows in data.items():
            rows.sort(key=lambda row: row[0])
            minimum, pose = rows[0]
            summary[part] = dict(samples=len(rows), minCm=minimum, at=pose,
                                 p01Cm=rows[math.floor((len(rows)-1)*.01)][0],
                                 insideSamples=sum(d < 0 for d,_ in rows))
        report[entrant] = summary
    with options.log.open('rb') as stream:
        digest = hashlib.file_digest(stream,'sha256').hexdigest()
    options.output.parent.mkdir(parents=True,exist_ok=True)
    options.output.write_text(json.dumps(dict(nativeLogSHA256=digest,entrants=report),indent=2)+'\n','utf-8')
    if options.minimum is not None:
        below = [(entrant,part,row['minCm']) for entrant, summary in report.items()
                 for part,row in summary.items() if row['minCm'] < options.minimum]
        if below:
            raise ValueError(f'Penetration threshold {options.minimum} cm crossed: {below}')
    print(options.output)


if __name__ == '__main__':
    main()
