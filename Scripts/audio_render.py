"""Render the project score and foley to 44.1 kHz PCM. Requires Python 3.12 and numpy.

Pitch names in the original VSCO files use C3 = MIDI 60. No MIDI devices,
plug-ins, web services or system instrument sounds are used at render time.
"""
import json
import math
import wave
from functools import lru_cache
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parents[1]
AUDIO = ROOT / 'AudioSource'
OUT = AUDIO / 'Waves'
SR = 44100
RNG = np.random.default_rng(197603)
INDEX = json.loads((ROOT / 'Scripts' / 'audio_samples.json').read_text())['samples']


def read_wave(path):
    with wave.open(str(path), 'rb') as stream:
        nchan, width, rate, frames = stream.getparams()[:4]
        data = stream.readframes(frames)
    if width == 2:
        value = np.frombuffer(data, dtype='<i2').astype(np.float32) / 32768
    elif width == 3:
        octets = np.frombuffer(data, dtype=np.uint8).astype(np.int32).reshape(-1, 3)
        value = (octets[:, 0] | octets[:, 1] << 8 | octets[:, 2] << 16)
        value = (((value ^ 0x800000) - 0x800000) / 8388608).astype(np.float32)
    else:
        raise ValueError((path, width))
    return value.reshape(-1, nchan), rate


def ramp_edges(x, attack=.001, release=.012):
    x = x.copy()
    for seconds, rev in [(attack, False), (release, True)]:
        count = min(len(x), round(seconds * SR))
        if count:
            target = x[::-1] if rev else x
            shape = (count,) + (1,) * (x.ndim - 1)
            target[:count] *= np.linspace(0, 1, count).reshape(shape)
    return x


def write_wave(name, audio, peak=.73, loop=False):
    x = np.asarray(audio, dtype=np.float64)
    x -= np.mean(x, axis=0)
    if not loop:
        x = ramp_edges(x)
    ceiling = np.max(np.abs(x))
    if not np.isfinite(ceiling) or ceiling < .00001:
        raise ValueError(name + ' is empty or invalid')
    x = x * peak / ceiling
    # Deterministic, sub-LSB triangular dither.
    x = np.clip(np.round(x * 32767 + (RNG.random(x.shape)-RNG.random(x.shape))*.5), -32767, 32767)
    with wave.open(str(OUT / (name + '.wav')), 'wb') as dst:
        dst.setparams((1 if x.ndim == 1 else x.shape[1], 2, SR, len(x), 'NONE', 'not compressed'))
        dst.writeframes(x.astype('<i2').tobytes())


def root_pitch(label):
    pitch = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}[label[0]]
    return 12 * (2 + int(label[-1])) + pitch + int('#' in label)


@lru_cache(maxsize=128)
def recording(file):
    x, rate = read_wave(AUDIO / 'Instruments' / file)
    assert rate == SR
    x = x.mean(axis=1)
    # Remove recording preroll while retaining the attack of the instrument.
    peak = np.max(np.abs(x))
    first = max(0, int(np.argmax(np.abs(x) > .014 * peak)) - 350)
    return x[first:] / peak


@lru_cache(maxsize=1200)
def voice(inst, pitch, ticks):
    rows = [r for r in INDEX if r['group'] == inst]
    row = min(rows, key=lambda r: abs(root_pitch(r['key']) - pitch))
    ratio = 2 ** ((pitch - root_pitch(row['key'])) / 12)
    original = recording(row['file'])
    # Preserve the original note attack, shorten the sustain to fit the written phrase.
    n = min(int(ticks * SR / 1000), math.floor((len(original)-1) / ratio))
    note = np.interp(np.arange(n) * ratio, np.arange(len(original)), original)
    release = .08 if inst in ('Trumpet', 'Horn', 'Mute') else .045
    return ramp_edges(note, .002, min(release, ticks/1000*.25)).astype(np.float32)


def mix_at(target, note, start, amp, pan=0):
    start = max(0, int(start * SR))
    n = min(len(note), len(target) - start)
    if n <= 0:
        return
    if target.ndim == 1:
        target[start:start+n] += amp * note[:n]
    else:
        target[start:start+n, 0] += amp * np.sqrt((1-pan)/2) * note[:n]
        target[start:start+n, 1] += amp * np.sqrt((1+pan)/2) * note[:n]


class Arrangement:
    def __init__(self, bpm, bars, looping, seed):
        self.beat = 60 / bpm
        self.bars = bars
        self.looping = looping
        self.frames = round(bars * 4 * self.beat * SR)
        self.stereo = np.zeros((self.frames + SR*3, 2), dtype=np.float32)
        self.rng = np.random.default_rng(seed)

    def note(self, inst, beat, pitch, beats, amp, pan=0):
        note = voice(inst, pitch, round((beats * self.beat + .045)*1000))
        mix_at(self.stereo, note, beat*self.beat + self.rng.uniform(0, .007), amp*self.rng.uniform(.94,1.03), pan)

    def drum(self, inst, beat, index, amp, length, pan=0):
        files = [r['file'] for r in INDEX if r['group']==inst]
        x = recording(files[index % len(files)])[:round(length*SR)]
        mix_at(self.stereo, ramp_edges(x,.0005,.06), beat*self.beat, amp, pan)

    def render(self, name, peak=.76):
        x = self.stereo
        # Short asymmetric scoring-room reflections. Tail wrapping preserves downbeats.
        dry = x.copy()
        for seconds, gain in [(.033,.079),(.051,.061),(.083,.04),(.126,.026),(.173,.017),(.237,.01)]:
            offset = round(seconds * SR)
            x[offset:] += dry[:-offset,::-1] * gain
        if self.looping:
            tail = x[self.frames:]
            x = x[:self.frames].copy()
            count = min(len(x),len(tail))
            x[:count] += tail[:count]
        else:
            x = x[:self.frames]
        # Soft mastering at most ~2 dB gain reduction on ensemble accents.
        x = np.tanh(x * 1.25)
        write_wave(name, x, peak, self.looping)


# Roots, concert-pitch third and fifth. The second eight bars turn the opening
# material through G minor, Eb and a secondary dominant before the turnaround.
RACE_HARMONY = [(58,4,7),(55,3,7),(51,4,7),(53,4,7),(58,4,7),(50,3,7),(51,4,7),(53,4,7),
                (55,3,7),(51,4,7),(58,4,7),(50,4,7),(55,3,7),(51,4,7),(53,4,7),(53,4,7)]
RACE_MELODY = [
 [(0,70,.7),(1,74,.38),(1.5,77,.38),(2,77,.65),(3.25,75,.32),(3.67,74,.25)],
 [(0,74,.7),(1,70,.4),(1.5,67,1.2),(3.25,69,.43)],
 [(0,70,1.35),(1.5,67,.33),(2,75,.8),(3,74,.43),(3.5,72,.33)],
 [(0,72,1.4),(2.25,65,.3),(2.75,69,.3),(3.25,72,.55)],
 [(0,74,.72),(1,77,.38),(1.5,82,.38),(2,81,.65),(3,77,.7)],
 [(0,77,.65),(1,74,.4),(1.5,69,1.15),(3.25,72,.4)],
 [(0,75,1.3),(1.5,74,.35),(2,70,.7),(3,67,.35),(3.5,70,.3)],
 [(0,69,1.5),(2.5,69,.3),(3,72,.3),(3.5,74,.32)],
 [(0,74,1.2),(1.5,79,.35),(2,77,.7),(3.25,74,.48)],
 [(0,75,.68),(1,70,.45),(1.5,67,1.3),(3.25,70,.5)],
 [(0,77,.8),(1.25,74,.38),(2,70,.67),(3,74,.37),(3.5,77,.32)],
 [(0,78,1.65),(2,74,.36),(2.5,72,.35),(3,69,.73)],
 [(0,70,.72),(1,74,.38),(1.5,79,.38),(2,79,.78),(3,77,.73)],
 [(0,75,.8),(1.5,74,.38),(2,70,.72),(3,67,.68)],
 [(0,69,.66),(1,72,.32),(1.5,77,.36),(2,75,.74),(3,72,.65)],
 [(0,69,1.3),(2,65,.35),(2.5,69,.34),(3,72,.36),(3.5,77,.29)]]


def make_race():
    score = Arrangement(144,16,True,74)
    final = Arrangement(144,16,True,17)
    for bar, ((root, third, fifth), phrase) in enumerate(zip(RACE_HARMONY, RACE_MELODY)):
        b = bar * 4
        for beat, pitch, dur in phrase:
            score.note('Trumpet',b+beat,pitch,dur,.38,-.17)
        for beat, pitch in [(0,root-12),(.75,root-12),(1.5,root-5),(2,root-12),(3,root-5),(3.5,root-10)]:
            score.note('Bass',b+beat,pitch,.43,.39 if beat % 2 == 0 else .27,.04)
        chord = [root+12,root+third+12,root+fifth+12]
        for i, deg in enumerate([0,2,1,2,0,1,2,1]):
            score.note('Strings',b+i/2,chord[deg],.37,.15 if i%2==0 else .10,-.43)
            if i in (1,4,7):
                score.note('Marimba',b+i/2,chord[(deg+1)%3],.5,.061,.49)
        for beat in ([.75,2.5] if bar%2==0 else [1.5,3]):
            score.note('Trombone',b+beat,root+fifth,.3,.22,.3)
            score.note('Horn',b+beat,root+third+12,.54,.14,.17)
        for beat in (0,2,2.75):
            score.drum('Kick',b+beat,0,.47 if beat==0 else .33,.32)
        for beat in (1,3):
            score.drum('Snare',b+beat,1 if bar%2 else 0,.30,.3,.12)
        if bar%4==3:
            for j in range(4):
                score.drum('Snare',b+3+j*.25,2,.09+j*.028,.13,.14)
        if bar%4==0:
            score.drum('Cymbal',b,1,.13,1.8,.46)
        # Synchronized final-straight layer. Main score continues at unity.
        for i, deg in enumerate([0,1,2,1,2,0,1,2]):
            final.note('Strings',b+i*.5,chord[deg]+12,.27,.21,-.25)
        final.note('Horn',b,root+12,1.36,.28,.17)
        final.note('Horn',b+2,root+fifth+12,1.35,.25,.29)
        for beat in (0,1.5,2.5,3.5):
            final.drum('Tom',b+beat,0,.28,.42,-.11)
        for j in range(8):
            final.drum('Snare',b+j*.5,2,.086+.10*(j%2),.18,.28)
        if bar%2==0:
            final.drum('Cymbal',b,1,.22,2.2,.5)
    score.render('Race')
    final.render('FinalLayer',.65)


def make_menu():
    # Relaxed paddock music: brushed-sounding marching snare, mallets, mute.
    score=Arrangement(120,12,True,51)
    harmony=[(55,4),(52,3),(48,4),(50,4),(55,4),(59,3),(48,4),(50,4),(52,3),(48,4),(57,3),(50,4)]
    melodies=[[(.5,71,.7),(1.5,74,1.1),(3,71,.65)],[(0,67,1.45),(2,64,.55),(3,67,.45)],
              [(.5,72,.65),(1.5,71,.45),(2.5,67,.8)],[(0,69,1.75),(3,66,.7)],
              [(.5,71,.6),(1.5,74,.7),(2.5,79,.75)],[(0,78,.9),(1.5,74,.7),(2.75,71,.9)],
              [(.5,72,1.15),(2,67,1.1)],[(0,69,1.35),(2,66,.7),(3,69,.6)],
              [(0,71,1.3),(1.5,67,.7),(2.5,64,.9)],[(.5,67,.8),(2,72,1.25)],
              [(0,72,1.2),(1.5,69,.55),(2.5,64,.8)],[(0,66,1.35),(2.5,69,.4),(3,71,.4),(3.5,74,.35)]]
    for i, ((root,third),phrase) in enumerate(zip(harmony,melodies)):
        b=i*4
        for pos,pitch,dur in phrase:
            score.note('Mute',b+pos,pitch,dur,.33,-.15)
        for pos,pitch in ((0,root-12),(2,root-5),(3.33,root-10)):
            score.note('Bass',b+pos,pitch,.7,.34,.05)
        for j,step in enumerate((0,7,third,7)):
            score.note('Marimba',b+j+.25,root+12+step,.55,.14,.43)
        for pos in (.67,2.67):
            score.note('Strings',b+pos,root+third+12,.48,.17,-.41)
            score.note('Strings',b+pos,root+7,.48,.11,-.28)
        score.drum('Kick',b,0,.24,.37)
        score.drum('Snare',b+1,2,.12,.25,.3)
        score.drum('Snare',b+3,2,.15,.25,.3)
        if i%4==3:
            score.note('Horn',b,root+7,1.65,.14,.2)
    score.render('Menu')


def make_parade():
    """Concert B-flat processional. Each 4/4 bar accompanies one 2.8-second introduction."""
    global RNG
    RNG = np.random.default_rng(170856)
    score = Arrangement(240 / 2.8, 16, True, 1708)
    # Trumpet call, horn answer, then a full brass variation over a moving bass.
    # A half cadence also permits looping if the entrant timings are extended.
    melody = [
        [(0,70,.9),(1.25,70,.23),(1.55,74,.30),(2,77,1.65)],
        [(0,79,1.24),(1.5,77,.4),(2,75,.68),(3,72,.72)],
        [(0,74,1.3),(1.5,70,.38),(2,72,.73),(3,74,.65)],
        [(0,72,2.1),(2.5,65,.36),(3,69,.64)],
        [(0,70,.92),(1.25,74,.24),(1.58,77,.32),(2,82,1.63)],
        [(0,81,1.21),(1.5,77,.36),(2,74,1.62)],
        [(0,79,.84),(1,77,.38),(1.5,75,.35),(2,72,1.64)],
        [(0,77,2.15),(2.75,72,.19),(3,74,.33),(3.5,77,.31)],
        [(0,79,1.41),(1.65,77,.25),(2,74,1.62)],
        [(0,75,1.28),(1.5,74,.32),(2,72,.73),(3,70,.83)],
        [(0,74,.93),(1.25,77,.23),(1.56,79,.31),(2,82,1.59)],
        [(0,81,1.4),(1.62,79,.25),(2,77,1.65)],
        [(0,82,1.36),(1.5,79,.35),(2,75,.68),(3,79,.77)],
        [(0,77,1.42),(1.62,74,.26),(2,70,1.59)],
        [(0,75,.89),(1,77,.42),(1.5,79,.35),(2,81,.8),(3,84,.66)],
        [(0,81,1.63),(2,77,.67),(3,72,.32),(3.5,69,.33)],
    ]
    # Root, third, fifth in concert pitch, with a separately voiced horn line.
    harmony = [(46,50,53),(51,55,58),(46,50,53),(41,45,48),
               (46,50,53),(50,53,57),(48,51,55),(41,45,48),
               (43,46,50),(51,55,58),(46,50,53),(41,45,48),
               (51,55,58),(46,50,53),(48,51,55),(41,45,48)]
    answers = [(62,65),(63,67),(62,58),(57,60),(65,70),(65,62),(63,67),(65,60),
               (62,67),(63,58),(65,70),(65,69),(67,63),(65,62),(63,67),(65,57)]
    for bar, ((root, third, fifth), phrase, (horn_a, horn_b)) in enumerate(zip(harmony, melody, answers)):
        at = 4 * bar
        full = bar >= 8
        for beat, pitch, length in phrase:
            score.note('Trumpet', at+beat, pitch, length, .46 if full else .40, -.14)
            if full and beat in (0,2):
                score.note('Horn', at+beat+.02, pitch-12, length*.92, .16, .36)
        score.note('Horn', at, horn_a, 1.75, .31, .22)
        score.note('Horn', at+2, horn_b, 1.58, .27, .32)
        for beat, pitch in [(0,root-12),(2,root-5),(3.5,fifth-12)]:
            score.note('Bass', at+beat, pitch, .72 if beat==0 else .42, .40 if beat==0 else .27, .07)
        for beat in ((0,.75,2) if bar%2==0 else (0,2.5)):
            score.note('Trombone', at+beat, root if beat==0 else fifth, .52, .32 if beat==0 else .23, .28)
        # Spiccato strings leave room between the horn and trumpet attacks.
        strings = (root+24,fifth+24,third+24,fifth+24,root+24,third+24,fifth+24,third+24)
        for index, pitch in enumerate(strings):
            score.note('Strings', at+index*.5, pitch, .34, .18 if index%2==0 else .105, -.56)
            if full and index%2==0:
                score.note('Strings', at+index*.5+.018, pitch-12, .42, .14, .52)
        score.drum('Kick', at, 0, .52, .54, -.05)
        score.drum('Tom', at+2, 0, .34, .52, -.34)
        for beat in (1,3):
            score.drum('Snare', at+beat, 1, .21 if full else .16, .26, .34)
        if bar in (3,7,11,15):
            for i in range(6):
                score.drum('Snare', at+3+i/6, i%3, .06+i*.029, .14, .34)
        if bar in (0,4,8,12):
            score.drum('Cymbal', at, 1, .23 if full else .17, 2.4, -.39)
    score.render('Parade', .79)


def stings():
    for won in [True,False]:
        a=Arrangement(138 if won else 108,4,False,5)
        roots=[58,51,53,58] if won else [55,51,53,58]
        melody=[[(0,70,.6),(1,74,.4),(1.5,77,1.2)],[(0,79,1.35),(2,75,.5),(3,74,.7)],
                [(0,72,.6),(1,77,.5),(2,81,1.35)],[(0,82,2.4)]] if won else [
                [(.5,74,.85),(2,70,1.3)],[(0,67,1.4),(2.5,70,.9)],[(.5,69,.65),(1.5,65,1.4)],[(0,70,2.3)]]
        for i,(root,phrase) in enumerate(zip(roots,melody)):
            for at,p,d in phrase:
                a.note('Trumpet' if won else 'Mute',i*4+at,p,d,.35,-.12)
            a.note('Horn',i*4,root+7,2.5,.21,.28)
            a.note('Bass',i*4,root-12,1.7,.37)
            a.note('Marimba',i*4+.03,root+12,1.8,.17,.45)
            if won:
                a.drum('Kick',i*4,0,.5,.6)
                a.drum('Cymbal',i*4,1,.17,1.5,.42)
                if i<3:
                    a.drum('Snare',i*4+3,1,.27,.35,-.1)
        a.render('Win' if won else 'Loss')
    a=Arrangement(120,2,False,6)
    for i in range(6):
        a.drum('Snare',i,2,.12+i*.028,.38,.19)
        a.note('Bass',i,41,.36,.2+i*.019)
        if i in (0,2,4):
            a.note('Horn',i,53 if i<4 else 60,.8,.17,-.2)
    a.drum('Cymbal',6,1,.15,.7,.3)
    a.render('Countdown')


def noise_band(seconds, low, high):
    """Band-limited periodic noise from a specified spectral envelope."""
    n=round(seconds*SR)
    freq=np.fft.rfftfreq(n,1/SR)
    shape=(freq/(freq+low))**2/(1+(freq/high)**4)
    spec=np.fft.rfft(RNG.normal(size=n))*shape
    x=np.fft.irfft(spec,n)
    return x/max(np.std(x),1e-6)


def envelope(seconds, knots):
    t=np.arange(round(seconds*SR))/SR
    return np.interp(t,*zip(*knots))


def resonator(sec, freq, decay, drift=0):
    t=np.arange(round(sec*SR))/SR
    return np.sin(2*np.pi*(freq*t+drift*.022*(1-np.exp(-t/.022))))*np.exp(-t/decay)


def grain(sec, low, high, attack, decay):
    t=np.arange(round(sec*SR))/SR
    return noise_band(sec,low,high)*(1-np.exp(-t/attack))*np.exp(-t/decay)


def foley():
    for i in range(6):
        sec=.27+i*.005
        impact=(.67*resonator(sec,78+i*5,.047,110)+.28*resonator(sec,245+i*19,.024)
                +.31*grain(sec,180,1000,.002,.026)+.18*grain(sec,800,4900,.004,.021))
        soil=.27*grain(.17,380,2900,.011,.029)
        mix_at(impact,soil,.031+i*.002,.75)
        write_wave('Hoof%02d'%(i+1),impact,.71)
    x=noise_band(.74,180,1200)*envelope(.74,[(0,0),(.08,.38),(.15,.8),(.31,.75),(.52,.3),(.69,.04),(.74,0)])
    t=np.arange(len(x))/SR
    x*=.8+.17*np.sin(2*np.pi*(43*t-12*t*t))
    write_wave('Breath',x,.55)
    neigh,_=read_wave(AUDIO/'Recordings'/'Wiehern.wav')
    write_wave('Neigh',neigh.mean(1),.72)
    # Nonrepeating movement within a seamless twelve-second periodic wind bed.
    w=np.stack([noise_band(12,45,430)+.18*noise_band(12,790,3600) for _ in range(2)],axis=1)
    t=np.arange(len(w))/SR
    w*= (.69+.13*np.sin(2*np.pi*t/12)+.11*np.sin(2*np.pi*t*3/12-.4))[:,None]
    write_wave('Wind',w,.55,True)
    applause,rate=read_wave(AUDIO/'Recordings'/'Applause.wav')
    assert rate==SR
    cheer=applause[SR*8:SR*11]
    write_wave('Cheer',ramp_edges(cheer,.13,.36),.69)
    # Two independent crowd layers. The field recording retains individual claps.
    n=SR*12
    crowd=applause[SR*7:SR*19].copy()
    fade=np.linspace(0,1,SR)[:,None]
    crowd[:SR]=applause[SR*19:SR*20]*(1-fade)+crowd[:SR]*fade
    for ch in range(2):
        crowd[:,ch]=crowd[:,ch]*.63+.027*noise_band(12,110,680)
    write_wave('Crowd',crowd,.57,True)
    # UI sounds use the real marimba and restrained latch texture.
    for name,notes in [('Select',[77]),('Confirm',[70,77]),('Cancel',[72,67])]:
        x=np.zeros(SR//2)
        for i,pitch in enumerate(notes):
            mix_at(x,voice('Marimba',pitch,270),i*.075,.35)
        write_wave(name,x,.50)
    gate=np.zeros(round(.94*SR))
    for pos,amp in [(0,1),(.035,.5),(.08,.6),(.16,.4),(.24,.2)]:
        ring=resonator(.53,247,.071)+.49*resonator(.53,683,.12)+.31*grain(.53,1100,5400,.002,.023)
        mix_at(gate,ring,pos,amp)
    write_wave('Gate',gate,.78)
    tack=.52*resonator(.23,1300,.036)+.31*resonator(.23,1767,.06)+grain(.23,1550,5500,.001,.011)*.25
    write_wave('Tack',tack,.46)
    bell=.7*resonator(1.65,650,.42)+.31*resonator(1.65,1682,.3)+.1*resonator(1.65,2510,.19)
    write_wave('Finish',bell,.65)
    # Each gesture has its own two-stage cue. Root-motion and scoring are independent.
    for i in range(1,9):
        x=np.zeros(round(1.6*SR))
        if i==1:
            for t,p in [(0,70),(.14,74),(.29,77)]:
                mix_at(x,voice('Trumpet',p,180),t,.45)
            mix_at(x,recording('Fall-A#2.wav'),.58,.45)
        if i==2:
            mix_at(x,tack,0,.35)
            for pt in [.10,.19,.34,.41,.59,.79,.91]:
                mix_at(x,grain(.22,1400,6700,.015,.046),pt,.24)
        if i==3:
            for j,pt in enumerate([.06,.19,.4,.65,.83]):
                mix_at(x,grain(.12,960,7000,.0009,.019)+.34*resonator(.12,250,.02),pt,.55/(1+j*.24))
        if i in (4,7):
            points=[.01,.23,.51,.94] if i==4 else [.02,.15,.29,.44,.65,.91]
            for j,pt in enumerate(points):
                fabric=grain(.35,90,660 if i==4 else 2300,.013,.072)
                mix_at(x,fabric,pt,.8-j*.064)
        if i==5:
            for pt in [.1,.48,.95]:
                mix_at(x,grain(.12,950,5200,.001,.012),pt,.65)
                mix_at(x,resonator(.12,760,.024),pt+.052,.35)
        if i==6:
            for j in range(10):
                mix_at(x,tack,.075+j*.092,.18+.14*(j%2))
                mix_at(x,resonator(.15,424+j*13,.03),.09+j*.092,.25)
        if i==8:
            mix_at(x,bell,0,.36)
            mix_at(x,recording('Fall-A#2.wav'),.53,.47)
        last=np.flatnonzero(np.abs(x)>.00012)
        write_wave(f'Gag{i:02}',x[:min(len(x),last[-1]+800)],.61)


def two_lap_foley():
    """Short, separate attacks let the show director place each contact on the animation."""
    global RNG
    RNG = np.random.default_rng(240014)
    bell = np.zeros(round(1.42*SR))
    for start, force in [(0., .84), (.38, 1.)]:
        for hz, decay, amplitude in [(714,.26,1.),(1515,.13,.32),(1925,.12,.22),(3178,.055,.08)]:
            mix_at(bell,resonator(.94,hz,decay),start,force*amplitude)
    write_wave('LapBell',bell,.58)
    seam = np.zeros(round(.52*SR))
    for t, gain in [(0,.42),(.11,.65),(.18,.38),(.28,1.)]:
        rasp=grain(.15,530,3500,.009,.044)+.32*resonator(.15,264,.029)
        mix_at(seam,rasp,t,gain)
    write_wave('ShellSeam',seam,.62)
    brace = grain(.30,55,400,.008,.06)+.40*grain(.30,750,2900,.005,.038)
    write_wave('TurfBrace',brace,.53)
    panel = np.zeros(round(.63*SR))
    for t, gain in [(0,1.),(.09,.38),(.28,.19)]:
        slap = grain(.26,170,1550,.002,.048)+.49*resonator(.26,131,.08)+.32*resonator(.26,296,.051)
        mix_at(panel,slap,t,gain)
    write_wave('ShellGround',panel,.66)
    latch=np.zeros(round(.33*SR))
    for t,f in [(0,780),(.096,415)]:
        mix_at(latch,grain(.16,520,3900,.001,.017)+.49*resonator(.16,f,.03),t,.8)
    write_wave('ShellLatch',latch,.56)
    pickup=np.zeros(round(.76*SR))
    for t, g in [(0,.31),(.101,.44),(.20,.64),(.41,1.)]:
        roll = grain(.14,210,1700,.005,.034)+.4*resonator(.14,182,.055)
        mix_at(pickup,roll,t,g)
    mix_at(pickup,voice('Mute',67,235),.405,.58)
    write_wave('RivalFill',pickup,.59)


if __name__=='__main__':
    OUT.mkdir(parents=True,exist_ok=True)
    make_menu()
    make_race()
    stings()
    foley()
    two_lap_foley()
    make_parade()
    print('Rendered',len(list(OUT.glob('*.wav'))),'PCM sound files to', OUT)
