"""Cuts steady engine loops out of recordings of real cars (all CC0, see art/sound/CREDITS.md).
   python3 -I tools/engines.py <folder with <id>.wav> <out dir>     -> engines.bin, engines.json
Every loop is a whole number of engine cycles at one pitch, 8 bit, 31536 Hz (twice the mixer's rate: it picks the
nearest sample). The game slides the pitch of the nearest loop and fades from loop to loop as the revs change."""
import json, os, subprocess, sys
from multiprocessing import Pool
import numpy as np
SR = 2 * 16777216 / 1064
# name: recording, from, to (s), firing frequency lowest/highest (Hz), firings per engine cycle, seconds, brightness (dB at 3 kHz)
LOOPS = {
    'four1': ('162507', 0, 1.8, 38, 50, 4, .55, 4), 'four2': ('162510', 0, 4, 78, 98, 4, .45, 3), 'four3': ('162501', 1.0, 1.6, 115, 185, 4, .30, 5),
    'four4': ('162513', 0, 1.6, 195, 220, 4, .33, 0),
    'v8a': ('370277', .3, 2.7, 50, 66, 8, .60, 2), 'v8b': ('127981', .35, 1.25, 130, 190, 8, .30, 0), 'v8c': ('205505', 1.2, 1.72, 215, 260, 8, .26, 5),
    'v8d': ('370277', 10.4, 12.6, 270, 350, 8, .34, 2), 'v8e': ('370277', 13.2, 14.5, 350, 425, 8, .32, 2),
    'spa': ('90404', 2.9, 4.2, 48, 75, 6, .50, 6), 'spb': ('90404', 5.0, 6.05, 115, 150, 6, .34, 6), 'spc': ('205505', 2.9, 4.6, 390, 445, 8, .34, 4),
    'dia': ('401552', 0, 3, 25, 31, 4, .56, 2), 'dib': ('401555', 0, 2.7, 60, 75, 4, .40, 1), 'dic': ('401551', 0, 2, 98, 114, 4, .32, 0)}


def load(p, s, e):
    r = subprocess.run(['ffmpeg', '-v', 'quiet', '-ss', str(max(0, s - .2)), '-t', str(e - s + .4), '-i', p, '-ac', '1', '-ar', '31536', '-f', 's16le', '-'], capture_output=True, stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(r, '<i2') / 32768.


def track(x, lo, hi, hop=315, W=3150):
    x = np.pad(x, W // 2); n = (len(x) - W) // hop + 1; w = np.hanning(W)
    X = np.abs(np.fft.rfft(np.stack([x[i * hop:i * hop + W] * w for i in range(n)]), 8 * W)); L = np.log1p(X / (np.median(X, 1, keepdims=True) + 1e-9))
    fr = np.geomspace(lo, hi, 200); b = SR / (8 * W); at = lambda f: np.stack([np.interp(f / b, np.arange(L.shape[1]), l) for l in L])
    S = sum((at(fr * k) - .5 * at(fr * (k - .5)) - .5 * at(fr * (k + .5))) / k ** .5 for k in range(1, 7)); D = S[0]; B = []; m = np.arange(200)
    for s in S[1:]:
        c = np.stack([np.where((m + j >= 0) & (m + j < 200), D[np.clip(m + j, 0, 199)] - .5 * abs(j), -1e9) for j in range(-6, 7)]); k = c.argmax(0); B.append(k - 6); D = c.max(0) + s
    q = [int(D.argmax())]
    for b_ in B[::-1]: q.append(int(np.clip(q[-1] + b_[q[-1]], 0, 199)))
    f = fr[np.array(q[::-1])]; k = np.ones(5) / 5; return np.convolve(np.pad(f, 2, 'edge'), k, 'valid')


def make(a):
    d, name = a; rec, s, e, lo, hi, cyc, want, br = LOOPS[name]
    x = load(os.path.join(d, rec + '.wav'), s, e); X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / np.sqrt(1 + (45 / np.maximum(f, 1)) ** 4) / np.sqrt(1 + (f / 6500) ** 12) * 10 ** (br / 20 * np.exp(-(np.log2(np.maximum(f, 1) / 2500) / 1.3) ** 2))
    x = np.fft.irfft(X * g, len(x)); t = track(x, lo, hi); fi = np.interp(np.arange(len(x)), np.arange(len(t)) * 315, t)
    fm = float(np.median(fi)); ph = np.cumsum(fi / SR); y = np.interp(np.arange(int(ph[-1] / fm * SR)) * fm / SR, ph, x)      # one steady pitch
    env = np.sqrt(np.convolve(y ** 2, np.ones(4000) / 4000, 'same')) + 1e-5; y = y / env                                       # and one level
    w = 1400; best = (-9, 0, 0, 0); per = cyc * SR / fm; m0 = max(1, int(round(want * SR / per))); a0 = int(.12 * SR)
    for m in range(max(1, m0 - 2), m0 + 3):
        for n in range(int(m * per * .985), int(m * per * 1.015) + 1, 2):
            lim = len(y) - a0 - n - w
            if lim < a0 + w: continue
            for i in range(a0 + w, lim, 160):
                u, v = y[i - w:i + w], y[i + n - w:i + n + w]; c = np.dot(u, v) / np.sqrt(np.dot(u, u) * np.dot(v, v))
                if c > best[0]: best = (c, i, n, m)
    c, i, n, m = best; z = y[i:i + n].copy(); k = 1200; h = np.linspace(0, 1, k); z[-k:] = z[-k:] * (1 - h) + y[i - k:i] * h
    z -= z.mean(); z = z / np.sqrt((z ** 2).mean()); z = np.tanh(z / 2.6) * 2.6; z *= 30 / np.sqrt((z ** 2).mean()); z = np.clip(np.round(z), -127, 127)
    ff = m * cyc * SR / n; F = np.fft.rfft(z); q = np.angle(F[m * cyc]) if m * cyc < len(F) else 0; z = np.roll(z, int(round(q / (2 * np.pi) * n / (m * cyc))))   # firings line up between loops
    return name, z.astype('i1'), ff, cyc, '%-6s %.1f Hz firing, %d cycles, %d samples (%.2f s), match %.2f' % (name, ff, m, n, n / SR, c)


if __name__ == '__main__':
    d, out = sys.argv[1:3]; os.makedirs(out, exist_ok=True); blob = b''; J = {}
    with Pool(4) as P:
        for name, z, ff, cyc, msg in P.imap(make, [(d, n) for n in LOOPS]):
            print(msg, flush=True); J[name] = {'off': len(blob), 'len': len(z), 'fire': ff, 'cyc': cyc}; blob += z.tobytes()
    open(os.path.join(out, 'engines.bin'), 'wb').write(blob); json.dump(J, open(os.path.join(out, 'engines.json'), 'w'), indent=0); print(len(blob), 'bytes')
