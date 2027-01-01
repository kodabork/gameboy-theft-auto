"""Mastering for the GBA's small speaker (make_music.py)."""
import numpy as np
RATE, FR = 16777216 / 1064, 264                            # 15768 Hz: 264 samples a screen refresh


def bell(f, f0, w, db): return 10 ** (db / 20 * np.exp(-(np.log2(np.maximum(f, 1) / f0) / w) ** 2))


def master(x, loud=.19, sr=44100):
    """x at `sr` Hz, a loop. Everything wraps round, so the loop has no seam."""
    n = int(round(len(x) * RATE / sr / FR)) * FR        # whole refreshes: under 0.1% off tempo
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / sr)
    low = np.fft.irfft(X * (f < 160), len(x))              # the speaker has no bass: give it the bass's overtones
    h = np.tanh(low / (np.abs(low).max() + 1e-9) * 3) ** 2; H = np.fft.rfft(h) * ((f > 120) & (f < 700))
    X = X + H * (np.sqrt((low ** 2).mean()) / (np.sqrt((np.fft.irfft(H, len(x)) ** 2).mean()) + 1e-9)) * .4
    g = 1 / np.sqrt(1 + (75 / np.maximum(f, 1)) ** 4) * bell(f, 110, .8, -2) * bell(f, 2400, 1.0, 1.5) * bell(f, 5500, .7, 2.5)
    g *= 1 / np.sqrt(1 + (f / 7300) ** 24)
    X = (X * g)[:n // 2 + 1]
    y = np.fft.irfft(X, n) * n / len(x)
    y = y / (np.sqrt((y ** 2).mean()) + 1e-9) * loud
    # compressor: 3:1 over the mean level, 5 ms attack, 120 ms release, run twice round so the start fits the end
    e = 0.; ga = np.empty(n); a, r = 1 - np.exp(-1 / (.005 * RATE)), 1 - np.exp(-1 / (.12 * RATE)); p = np.abs(y)
    for k in range(2):
        for i in range(n):
            d = p[i] - e; e += d * (a if d > 0 else r); ga[i] = e
    y = y * (np.maximum(ga, loud * .8) / (loud * .8)) ** (-.45)
    y = y / (np.sqrt((y ** 2).mean()) + 1e-9) * loud
    t = np.abs(y); k = .72; y = np.where(t > k, np.sign(y) * (k + (1 - k) * np.tanh((t - k) / (1 - k))), y) * .96   # soft ceiling
    return y
