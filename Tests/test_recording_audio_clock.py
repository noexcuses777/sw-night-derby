"""The export mixer preserves PCM through render-thread catch-up and device underruns."""
import array
import csv
import sys
import tempfile
import unittest
import wave
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'Scripts'))
from encode_game_recording import aligned_mix


class RecordingClockTest(unittest.TestCase):
    def test_catchup_and_sustained_gap(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder=Path(temporary)
            source=folder/'GameMix.wav'
            out=folder/'aligned.wav'
            rate,block=48000,480
            original=array.array('h',[(i%41)+1 for i in range(2*6*block)])
            with wave.open(str(source),'wb') as stream:
                stream.setparams((2,2,rate,0,'NONE','not compressed'))
                stream.writeframes(original.tobytes())
            # Blocks 2/3 are delivered back-to-back after a temporary schedule
            # delay. Blocks 4+ remain 110 ms late relative to the source clock.
            ends=[.010,.030,.031,.150,.160,.170]
            with (folder/'audio-buffers.csv').open('w',newline='') as stream:
                rows=csv.writer(stream)
                rows.writerow(['first_frame','frames','wall_end_seconds'])
                for i,end in enumerate(ends):
                    rows.writerow([i*block,block,end])
            journal={}
            ok,actual=aligned_mix(source,out,.17,0.,journal)
            self.assertTrue(ok)
            self.assertEqual(actual,rate)
            self.assertEqual(journal['gaps'],[{'firstSourceFrame':3*block,'insertedFrames':5280}])
            with wave.open(str(out),'rb') as stream:
                pcm=stream.readframes(stream.getnframes())
            cut=3*block*4
            self.assertEqual(pcm,original.tobytes()[:cut]+bytes(5280*4)+original.tobytes()[cut:])


if __name__=='__main__':
    unittest.main()
