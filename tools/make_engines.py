"""The engines (v3.16): real recordings of cars being revved, cut up so that the game can play them at any revs (sound.c, engine_plan).
   python3 -I tools/make_engines.py <folder with the recordings, NUMBER.bin>     -> art/sound/engines.bin, src/eng_data.h
An engine is not a short loop any more but a few seconds of real pulls on the gas and real lifts off it, with the place of every engine
cycle (two turns of the crank) marked. The game plays on through the recording at the speed that gives the revs it wants, and when the
recording's own revs have drifted too far from those, it fades over to another place at the right revs, in step with the cycle.
Marks come from following one line of the spectrum (track) and then its exact phase (marks)."""
import os, subprocess, sys
from multiprocessing import Pool
import numpy as np
from scipy.signal import resample_poly, stft
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); SR = 15768; OUT = 9460     # samples a second: read, stored
# engine: idle, top revs; [(recording, 1 on the gas / 0 off it, from, to (s), [(s, Hz of the line to follow)...], its periods in a cycle, other lines to look at, seconds to keep[, played slower: a bigger engine])]
SETS = [
    ('FOUR', 850, 6200, [(425384, 1, 7.6, 19.2, [(7.6, 48), (10, 72), (14, 128), (19.2, 190)], 4, (1, 1.25, 1.5, 2, 2.5), 4.4), (425384, 0, 19.9, 28.6, [(19.9, 186), (24, 112), (28.6, 38)], 4, (1, 1.25, 1.5, 2), 1.7),
                         (425384, 0, .3, 4.6, [(.3, 38), (4.6, 38)], 4, (1, 1.5, 2), .9)]),
    ('SPORT4', 1200, 7300, [(183654, 1, 5.2, 22.7, [(5.2, 77), (10, 125), (16, 186), (22.7, 249)], 4, (.75, 1, 1.25, 1.5, 2, 3), 4.6), (183654, 0, 23., 27.2, [(23, 245), (24, 165), (25.5, 100), (27.2, 58)], 4, (1, 1.5, 2), 1.9)]),
    ('FLAT4', 900, 4700, [(253283, 1, 24.4, 26.5, [(24.4, 45), (25.2, 95), (26.5, 132)], 4, (1, 1.5, 2, 2.5), 9), (253283, 1, 28., 31.5, [(28, 97), (30, 130), (31.5, 118)], 4, (1, 1.5, 2, 2.5), 1.6),
                          (253283, 0, 13.2, 17., [(13.2, 126), (14, 90), (15, 60), (17, 45)], 4, (1, 1.5, 2), 1.8)]),
    ('V8', 900, 6100, [(370277, 1, 3.1, 4.1, [(3.1, 135), (3.5, 215), (4.1, 318)], 8, (.25, .375, .5, .625, .75, 1), 9), (370277, 1, 5.3, 7., [(5.3, 190), (7., 425)], 8, (.5, .75, 1, 1.25), 9), (370277, 1, 10.3, 14.4, [(10.3, 280), (14.4, 405)], 8, (.5, .75, 1, 1.25), .9),
                       (370277, 0, 4.15, 5.15, [(4.15, 318), (5.15, 228)], 8, (.25, .375, .5, .625, .75, 1), 9), (370277, 0, 18.2, 20.2, [(18.2, 345), (20.2, 150)], 8, (.25, .5, .75, 1), 1.), (370277, 0, .2, 2.6, [(.2, 92), (2.6, 92)], 8, (.625, 1, 1.75, 2, 2.5), 1.)]),
    ('BIG8', 900, 5900, [(43485, 1, 1.5, 8.5, [(1.5, 147), (2.5, 153), (3.3, 170), (4.5, 205), (6, 248), (8.5, 250)], 4, (1, 1.25, 1.75, 2, 2.75, 3), 2.9, .8), (370277, 1, 3.1, 4.1, [(3.1, 135), (3.5, 215), (4.1, 318)], 8, (.25, .375, .5, .625, .75, 1), 9, .9),
                         (43485, 0, 9.3, 11.8, [(9.3, 235), (9.5, 200), (9.9, 165), (10.4, 149), (11.8, 144)], 4, (1, 1.25, 1.5, 1.75, 2), 1.1, .8), (370277, 0, .2, 2.6, [(.2, 92), (2.6, 92)], 8, (.625, 1, 1.75, 2, 2.5), .8, .9)]),
    ('SIX', 950, 7000, [(415276, 1, 1.6, 3.5, [(1.6, 85), (2.5, 190), (3.5, 300)], 6, (.5, 1, 1.5, 2), 9), (415276, 1, 4., 6., [(4, 200), (6, 357)], 6, (.5, 1, 1.5, 2), 9), (415276, 1, 6.4, 9.5, [(6.4, 250), (9.5, 357)], 6, (.5, 1, 1.5, 2), 1.4),
                        (415276, 0, 15.6, 27.6, [(15.6, 278), (18, 240), (20.5, 165), (24, 140), (27.6, 100)], 6, (.5, 1, 1.5, 2), 1.1), (415276, 0, .1, 1.1, [(.1, 74.5), (1.1, 74.5)], 8, (.25, .5, .75, 1, 1.5, 2), 9)]),
    ('V10', 1050, 7900, [(457560, 1, .85, 3.6, [(.85, 100), (2, 200), (2.8, 255), (3.6, 330)], 5, (1, 1.2, 1.4, 1.6, 2), 9), (457560, 1, 3.95, 5.65, [(3.95, 230), (5.65, 333)], 5, (1, 1.2, 1.4, 2), 9), (457560, 1, 5.95, 7.85, [(5.95, 255), (7.85, 315)], 5, (1, 1.2, 1.4, 2), 1.),
                        (457560, 0, 10.3, 14.4, [(10.3, 284), (14.4, 222)], 5, (1, 1.2, 1.4, 2), 1.1), (457560, 0, .05, .6, [(.05, 100), (.6, 100)], 10, (.5, 1, 1.5, 2.5), 9)]),
    ('DIESEL', 750, 4100, [(425397, 1, 11.8, 16.2, [(11.8, 50), (16.2, 108)], 4, (1, 1.5, 2, 2.5), 2.6), (425397, 1, 17., 27.6, [(17, 70), (22, 95), (27.6, 137)], 4, (1, 1.5, 2, 2.5), 2.4), (425397, 0, 30.2, 44., [(30.2, 98), (36, 83), (44, 75)], 4, (1, 1.5, 2, 2.5), .9), (425397, 0, 1., 4.8, [(1, 28), (4.8, 28)], 4, (1, 2), .9)]),
    ('TURBO6', 1200, 7200, [(496171, 1, 2.5, 3.9, [(2.5, 110), (3.9, 215)], 6, (1, 2, 3), 9), (496171, 1, 11.2, 18., [(11.2, 164), (18, 182)], 6, (.667, 1, 1.333, 2), .7), (496171, 1, 18., 25.4, [(18, 182), (20, 215), (22, 290), (25.4, 425)], 6, (.667, 1, 1.333, 2), 3.2),
                           (496171, 0, 25.8, 29., [(25.8, 410), (27, 240), (29, 105)], 6, (1, 1.333, 2), 1.9)]),
]
BINS, BIN0, BINW = 96, 600, 80


def load(d, k):
    r = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', os.path.join(d, '%d.bin' % k), '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(r, '<f4').astype('f8')


def track(x, path, harm, n, hop=128, tol=.22):
    f, t, Z = stft(x, SR, nperseg=n, noverlap=n - hop, nfft=n * 4); S = np.log(np.abs(Z) + 1e-5); S -= np.median(S, 0); T = np.arange(len(t))
    g = np.exp(np.interp(t, [a for a, _ in path], [np.log(b) for _, b in path])); off = np.linspace(-tol, tol, 161); C = np.zeros((len(t), 161)); K = 3
    for i in range(161):
        for h in harm:
            b = g * np.exp(off[i]) * h / f[1]; j = np.minimum(b.astype(int), len(f) - 2); w = b - j; C[:, i] += (S[j, T] * (1 - w) + S[j + 1, T] * w) / len(harm)
    D = C[0]; B = np.zeros(C.shape, int)
    for k in T[1:]:
        st = np.stack([np.roll(D, s) - .15 * abs(s) for s in range(-K, K + 1)]); st[:, :K] = -1e9; st[:, -K:] = -1e9; a = st.argmax(0); B[k] = np.arange(161) - (a - K); D = st.max(0) + C[k]
    i = int(D.argmax()); P = [i]
    for k in T[:0:-1]: i = int(np.clip(B[k][i], 0, 160)); P.append(i)
    return t, np.convolve(np.pad(g * np.exp(off[np.array(P[::-1])]), 4, 'edge'), np.ones(9) / 9, 'valid')


def marks(x, t, F, div):
    n = np.arange(len(x)); ph = np.cumsum(np.interp(n / SR, t, F)) / SR; w = np.hanning(1201); w /= w.sum()
    cor = np.unwrap(np.angle(np.convolve(x * np.exp(-2j * np.pi * ph), w, 'same'))) / (2 * np.pi); cor = np.convolve(np.pad(cor, 600, 'edge'), np.ones(1201) / 1201, 'valid')
    c = np.maximum.accumulate((ph + cor) / div + n * 1e-9); return np.interp(np.arange(int(np.ceil(c[0])), int(c[-1]) + 1), c, n)


NC, WC = 1024, 8                                                                # samples a cycle while cleaning; cycles in a window
def frames(x, m):
    """the recording laid out by engine cycle, so that all the engine makes stands at whole orders: short spectra, one a cycle pair"""
    n = len(m) - 1; c = np.arange(-WC, n + WC); c = np.abs(c); c = np.where(c > n - 1, 2 * (n - 1) - c, c).clip(0, n - 1); u = np.arange(NC) / NC; y = resample_poly(x, 4, 1); t = np.arange(len(y))
    z = np.concatenate([np.interp((m[i] + u * (m[i + 1] - m[i])) * 4, t, y) for i in c]); w = np.sqrt(np.hanning(NC * WC + 1)[:-1]); k = np.arange(0, len(z) - NC * WC + 1, NC * 2)
    return np.array([np.fft.rfft(z[i:i + NC * WC] * w) for i in k]), SR / np.diff(m)[c[np.minimum(k // NC + WC // 2, len(c) - 1)]], len(z)


K = NC // 2 - 1
def orders(X, rate):
    """how loud each order is, moment by moment, with only what turns with the engine counted. Wind, rollers, fans and hiss lie between the
    orders as much as on them: how much is there is taken away."""
    P = np.abs(X) ** 2; o = np.arange(1, K) * WC; on = sum(P[:, o + i] for i in (-1, 0, 1)); off = sum(P[:, o + i] for i in (-5, -4, -3, 3, 4, 5)) / 2
    f = np.arange(1, K)[None] * rate[:, None]; q = np.maximum(on - 1.5 * off, 0) / (1 + (55 / f) ** 6) / (1 + (f / 3700) ** 16) * (np.maximum(f, 80) / 300) ** .6
    return q / q.sum(1, keepdims=True), np.maximum(on - off, 0).sum() / P[:, :K * WC].sum()


def one(a):
    d, (k, on, t0, t1, path, div, harm) = a[0], a[1][:7]; x = load(d, k)[int(t0 * SR):int(t1 * SR)]; t, F = track(x, [(u - t0, v) for u, v in path], harm, 3072 if t1 - t0 > 1.5 else 2048 if t1 - t0 > .8 else 1536)
    m = marks(x, t, F, div); m = m[(m > 0) & (m < len(x) - 1)]; return m, frames(x, m)


def engine(a):
    """An engine's sound at any revs, on and off the gas, is the mean of its recordings at about those revs (a moment's own ups and downs would
    warble), written as one short loop per step of revs. All loops have the same phases, so one runs into the next without a seam."""
    d, (name, idle, red, cs) = a; got = {0: [], 1: []}; ref = None; note = ''; rng = np.random.default_rng(5); raw = b''; mk = []; left = []; on = []; rpm = []
    for c in cs:
        m, (X, rate, size) = one((d, c)); slow = (c + (1,))[8]; A, share = orders(X, rate); got[c[1]].append((rate * 120 * slow, A)); note += ' %d:%d%%' % (c[0], share * 100)
        if ref is None: j = int(np.abs(rate - rate[0] * (rate[-1] / rate[0]) ** .5).argmin()); ref = np.angle(X[j:j + 3, WC:K * WC:WC].mean(0))
    for o, ratio, secs in (0, 1.13, .085), (1, 1.10, .12):
        r = np.concatenate([g[0] for g in got[o]]); A = np.concatenate([g[1] for g in got[o]]); n = int(np.ceil(np.log(red / idle) / np.log(ratio))) + 1
        for i in range(n):
            N = round(OUT * 120 / (idle * (red / idle) ** (i / (n - 1)))); R = OUT * 120 / N; e = np.abs(np.log(r / R)); w = np.exp(-((e - e.min()) / .09) ** 2 / 2); a = np.sqrt((A * w[:, None]).sum(0) / w.sum()); still = not o and not i
            a[a < a.max() * .003] = 0; k = np.arange(1, K); cyc = np.zeros(K + 1, complex); cyc[1:K] = a * np.exp(1j * ref); y = np.fft.irfft(cyc, NC); loops = max(2, round((.45 if still else secs) * OUT / N))
            T = N * loops; u = np.arange(T * 4) / (N * 4); y = np.interp(u % 1, np.arange(NC + 1) / NC, np.append(y, y[0])); knots = rng.normal(0, .06 if still else .025, loops * 4); y = y / np.sqrt((y ** 2).mean()) * (1 + np.interp(u * 4, np.arange(loops * 4 + 1), np.append(knots, knots[0])))
            y = np.tanh(y * .7); y = resample_poly(np.tile(y, 3), 1, 4)[T:2 * T]; y = y - y.mean(); y = y / np.sqrt((y ** 2).mean()) * .56
            at = len(raw); y = np.append(y, y[:180]); raw += np.clip(np.round(y * 112) + 128, 1, 255).astype('u1').tobytes()                 # (the mixer may read a refresh past the end)
            mk += [at + N * j for j in range(loops + 1)]; left += [loops - j for j in range(loops)] + [128 + loops]; on += [o] * (loops + 1); rpm += [R] * loops + [0]
    return raw, mk, left, np.array(on), np.array(rpm), note


def main():
    d = sys.argv[1]
    with Pool(3) as p: R = p.map(engine, [(d, s) for s in SETS], chunksize=1)
    blob = b''; rows = []; M = []; L = []; SK = []
    for (name, idle, red, cs), (raw, mk, left, on, rpm, note) in zip(SETS, R):
        raw += bytes([128]) * (8 + -len(raw) % 4); assert len(raw) < 65536, (name, len(raw)); first = np.array([j for j in range(len(mk)) if not rpm[j] == 0 and (j == 0 or rpm[j - 1] == 0)])
        for mode in (0, 1):
            ok = first[on[first] == mode]; SK += [int(ok[np.abs(np.log(rpm[ok] / (BIN0 + (b + .5) * BINW))).argmin()]) for b in range(BINS)]
        rows.append('{%d,%d,%d,%d}' % (len(blob), len(M), idle, red)); M += mk; L += left; blob += raw
        print('%-7s %6d bytes, %d loops; engine in the recordings:%s' % (name, len(raw), len(first), note))
    open(os.path.join(ROOT, 'art/sound/engines.bin'), 'wb').write(blob); num = lambda a: ','.join('%d' % v for v in a)
    o = '/* written by tools/make_engines.py */\n#define ENG_BINS %d\n#define ENG_BIN0 %d\n' % (BINS, BIN0)
    o += '/* an engine: its samples, its first mark, idle and top revs; a mark: where a cycle starts; how many follow in its loop (128 + n: the end, n back to the start); the loop for which revs (off, on the gas) */\n'
    o += 'static const Eng engs[NENG] = { ' + ', '.join(rows) + ' };\nstatic const u16 eng_mark[] = { ' + num(M) + ' };\nstatic const u8 eng_left[] = { ' + num(L) + ' };\nstatic const u16 eng_seek[NENG][2][ENG_BINS] = { ' + num(SK) + ' };\n'
    open(os.path.join(ROOT, 'src/eng_data.h'), 'w').write(o); print(len(blob), 'bytes')


main()
