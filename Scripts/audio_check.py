"""Numeric source QC, independent of Unreal playback. Python 3.12 + NumPy."""
import argparse
import hashlib
import json
import wave
from pathlib import Path
import numpy as np


def inspect(waves):
    loops = {'Race','FinalLayer','Crowd','Wind','Menu','Parade'}
    music = {'Menu','Parade','Race','FinalLayer','Countdown','Win','Loss'}
    spatial = {'Breath','Neigh','Tack','Gate','Finish','Select','Cancel','Confirm'}
    spatial |= {f'Hoof{i:02}' for i in range(1,7)} | {f'Gag{i:02}' for i in range(1,9)}
    spatial |= {'LapBell','ShellSeam','TurfBrace','ShellGround','ShellLatch','RivalFill','TwinJet'}
    expected = music | spatial | {'Crowd','Wind','Cheer'}
    assert {p.stem for p in waves.glob('*.wav')} == expected
    report = []
    for name in sorted(expected):
        path = waves/(name + '.wav')
        with wave.open(str(path),'rb') as f:
            channel, width, sr, frames = f.getparams()[:4]
            assert width == 2 and sr == (48000 if name=='TwinJet' else 44100) and channel == (1 if name in spatial else 2)
            y = np.frombuffer(f.readframes(frames),dtype='<i2').reshape(-1,channel).astype(float)/32768
        rms, peak = np.sqrt(np.mean(y*y)), np.max(abs(y))
        assert rms > .012 and peak < .84 and frames > 800
        row = {'name':name,'channels':channel,'frames':frames,'seconds':round(frames/sr,3),
               'peak_dbfs':round(20*np.log10(peak),2),'rms_dbfs':round(20*np.log10(rms),2),
               'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
        if name in loops:
            seam = np.max(abs(y[-1]-y[0]))
            # Compare boundary step to the material's naturally occurring steps.
            p99 = np.percentile(abs(np.diff(y,axis=0)),99)
            assert seam < max(.001,p99), (name,seam,p99)
            row['boundary_step'] = round(seam,6)
            row['p99_step'] = round(p99,6)
        report.append(row)
    by_name = {row['name']:row for row in report}
    assert by_name['Race']['frames'] == by_name['FinalLayer']['frames'] == 1176000
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--report',type=Path,default=None)
    args=parser.parse_args()
    results=inspect(Path(__file__).resolve().parents[1]/'AudioSource'/'Waves')
    if args.report:
        args.report.write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
    print(f'{len(results)} files, {sum(x["seconds"] for x in results):.2f} seconds, '
          f'largest sample peak {max(x["peak_dbfs"] for x in results):.2f} dBFS')
    print([(r['name'],r['seconds'],r['boundary_step']) for r in results if 'boundary_step' in r])
