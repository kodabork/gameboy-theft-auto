# Minimal Radiance .hdr (RGBE, new-style RLE) reader -> float32 (H, W, 3) linear light
import numpy as np
def read_hdr(path):
    data = open(path, 'rb').read()
    i = data.index(b'\n\n') + 2
    j = data.index(b'\n', i); res = data[i:j].split(); H, W = int(res[1]), int(res[3]); i = j + 1
    out = np.zeros((H, W, 4), np.uint8)
    for y in range(H):
        assert data[i] == 2 and data[i + 1] == 2, 'only RLE scanlines supported'
        i += 4
        for c in range(4):
            x = 0
            while x < W:
                n = data[i]; i += 1
                if n > 128:
                    n -= 128; out[y, x:x + n, c] = data[i]; i += 1
                else:
                    out[y, x:x + n, c] = np.frombuffer(data[i:i + n], np.uint8); i += n
                x += n
    e = out[..., 3].astype(np.int32)
    f = np.where(e > 0, np.ldexp(1.0, e - 136), 0).astype(np.float32)
    return out[..., :3].astype(np.float32) * f[..., None]
