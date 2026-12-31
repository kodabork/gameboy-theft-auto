"""Takes a full song apart into phrases and keeps only the few that differ; the game plays them in the song's own order, so a
three-minute song needs about half a minute of sound.
   python3 -I tools/songform.py <song.mp3> <out dir> <name> <seconds to keep> [skip seconds] [full]
   -> <name>.wav   the phrases kept, one after the other (44.1 kHz mono)
      <name>.json  beats a phrase, length of each phrase (s), order of play, tempo
      <name>-full.wav   the whole song as the game will play it, to listen to"""
import json, os, subprocess, sys, wave
import numpy as np
SR, HOP = 44100, 441


def load(p):
    r = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', p, '-ac', '1', '-ar', str(SR), '-f', 's16le', '-'], capture_output=True, stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(r, '<i2').astype('f4') / 32768


def frames(x):
    n = (len(x) - 4096) // HOP; W = np.hanning(4096).astype('f4'); f = np.fft.rfftfreq(4096, 1 / SR); e = np.geomspace(50, 10000, 49); b = np.searchsorted(e, f) - 1
    pc = np.where((f > 80) & (f < 2500), np.round(12 * np.log2(np.maximum(f, 1) / 440)) % 12, -1).astype(int); B = np.zeros((len(f), 60), 'f4')
    for k in range(48): B[b == k, k] = 1
    for k in range(12): B[pc == k, 48 + k] = 1
    F = np.empty((n, 60), 'f4')
    for a in range(0, n, 512):
        i = np.arange(a, min(n, a + 512)); F[a:a + len(i)] = np.abs(np.fft.rfft(x[i[:, None] * HOP + np.arange(4096)] * W)).astype('f4') @ B
    L = np.log1p(F[:, :48] * 20); D = np.maximum(0, np.diff(L, axis=0, prepend=L[:1]))
    return L, F[:, 48:], D.sum(1), D[:, :14].sum(1)


def beats(on):
    """tempo by autocorrelation, then the beats one by one (dynamic programming), so a live drummer may drift"""
    o = on - np.convolve(on, np.ones(101) / 101, 'same'); o = o / o.std(); n = len(o); a = np.fft.irfft(np.abs(np.fft.rfft(o, 2 * n)) ** 2)[:1600]; best = (-9, 0)
    for bpm in np.arange(72, 168, .1):
        k = np.arange(1, int(1500 * bpm / 6000)) * 6000 / bpm; v = np.interp(k, np.arange(1600), a).mean() * np.exp(-.5 * (np.log2(bpm / 112) / .6) ** 2); best = max(best, (v, bpm))
    p = 6000 / best[1]; o = np.convolve(o, np.hanning(7) / 3.5, 'same'); S = o.copy(); B = np.full(n, -1); g = np.arange(int(p * .6), int(p * 1.6)); pen = -120 * np.log(g / p) ** 2
    for t in range(g[-1], n):
        v = S[t - g] + pen; k = v.argmax(); S[t] = o[t] + v[k]; B[t] = t - g[k]
    t = n - int(p) + int(S[-int(p):].argmax()); r = []
    while t >= 0: r.append(t); t = B[t]
    return np.array(r[::-1]), best[1]


def main():
    src, out, name, keep = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4]); skip = float(sys.argv[5]) if len(sys.argv) > 5 else 0
    x = load(src); x = x[int(skip * SR):]; e = np.abs(x).reshape(-1)[:len(x) // 4410 * 4410].reshape(-1, 4410).max(1); on_ = np.where(e > .02 * e.max())[0]; x = x[on_[0] * 4410:(on_[-1] + 1) * 4410]; x = x[:int(270 * SR)]
    L, C, on, lo = frames(x); bt, bpm = beats(on); nb = len(bt) - 1
    P = 16                                                                 # beats a phrase: four bars
    if P * 60 / bpm > 11: P = 8
    m = lambda M, f=np.mean: np.stack([f(M[bt[i]:bt[i + 1]], 0) for i in range(nb)])
    LB, CB, loB, lv = m(L), m(C), np.array([lo[max(0, t - 3):t + 5].max() for t in bt[:nb]]), m(L).mean(1)
    LZ = (LB - LB.mean(0)) / (LB.std() + 1e-6); CZ = CB / (np.linalg.norm(CB, axis=1, keepdims=True) + 1e-6); F = np.concatenate([LZ / 3, CZ * 1.6], 1)
    nov = np.zeros(nb)
    for i in range(8, nb - 8): nov[i] = np.linalg.norm(F[i:i + 8].mean(0) - F[i - 8:i].mean(0))
    ch = np.r_[0, np.linalg.norm(np.diff(CZ, axis=0), axis=1)]              # chords change on the first beat of a bar
    sc = [(nov[k::P].mean() * 1.2 + .35 * nov[k::P].max() + .25 * loB[k % 4::4].mean() / (loB.mean() + 1e-6) + .8 * ch[k % 4::4].mean(), k) for k in range(P)]; off = max(sc)[1]
    N = (nb - off) // P; ph = [off + P * i for i in range(N)]
    V = np.stack([F[p:p + P] for p in ph]); D = np.sqrt(((V[:, None] - V[None]) ** 2).sum(3)).mean(2)       # how different two phrases are
    E = np.array([lv[p:p + P].mean() for p in ph]); D = D / np.median(D[~np.eye(N, dtype=bool)])
    tail = lambda i: F[ph[i] + P - 2:ph[i] + P]; head = lambda i: F[ph[i]:ph[i] + 2]
    J = np.array([[0 if b == a + 1 or a == N - 1 else np.sqrt(((head(b) - head(a + 1)) ** 2).sum(1)).mean() for b in range(N)] for a in range(N)]); J = J / (np.median(J[J > 0]) + 1e-6)
    dur = P * 60 / bpm; K = max(2, int(round(keep / dur))); K = min(K, N); use = [i for i in range(N) if E[i] > .45 * np.median(E)]; loudp = np.maximum(0, np.median(E) - E) / np.median(E)
    def cost(S, back=False):
        """best stored phrase for each place in the song, by dynamic programming over the joins"""
        S = list(S); c = np.zeros(len(S)); bk = []
        for t in range(N):
            loc = np.array([D[t, s] + .8 * loudp[s] for s in S])
            if t == 0: c = loc; continue
            tr = np.array([[c[a] + .45 * J[S[a], S[b]] + (.9 if a == b else 0) for a in range(len(S))] for b in range(len(S))]); k = tr.argmin(1); bk.append(k); c = tr.min(1) + loc
        if not back: return c.min() / N
        q = [int(c.argmin())]
        for k in bk[::-1]: q.append(int(k[q[-1]]))
        return c.min() / N, [S[i] for i in q[::-1]]
    rng = np.random.default_rng(1); best = (9e9,)
    for tr in range(6):
        S = set(rng.choice(use, min(K, len(use)), replace=False).tolist()); c = cost(S); go = True
        while go:
            go = False
            for s in list(S):
                for r in use:
                    if r in S: continue
                    T = (S - {s}) | {r}; d = cost(T)
                    if d < c - 1e-6: S, c, go = T, d, True; break
                if go: break
        best = min(best, (c, sorted(S)))
    S = best[1]
    def play(S):
        """the order of play: as in the song, but a phrase should not come back right after the next one if another fits as well"""
        k = len(S); loc = np.array([[D[t, s] + .8 * loudp[s] for s in S] for t in range(N)]); tr = np.array([[.45 * J[a, b] + (.9 if a == b else 0) for b in S] for a in S])
        c = loc[0][:, None] + tr + loc[1][None]; bk = []
        for t in range(2, N):
            z = c[:, :, None] + tr[None] + loc[t][None, None] + .4 * np.eye(k)[:, None, :]; bk.append(z.argmin(0)); c = z.min(0)
        a, b = np.unravel_index(c.argmin(), c.shape); q = [b, a]
        for m_ in bk[::-1]: q.append(m_[q[-1], q[-2]])
        return c.min() / N, [S[i] for i in q[::-1]]
    c, order = play(S)
    t0 = lambda b: int(bt[b]) * HOP + 2048 - int(.010 * SR); fd = int(.016 * SR); seg = {}
    for s in S: a, b = max(0, t0(ph[s])), t0(ph[s] + P); seg[s] = (a, b)
    def write(p, y): w = wave.open(p, 'wb'); w.setparams((1, 2, SR, 0, 'NONE', '')); w.writeframes((np.clip(y, -1, 1) * 32767).astype('<i2').tobytes()); w.close()
    os.makedirs(out, exist_ok=True); b_ = os.path.join(out, name)
    # each phrase is kept with a little of what follows it, for the fade into a phrase that did not follow it in the song
    write(b_ + '.wav', np.concatenate([x[seg[s][0]:seg[s][1] + fd] for s in S]))
    if 'full' in sys.argv:
        y = np.zeros(sum(seg[s][1] - seg[s][0] for s in order) + fd, 'f4'); at = 0
        for i, s in enumerate(order):
            a, b = seg[s]; z = x[a:b + fd].copy(); r = np.linspace(0, 1, fd); nat = i and order[i - 1] + 1 == s
            z[:fd] *= r; z[-fd:] *= 1 - r[:len(z[-fd:])]; y[at:at + len(z)] += z; at += b - a
        write(b_ + '-full.wav', y)
    lens = [(seg[s][1] - seg[s][0]) / SR for s in S]; json.dump({'bpm': round(bpm, 2), 'beats': P, 'fade': fd / SR, 'len': lens, 'order': [S.index(s) for s in order], 'start': [seg[s][0] / SR for s in S]}, open(b_ + '.json', 'w'))
    print('%-12s %.1f bpm, %d phrases of %d beats, kept %d = %.1f s, plays %.0f s, fit %.2f: %s' % (name, bpm, N, P, len(S), sum(lens), sum(seg[s][1] - seg[s][0] for s in order) / SR, c, ' '.join('ABCDEFGHIJKLMNOP'[S.index(s)] for s in order)), flush=True)


if __name__ == '__main__': main()
