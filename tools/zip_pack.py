"""The last squeeze for everything in the sprite pack that is unpacked before it is drawn (v3.17).

   python3 tools/zip_pack.py in.bin out.bin       (src/assets.c and .h must be the pack's)

Until here such pictures are streams of whole bytes (car_pack.py). Here they become streams of nibbles whose meaning
depends on the pixel before: each car, each person has a table for that, 48 bytes a colour. Lossless, and every picture
is unpacked again and compared. The new pack: the offset table, then two words (where the tables are: pixels, column
outlines), then everything as before, with new streams.
A stream: u16 pixels; u16 first row of its table, in rows of 48 bytes, less the colour it is for; then nibbles, low ones
first: the columns (tokens of one to three column bytes as in car_pack.py; 0xF0 is followed by its two bytes), then the
pixels' operations (zip_pack.c plan). With 0xFFFF for the row the pixels follow as they are, at the next whole word.
"""
import bisect, collections, ctypes, multiprocessing, os, re, struct, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import car_pack
HERE = os.path.dirname(os.path.abspath(__file__))
TOKENS, ROW = 45, 48
PLAIN = ('CAR_POLICE', 'CAR_POLICE_SUV', 'CAR_LIMO')        # half of all the unpacking in a chase: these pixels stay as they are
P = lambda a: a.ctypes.data_as(ctypes.c_void_p)


def lib():
    return ctypes.CDLL(os.path.abspath('build/zip_pack.so'))


def train(job):
    """the table of one group: nibbles of every operation after every pixel, and its rows"""
    views, steps = job; L = lib(); bits = np.full((256, 256), 2, np.uint8)
    for it in range(steps):
        count = np.zeros((256, 256), np.uint32)
        for spans, raw in views[:: 1 if it == steps - 1 else 3]:
            L.plan(raw, len(raw), P(spans), len(spans), P(bits), P(count), None, None, None)
        bits = np.full((256, 256), 4, np.uint8); rows = {}
        for c in range(256):
            order = np.argsort(-count[c].astype(np.int64), kind='stable')[:45]; order = order[count[c][order] > 0]
            if not len(order): continue
            bits[c][order[:14]] = 1; bits[c][order[14:]] = 2
            row = np.full(ROW, 224, np.uint8); row[:min(14, len(order))] = order[:14]; row[16:16 + max(0, len(order) - 14)] = order[14:]
            rows[c] = row
    return bits, rows


def squeeze(job):
    views, bits, rows, row_at = job; L = lib(); out = []
    for spans, raw in views:
        buf = np.zeros(4 * len(raw) + 64, np.uint8)
        n = L.plan(raw, len(raw), P(spans), len(spans), P(bits), None, P(rows), P(row_at), P(buf)); assert n > 0, n
        back = np.zeros(len(raw) + 400, np.uint8)
        assert L.unplan(P(buf), len(raw), P(spans), len(spans), P(rows), P(row_at), P(back)) == n and back[:len(raw)].tobytes() == raw
        out.append(buf[:n].tobytes())
    return out


def column_bytes(spans):
    """car_pack.pack_columns as (byte, top, end) a column"""
    out, t0, e0 = [], 0, 0; spans = spans.tolist()
    for t, e in spans:
        near = -8 <= t - t0 < 7 and -8 <= e - e0 < 8
        out.append(((t - t0 + 8) << 4 | (e - e0 + 8)) if near else 0xF0); t0, e0 = t, e
    return bytes(out)


def outlines(all_spans):
    """tokens per last column byte, and every view's columns in nibbles"""
    L = lib(); codes = [column_bytes(s) for s in all_spans]; A, B, C = (np.zeros(300, np.int32) for _ in range(3))
    dt = np.dtype([('key', '<u4'), ('nib', '<i4')]); toks = np.zeros((256, TOKENS), dt)
    for it in range(5):
        count = [collections.Counter() for _ in range(256)]
        for v in codes[::2]:
            L.outline(v, len(v), P(toks), it == 0, P(A), P(B), P(C))
            for i, n in zip(A.tolist(), B.tolist()):
                if i < 0: break
                count[v[i - 1] if i else 0x88][int.from_bytes(v[i:i + n], 'little') | n << 24] += 1
        toks[:] = 0
        for c in range(256):
            for s, (key, _) in enumerate(sorted(count[c].items(), key=lambda q: (-q[1], q[0]))[:TOKENS]): toks[c, s]['key'] = key
    out = []
    for v, spans in zip(codes, all_spans):
        L.outline(v, len(v), P(toks), 0, P(A), P(B), P(C)); nib = bytearray()
        for i, n, s in zip(A.tolist(), B.tolist(), C.tolist()):
            if i < 0: break
            if s < 0: nib += bytes((15, 15, v[i] & 15, v[i] >> 4))
            elif s < 14: nib.append(s)
            else: nib += bytes((14 + (s + 2 >> 4) - 1, s + 2 & 15))
            if v[i] == 0xF0: nib += bytes(x for b in spans[i] for x in (int(b) & 15, int(b) >> 4))
        out.append(bytes(nib))
    rows = np.zeros((256, 48), '<u4'); rows[:, :14] = toks['key'][:, :14]; rows[:, 16:47] = toks['key'][:, 14:]
    used = [c for c in range(256) if toks[c, 0]['key']]
    return out, rows[:used[-1] + 1].tobytes()


def group(i, h):
    """whose table a picture uses: a car's, a person's (both sizes), Niko's"""
    if i < h['PED_PLAYER']: return i // 100
    if i >= h['SPR_FINE_PEOPLE']: return 100 + (i - h['SPR_FINE_PEOPLE']) // 333
    k, far = divmod(i - h['PED_GREY'], 2 * h['PED_BLOCK'])
    if i >= h['SPR_NFRAMES'] or k < 0 or k > 11 or (h['PED_BOHDAN'] <= i < h['PED_WOMAN_A'] and far >= h['PED_BLOCK']): return 99      # mh_legs_numbers.py
    return 100 + k


def displace(tables):
    """first row of each table, so that they interlock: a table has rows only for the colours it uses"""
    taken = np.zeros(65536, bool); first = {}
    for g in sorted(tables, key=lambda g: (-len(tables[g]), g)):
        c = np.array(sorted(tables[g])); at = 0
        while taken[at + c].any(): at += 1
        taken[at + c] = True; first[g] = at
    out = np.zeros((int(np.nonzero(taken)[0].max()) + 1, ROW), np.uint8)
    for g, rows in tables.items():
        for c, r in rows.items(): out[first[g] + c] = r
    return first, out


def main(src, dst):
    subprocess.run(['cc', '-O3', '-march=x86-64-v2', '-shared', '-fPIC', HERE + '/zip_pack.c', '-o', 'build/zip_pack.so'], check=True)
    pack = open(src, 'rb').read(); h = dict((a, int(b)) for a, b in re.findall(r'#define (\w+) +(\d+)', open('src/assets.h').read()))
    frames = re.findall(r'\{\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+),\s*(\d+),\s*(\d+)\s*\}', open('src/assets.c').read()); count = h['SPR_RECORDS']
    assert len(frames) == count
    tables = struct.unpack_from('<%dI' % count, pack); at = {}; spans, raws, groups, old = [], [], [], []
    for i, t in enumerate(tables):
        base, = struct.unpack_from('<I', pack, t)
        if t in at or not base >> 31: continue
        s = base & 0x7FFFFFFF; n, = struct.unpack_from('<H', pack, s); w = int(frames[i][0])
        cols, p = car_pack.unpack_columns(pack, s + 2, w); raw, end = decode(pack, p, n)
        at[t] = len(raws); raws.append(raw); spans.append(np.array([(a, b) for _, a, b in cols], np.uint8).reshape(-1, 2)); groups.append(group(i, h)); old.append((t, s, end))
    plain = {h[n] // 100 for n in PLAIN}; kinds = sorted(set(groups) - plain); who = {g: [k for k, x in enumerate(groups) if x == g] for g in kinds}
    with multiprocessing.Pool(4) as pool:
        big = sorted(kinds, key=lambda g: -len(who[g]))
        got = dict(zip(big, pool.imap(train, [([(spans[k], raws[k]) for k in who[g]], 5) for g in big])))
        first, rows = displace({g: got[g][1] for g in kinds}); jobs = []
        for g in big:
            row_at = np.full(256, -1, np.int32)
            for c in got[g][1]: row_at[c] = first[g] + c
            jobs.append(([(spans[k], raws[k]) for k in who[g]], got[g][0], rows, row_at))
        pixels = [None] * len(raws)
        for g, out in zip(big, pool.imap(squeeze, jobs)):
            for k, b in zip(who[g], out): pixels[k] = b
    heads, tokens = outlines(spans)
    new = {}
    for k, (t, s, end) in enumerate(old):
        if groups[k] in plain:
            nib = np.frombuffer(heads[k] + bytes(-len(heads[k]) % 4), np.uint8); data = struct.pack('<HH', len(raws[k]), 0xFFFF) + (nib[::2] | nib[1::2] << 4).tobytes()
            new[s] = (end, data + bytes(-len(data) % 4) + raws[k]); continue
        nib = np.frombuffer(heads[k] + pixels[k] + bytes(-(len(heads[k]) + len(pixels[k])) % 4), np.uint8)
        new[s] = (end, struct.pack('<HH', len(raws[k]), first[groups[k]]) + (nib[::2] | nib[1::2] << 4).tobytes())
    # put together: everything between the old streams moves up as it is
    out = bytearray(pack[:4 * count]) + bytes(8); cuts, moved = [4 * count], [8]; pos = 4 * count
    used = set()                                        # where a column of a picture drawn as it is starts: not padding, even if it is see-through
    for i, t in enumerate(tables):
        base, = struct.unpack_from('<I', pack, t)
        if not base >> 31:
            used.update((base & 0x07FFFFFF) + (c & 0xFFFF) for c in struct.unpack_from('<%dI' % (int(frames[i][0]) * ((base >> 28 & 7) + 1)), pack, t + 4) if c >> 24 > (c >> 16 & 255))
    starts = sorted(new) + [len(pack)]
    for s, after in zip(starts, starts[1:]):
        end, data = new[s]
        if end + -end % 4 <= after - 4 and not any(pack[end:end + -end % 4]) and not used.intersection(range(end, end + -end % 4)): end += -end % 4
        assert s >= pos; out += pack[pos:s]; out += bytes(-len(out) % 4); cuts.append(s); moved.append(len(out) - s)
        out += data; out += bytes((end - len(out)) % 4); cuts.append(end); moved.append(len(out) - end); pos = end
    out += pack[pos:]; out += bytes(-len(out) % 4)
    shift = lambda a: a + moved[bisect.bisect_right(cuts, a) - 1]
    for i, t in enumerate(tables): struct.pack_into('<I', out, 4 * i, shift(t))
    for t in sorted(set(tables)):
        base, = struct.unpack_from('<I', pack, t); flags = base & 0xF8000000
        place = base & (0x7FFFFFFF if base >> 31 else 0x07FFFFFF)
        if base >> 31:
            struct.pack_into('<I', out, shift(t), shift(place) | flags); continue
        # a picture drawn as it is: its columns may be some that lie further on, behind streams that have shrunk
        n = int(frames[tables.index(t)][0]) * ((base >> 28 & 7) + 1)
        cols = [(k, c, shift(place + (c & 0xFFFF))) for k, c in enumerate(struct.unpack_from('<%dI' % n, pack, t + 4)) if c >> 24 > (c >> 16 & 255)]
        at = min((q for _, _, q in cols), default=0)
        struct.pack_into('<I', out, shift(t), at | flags)
        for k, c, q in cols:
            assert q - at < 65536
            struct.pack_into('<I', out, shift(t) + 4 + 4 * k, c & 0xFFFF0000 | q - at)
        if base >> 27 & 1:                              # pixel_pairs.py: where its pairs are
            block, = struct.unpack_from('<I', pack, t - 4); struct.pack_into('<I', out, shift(t) - 4, shift(block))
            struct.pack_into('<I', out, shift(block), shift(struct.unpack_from('<I', pack, block)[0]))
    struct.pack_into('<II', out, 4 * count, len(out), len(out) + rows.size); out += rows.tobytes() + tokens
    raw = check(pack, out, frames)
    open(dst, 'wb').write(out)
    print('zip: %d pictures and %d others the same, %d -> %d bytes (pixels %d, outlines %d, tables %d + %d)' % (len(raws), raw, len(pack), len(out), sum(len(p) for p in pixels if p) // 2, sum(map(len, heads)) // 2, rows.size, len(tokens)))


def check(old, new, frames):
    """every picture that is drawn as it is, all its bands and pairs, read from both packs the way sprites.s does"""
    done = set()
    def read(pack, i):
        t, = struct.unpack_from('<I', pack, 4 * i); base, = struct.unpack_from('<I', pack, t); w = int(frames[i][0]); out = [base & 0xF8000000]
        if base >> 31: return None
        place = base & 0x07FFFFFF; bands = (base >> 28 & 7) + 1
        for c in struct.unpack_from('<%dI' % (w * bands), pack, t + 4):
            a, e = c >> 16 & 255, c >> 24; out.append((a, e, bytes(pack[place + (c & 65535):place + (c & 65535) + max(0, e - a)])))
        if base >> 27 & 1:
            block, = struct.unpack_from('<I', pack, t - 4); pairs, = struct.unpack_from('<I', pack, block)
            for c in struct.unpack_from('<%dI' % (bands * (1 + 2 * w)), pack, block + 4):
                a, e = c >> 16 & 255, c >> 24; out.append((a, e, bytes(pack[pairs + 2 * (c & 65535):pairs + 2 * (c & 65535) + 2 * max(0, e - a)])))
        return out
    for i in range(len(frames)):
        t = old[4 * i:4 * i + 4]
        if t in done: continue
        a = read(old, i); assert a == read(new, i), i
        if a: done.add(t)
    return len(done)


def decode(data, pos, length):
    """car_pack.decode, and where it ends"""
    pixels = bytearray()
    while len(pixels) < length:
        code = data[pos]; pos += 1
        if code < 121: pixels.append(code + 104 if code < 120 else 0)
        elif code < 128: pixels += pixels[-1:] * (code - 119)
        else:
            d = 1 + ((code & 3) << 8) + data[pos]; pos += 1; n = 3 + (code - 128 >> 2)
            if d >= n: pixels += pixels[-d:len(pixels) - d + n]
            else:
                for _ in range(n): pixels.append(pixels[-d])
    return bytes(pixels), pos


if __name__ == '__main__':
    main(*sys.argv[1:3])
