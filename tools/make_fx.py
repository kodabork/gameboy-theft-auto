"""The effects: recordings (all CC0, art/sound/CREDITS.md) cut, filtered for the small speaker and stored as raw 8 bit, 15768 Hz.
   python3 -I tools/make_fx.py <folder of downloads> <folder with engines.bin and .json>     -> art/sound/effects.bin, src/fx_data.h
Samples are kept + 128 in the order 0 2 1 3, so that the mixer (mix.s, snd_voice) gets two from one masked word; whole frames of 264."""
import json, os, subprocess, sys
import numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt
T = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(T); FR = 264; RATE = 16777216 / 1064
S = 'raw/x_sfx_breaking_and_falling/bfh1_'; K = 'raw/x_100-CC0-SFX_0/'
# name: (file, start, seconds, loudness 0..1, drive[, frames to wait, pitch]); start None = from the first sound on
FX = [
    ('SHOT_PISTOL', ('427592', .12, .50, .85, 2.2)), ('SHOT_SMG', ('391328', 0, .26, .70, 1.8)), ('SHOT_SHOTGUN', ('156904', .015, .75, 1, 2.6)),
    ('SHOT_RIFLE', ('386842', 0, .95, .95, 2.2)), ('SHOT_EXPLOSION', ('388329', .10, 1.9, 1, 2.0)), ('SHOT_LAUNCH', ('404436', 5.88, .42, .9, 2.0)),
    ('TUNE', ('raw/radio_noise_loop.wav', .6, .34, .30, 1)), ('PICKUP', ('393910', .05, .30, .6, 1.2)), ('GLASS', (S + 'glass_breaking_01.ogg', 0, .5, .75, 1.5)),
    ('START', ('405322', .10, 1.05, .6, 1.3)), ('PASS', (K + 'bell_01.ogg', 0, 1.1, .6, 1.2)), ('FAIL', (K + 'gong_01.ogg', 0, 1.35, .85, 1.6, 0, .8)),
    ('YELP', ('345450', .08, .75, .5, 1.3)), ('YELP', ('raw/x_yelling_20sounds/yelling sounds/3grunt1.wav', .52, .36, .5, 1.3)), ('YELP', ('raw/female_scream_1.ogg', .64, .55, .42, 1)),
    ('YELP', ('raw/x_yelling_20sounds/yelling sounds/1yell2.wav', .14, .36, .5, 1.3)),
    ('CASH', ('209578', .03, 1.1, .6, 1.3)), ('RICOCHET', (S + 'metal_hit_06.ogg', 0, .2, .42, 1.2)), ('RICOCHET', (S + 'metal_hit_03.ogg', .04, .25, .42, 1.2)),
    ('MEOW', ('145046', .52, .9, .5, 1)), ('PUMP', ('raw/shotguncock_0.wav', .05, .40, .5, 1.4, 16)), ('BOLT', ('raw/reload.wav', .92, .42, .5, 1.3, 16)),
    ('SHELL', ('337233', 0, .42, .16, 1, 14)), ('LAUNCH', ('398077', 1.3, .7, .35, 1.2)), ('DRY', (K + 'switch_02.ogg', .02, .1, .5, 1.5)),
    ('SWAP', ('raw/reload.wav', .52, .16, .45, 1.3)),
    ('CRASH', ('426021', 1.385, .85, .95, 2)), ('CRASH', ('346299', 3.63, .6, .95, 2)), ('CRASH', ('420356', 0, .6, .95, 2)),
    ('HIT', ('raw/x_qubodupPunch/qubodupPunch/qubodupPunch01.ogg', 0, .28, .8, 2)), ('HIT', ('raw/x_qubodupPunch/qubodupPunch/qubodupPunch02.ogg', 0, .25, .8, 2)),
    ('DOOR', ('raw/x_car_sound_effects_pack/Car_Door_Close.ogg', .05, .30, .6, 1.6)), ('CLICK', (K + 'switch_01.ogg', .02, .07, .35, 1.2)),
    ('STEP', ('273115', 2.165, .09, .26, 1.5)), ('STEP', ('273115', 2.965, .09, .26, 1.5)), ('STEP', ('273113', 3.6, .09, .26, 1.5)), ('STEP', ('273113', 2.0, .09, .26, 1.5))]
# loops: file, from, to, seconds at least, at most, loudness
LOOPS = [('SKID', '131385', 10.45, 12.25, .9, 1.5, .5), ('HORN', '431841', 5.25, 7.05, .5, 1.0, .5), ('SIREN', '159754', 14.9, 20.0, 4.2, 4.9, .5), ('NITRO', '398077', 1.05, 2.3, .6, .9, .5), ('RAIN', 'raw/amb_rain_loop_1.ogg', .1, 1.85, 1.0, 1.4, .5)]


def load(d, f, s, n):
    p = os.path.join(d, f if '/' in f else 'fsd/c/%s.wav' % f)
    r = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', p, '-ac', '1', '-ar', '47304', '-f', 's16le', '-'], capture_output=True, stdin=subprocess.DEVNULL).stdout
    x = np.frombuffer(r, '<i2') / 32768.; x = x[int(max(0, s) * 47304):int((s + n) * 47304)]; assert len(x) > 500, f
    return x


def tone(x, pitch=1.):
    sr = RATE * 3; x = sosfilt(butter(2, 70, 'hp', fs=sr, output='sos'), x - x.mean()); X = np.fft.rfft(np.pad(x, (0, 2000))); f = np.fft.rfftfreq(len(x) + 2000, 1 / sr)
    X *= 10 ** (3 / 20 * np.exp(-(np.log2(np.maximum(f, 1) / 3000) / 1.2) ** 2)) / np.sqrt(1 + (f / 7200) ** 20); x = np.fft.irfft(X, len(x) + 2000)[:len(x)]
    return np.interp(np.arange(0, len(x) - 1, 3 * pitch), np.arange(len(x)), x)


SOFT = {'NITRO': 2600, 'LAUNCH': 2800, 'PICKUP': 3600, 'PASS': 3600, 'BOLT': 3800, 'GLASS': 4200, 'SHELL': 4200}      # hiss and jingle are what testers called harsh
def soften(y, cut, wrap=False):
    n = 0 if wrap else 2000; f = np.fft.rfftfreq(len(y) + n, 1 / RATE); return np.fft.irfft(np.fft.rfft(np.pad(y, (0, n))) / np.sqrt(1 + (f / cut) ** 4), len(y) + n)[:len(y)]


def store(y):
    y = np.pad(y, (0, -len(y) % FR)); q = np.clip(np.round(y * 127), -127, 127).astype(int) + 128
    return q.reshape(-1, 4)[:, [0, 2, 1, 3]].astype('u1').tobytes(), len(y) // FR


def loop(x, lo, hi):
    """a stretch whose end runs on into its beginning: whole frames long, faded over 30 ms"""
    w = 480; best = (-9,)
    for n in range(int(lo * RATE / FR), int(hi * RATE / FR) + 1):
        n *= FR
        for i in range(w, len(x) - n - w, 24):
            u, v = x[i - w:i], x[i + n - w:i + n]; c = np.dot(u, v) / (np.sqrt(np.dot(u, u) * np.dot(v, v)) + 1e-9)
            if c > best[0]: best = (c, i, n)
    c, i, n = best; y = x[i:i + n].copy(); h = np.linspace(0, 1, w); a, b = (1 - h, h) if c > .5 else (np.sqrt(1 - h), np.sqrt(h)); y[-w:] = y[-w:] * a + x[i - w:i] * b
    return y, c


def main():
    d, eng = sys.argv[1:3]; blob = b''; names = []; rows = []; at = {}
    for name, a in FX:
        f, s, n, vol, drive, wait, pitch = a + (0, 1.)[len(a) - 5:]
        y = tone(load(d, f, s, n * pitch), pitch); y = soften(y, SOFT[name]) if name in SOFT else y; y = y / np.abs(y).max(); y = np.tanh(y * drive) / np.tanh(drive); k = min(len(y) // 3, 1600); y[-k:] *= np.linspace(1, 0, k) ** 1.5; y[:12] *= np.linspace(0, 1, 12)
        b, fr = store(y); at.setdefault(name, []).append(len(rows)); rows.append('{%d,%d,%d,%d}' % (len(blob), fr, int(vol * 254), wait)); blob += b; print('%-15s %5.2f s' % (name, fr * FR / RATE), f)
    L = []
    for name, f, s, e, lo, hi, vol in LOOPS:
        y, c = loop(soften(tone(load(d, f, s, e - s)), SOFT.get(name, 1e5)), lo, hi); env = np.sqrt(np.convolve(np.pad(y ** 2, 1500, 'wrap'), np.ones(1500) / 1500, 'same'))[1500:-1500]; y = y / (env + .25 * env.mean()); y = np.tanh(y / np.sqrt((y ** 2).mean()) * .42) 
        b, fr = store(y); L.append('{%d,%d}' % (len(blob), fr)); blob += b; print('%-15s %5.2f s loop, match %.2f' % (name, fr * FR / RATE, c), f)
    E = json.load(open(os.path.join(eng, 'engines.json'))); q = np.fromfile(os.path.join(eng, 'engines.bin'), 'i1').astype(int) + 128; eo = len(blob); rowsE = []
    for n, j in E.items():                                                     # each loop plus a little of its start, so that the mixer looks for the end once a frame only
        z = q[j['off']:j['off'] + j['len']] - 128.; n2 = round(len(z) / 2); Z = np.fft.rfft(z); f = np.fft.rfftfreq(len(z), .5 / RATE)      # from 31.5 to 15.8 kHz, with nothing left that half of that could not carry
        z = np.fft.irfft((Z / np.sqrt(1 + (f / 2900) ** 10))[:n2 // 2 + 1], n2) * n2 / len(z); z = np.clip(np.round(z), -127, 127).astype(int) + 128; z = np.concatenate([z, z[:1100]]).astype('u1').tobytes(); z += bytes(-len(z) % 4); rowsE.append('{%d,%d,%d}' % (len(blob), n2, round(2 * 65536 * 256 * (n2 * 2 / j['len']) / (j['fire'] * 16)))); blob += z
    SETS = [('four1 four2 four3 four4', 30, 225), ('v8a v8b v8c v8d v8e', 54, 425), ('spa spb four4 spc', 62, 530), ('dia dib dic', 27, 142)]; ix = {n: i for i, n in enumerate(E)}
    open(os.path.join(ROOT, 'art/sound/effects.bin'), 'wb').write(blob)
    o = '/* written by tools/make_fx.py */\nenum { ' + ', '.join('SN_%s = %d, NN_%s = %d' % (n, v[0], n, len(v)) for n, v in at.items()) + ' };\n'
    o += 'enum { ' + ', '.join('LP_' + l[0] for l in LOOPS) + ', NLOOP };\nstatic const Fx fx[] = { ' + ', '.join(rows) + ' };\nstatic const Loop loops[NLOOP] = { ' + ', '.join(L) + ' };\n'
    def over(a):                                                               # where one loop hands over to the next: 16% wide round the middle (on a log scale)
        f = [E[n]['fire'] * 16 for n in a]; c = [np.sqrt(x * y) for x, y in zip(f, f[1:])]
        return ','.join('%d' % round(x * .917) for x in c), ','.join('%d' % round(64 * 256 / (x * .166)) for x in c)
    o += '/* engines: place, samples, 2^25 / (firings a second x 16) */\nstatic const Eng engs[] = { ' + ', '.join(rowsE) + ' };\nstatic const EngSet eng_sets[] = { ' + ', '.join('{%d,{%s},%d,%d,{%s},{%s}}' % ((len(s.split()), ','.join(str(ix[n]) for n in s.split()), lo, hi) + over(s.split())) for s, lo, hi in SETS) + ' };\n'
    open(os.path.join(ROOT, 'src/fx_data.h'), 'w').write(o); print(len(blob), 'bytes,', eo, 'without the engines')


main()
