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
BINS, BIN0, BINW, PICKS = 24, 600, 320, 6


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


def clean(X, rate, size, ref):
    """only what turns with the engine stays. Wind, rollers, fans and hiss lie between the orders as much as on them: how much is there
    says how much to take away on them. Each order also gets one steady phase, or the echoes of the place swirl when two pieces are mixed."""
    K = NC // 2 - 1; P = np.abs(X) ** 2; o = np.arange(1, K) * WC; on = sum(P[:, o + i] for i in (-1, 0, 1)); off = sum(P[:, o + i] for i in (-5, -4, -3, 3, 4, 5)) / 2
    def even(q, n, ax):                                                       # a running mean over 2n + 1
        n = min(n, (q.shape[ax] - 1) // 2); return np.apply_along_axis(lambda r: np.convolve(np.pad(r, n, 'edge'), np.ones(2 * n + 1) / (2 * n + 1), 'valid'), ax, q)
    off = even(even(off, 8, 0), 2, 1); s = even(on, 8, 0); g = np.clip(1 - 1.5 * off / (s + 1e-12), 0, 1); g = g * np.clip((g - .2) / .2, 0, 1)      # slowly, or the faint ones flicker
    f = np.arange(1, K)[None] * rate[:, None]; g = g / np.sqrt(1 + (55 / f) ** 6) / np.sqrt(1 + (f / 3700) ** 16) * (np.maximum(f, 80) / 300) ** .3
    ph = np.exp(1j * (ref[None] - np.angle(X[:, o]))); Y = np.zeros_like(X)
    q = 1 - np.clip(1 - 5 * off / (s + 1e-12), 0, 1); w = np.sqrt(np.hanning(NC * WC + 1)[:-1]); sh = np.fft.fft(w)[[-2, -1, 0, 1, 2]] / w.sum()      # the nearer to the noise, the more its own unsteadiness is evened out
    A = np.sqrt(np.maximum(even(np.abs(X[:, o]) ** 2, 4, 0), 0)) * np.exp(1j * ref)[None]
    for i in (-2, -1, 0, 1, 2): Y[:, o + i] = g * (X[:, o + i] * ph * (1 - q) + A * sh[i + 2] * q)
    lv = np.sqrt((np.abs(Y) ** 2).sum(1)); Y *= (1 / (lv + .05 * lv.max()) ** .9)[:, None]
    z = np.zeros(size)
    for i, r in enumerate(Y): z[i * NC * 2:i * NC * 2 + NC * WC] += np.fft.irfft(r, NC * WC) * w
    return z[WC * NC:-WC * NC], (s * np.clip(1 - off / (s + 1e-12), 0, 1)).sum() / P[:, :K * WC].sum()


def one(a):
    d, (k, on, t0, t1, path, div, harm) = a[0], a[1][:7]; x = load(d, k)[int(t0 * SR):int(t1 * SR)]; t, F = track(x, [(u - t0, v) for u, v in path], harm, 3072 if t1 - t0 > 1.5 else 2048 if t1 - t0 > .8 else 1536)
    m = marks(x, t, F, div); m = m[(m > 0) & (m < len(x) - 1)]; return m, frames(x, m)


def engine(a):
    d, cs = a; out = []; ref = None
    for i, c in enumerate(cs):
        k, on, t0, t1, path, div, harm, keep, slow = (c + (1,))[:9]; m, (X, rate, size) = one((d, c))
        if ref is None: j = int(np.abs(rate - rate[0] * (rate[-1] / rate[0]) ** .5).argmin()); ref = np.angle(X[j:j + 3, WC:(NC // 2 - 1) * WC:WC].mean(0))
        y, share = clean(X, rate, size, ref); P = np.diff(m); n = len(P); cyc = [(i, i, 0.) for i in range(n)]
        if (m[-1] - m[0]) / SR > keep * 1.1:                                   # keep stretches of half a second and leave out what lies between, faded over four cycles
            T = (m[-1] - m[0]) / SR; parts = max(2, round(keep / .5)); cyc = []
            for q in range(parts):
                lo = m[0] + q * (T - keep / parts) / (parts - 1) * SR; i = int(np.searchsorted(m, lo)); j = min(n - 4, int(np.searchsorted(m, lo + keep / parts * SR)))
                if q: p = cyc[-1][0] + 1; cyc += [(min(p + s, n - 1), min(i + s, n - 1), (s + .5) / 4) for s in range(4)]; i += 4
                cyc += [(s, s, 0.) for s in range(i, j)]
        mk = [0.]
        for a, b, w in cyc: mk.append(mk[-1] + (P[a] * (1 - w) + P[b] * w) * OUT / SR / slow)
        mk = np.array(mk); N = int(mk[-1]); pos = np.arange(N * 4) / 4; c = np.searchsorted(mk, pos, 'right') - 1; fr = (pos - mk[c]) / np.diff(mk)[c]; A, B, V = np.array(cyc, dtype=float).T
        at = lambda I: np.interp((I[c] + fr) * NC, np.arange(len(y)), y); z = at(A) * (1 - V[c]) + at(B) * V[c]
        z = np.tanh(z / np.sqrt((z ** 2).mean()) * .7); z = resample_poly(z, 1, 4); out.append((k, on, z / np.quantile(np.abs(z), .998), mk, share))
    return out


def main():
    d = sys.argv[1]
    with Pool(3) as p: R = p.map(engine, [(d, s[3]) for s in SETS], chunksize=1)
    blob = b''; rows = []; M = []; L = []; SK = []
    for (name, idle, red, cs), segs in zip(SETS, R):
        base = len(blob); mk = []; left = []; on = []; rpm = []; data = []
        for k, o, y, m, share in segs:
            print('   %d: %d%% of the sound was the engine' % (k, share * 100))
            e = len(b''.join(data)); data.append(np.clip(np.round(y * 112) + 128, 1, 255).astype('u1').tobytes()); n = len(m); mk += [e + v for v in m]; left += [min(255, n - 1 - j) for j in range(n)]; on += [o] * n
            g = np.diff(m); g = np.convolve(np.pad(g, (2, 2), 'edge'), np.ones(4) / 4, 'valid')[:n]; rpm += list(OUT * 120 / g)
        raw = b''.join(data); raw += bytes([128]) * (8 + -len(raw) % 4); assert len(raw) < 65536, (name, len(raw)); rpm = np.array(rpm); left = np.array(left); on = np.array(on); sk = []
        for mode in (0, 1):
            ok = np.nonzero((on == mode) & (left >= 5 + rpm / 1000))[0]
            for b in range(BINS):
                c = BIN0 + (b + .5) * BINW; er = np.abs(np.log(rpm[ok] / c) + (.02 if mode else -.02)); near = ok[er <= max(er.min() + .02, .05)]; sk += [int(near[int((z + .5) * len(near) / PICKS)]) for z in range(PICKS)]
        rows.append('{%d,%d,%d,%d}' % (base, len(M), idle, red)); M += [round(v) for v in mk]; L += list(left); SK += sk; blob += raw
        print('%-7s %6d bytes, %3d cycles, on the gas %d..%d, off %d..%d' % (name, len(raw), len(mk), rpm[on == 1].min(), rpm[on == 1].max(), rpm[on == 0].min(), rpm[on == 0].max()))
    open(os.path.join(ROOT, 'art/sound/engines.bin'), 'wb').write(blob); num = lambda a: ','.join('%d' % v for v in a)
    o = '/* written by tools/make_engines.py */\n#define ENG_BINS %d\n#define ENG_BIN0 %d\n#define ENG_PICKS %d\n' % (BINS, BIN0, PICKS)
    o += '/* an engine: its samples, its first mark, idle and top revs; a mark: where a cycle starts; how many follow in the same piece; where to go for which revs (off, on the gas) */\n'
    o += 'static const Eng engs[NENG] = { ' + ', '.join(rows) + ' };\nstatic const u16 eng_mark[] = { ' + num(M) + ' };\nstatic const u8 eng_left[] = { ' + num(L) + ' };\nstatic const u16 eng_seek[NENG][2][ENG_BINS][ENG_PICKS] = { ' + num(SK) + ' };\n'
    open(os.path.join(ROOT, 'src/eng_data.h'), 'w').write(o); print(len(blob), 'bytes')


main()
