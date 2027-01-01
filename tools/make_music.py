"""The music: real songs, cut to their phrases (songform.py), mastered for the small speaker (master.py) and packed (mus_pack.c).
   python3 tools/make_music.py songs <folder with the songs> <work dir> [name ...]     -> art/sound/music/<name>.bin and .json (committed)
   python3 tools/make_music.py table                                                   -> src/music_data.h, build/music.bin (build.sh)
art/sound/songs.json lists them: station or track, file, artist, title, licence, seconds to keep."""
import json, os, subprocess, sys, wave
import numpy as np
T = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(T); ART = os.path.join(ROOT, 'art/sound'); FR = 264; RATE = 16777216 / 1064; UP = 3
LIST = json.load(open(os.path.join(ART, 'songs.json')))


def song(a):
    s, src, work = a; n = s['name']; sys.path.insert(0, T)
    from master import master
    from scipy.signal import resample
    f = os.path.join(src, s['file']); msg = ''
    if s.get('cut'):                                                        # a short tune played once, not a loop of phrases
        r = subprocess.run(['ffmpeg', '-v', 'quiet', '-ss', str(s['cut'][0]), '-t', str(s['cut'][1]), '-i', f, '-ac', '1', '-ar', '44100', '-f', 's16le', '-'], capture_output=True, stdin=subprocess.DEVNULL).stdout
        x = np.frombuffer(r, '<i2') / 32768; k = int(.03 * 44100); x[:200] *= np.linspace(0, 1, 200); q = min(len(x), int(s['cut'][1] * .35 * 44100)); x[-q:] *= np.linspace(1, 0, q) ** 1.5
        nf = int(len(x) / 44100 * RATE / FR); z = resample(x, nf * FR * UP); J = {'frames': [nf], 'order': [0], 'beats': 16}; z = [z]
    else:
        msg = subprocess.run([sys.executable, '-I', os.path.join(T, 'songform.py'), f, work, n, str(s['seconds']), str(s.get('skip', 0))], capture_output=True, text=True).stdout.strip() + '\n'
        J = json.load(open(os.path.join(work, n + '.json'))); w = wave.open(os.path.join(work, n + '.wav')); x = np.frombuffer(w.readframes(w.getnframes()), '<i2') / 32768; at = 0; z = []; F = []
        for L in J['len']:                                                  # whole screen refreshes, plus one more for the fade into the next phrase
            m = int(round(L * 44100)); nf = int(round(L * RATE / FR)); z.append(resample(x[at:at + int(round(m * (nf + 1) / nf))], (nf + 1) * FR * UP)); F.append(nf); at += m + int(.020 * 44100)
        J = {'frames': F, 'order': J['order'], 'beats': J['beats'], 'bpm': J['bpm']}
    y = master(np.concatenate(z), s.get('loud', .19), RATE * UP); b = os.path.join(work, n); (y * 32767).astype('<i2').tofile(b + '.raw')
    cut = np.cumsum([0] + [len(k) // (FR * UP) for k in z])[:-1]; open(b + '.cut', 'w').write('\n'.join(map(str, cut)))
    o = os.path.join(ART, 'music', n); r = subprocess.run([os.path.join(work, 'mus_pack'), b + '.raw', o + '.bin', str(-s.get('noise', .35)), b + '.dec', b + '.cut'], capture_output=True, text=True).stdout.strip().split('\n')
    J['at'] = [[int(v) for v in l.split()[2:]] for l in r if l[0] == '@']; J['src'] = s['file']; json.dump(J, open(o + '.json', 'w'))
    return msg + n + r[-1].split('.raw')[-1]


def table():
    """one blob, and for every song its phrases and the order they are played in"""
    blob = b''; P = []; O = []; S = []
    for s in LIST:
        if s.get('same'): S.append(s['same']); continue
        J = json.load(open(os.path.join(ART, 'music', s['name'] + '.json'))); d = open(os.path.join(ART, 'music', s['name'] + '.bin'), 'rb').read(); base = len(blob); d += bytes(-len(d) % 4); p0 = len(P)
        for (off, s1, s2), n in zip(J['at'], J['frames']): P.append('{%d,%d,%d,%d,%d}' % (base + off, s1, s2, n, J['beats'] * 4 * 65536 // n))
        S.append((s['name'], '{%d,%d,%d,%d}' % (base, p0, len(O), len(J['order'])), sum(J['frames'][k] for k in J['order']) * FR / RATE)); O += J['order']; blob += d
    at = {q[0]: q for q in S if not isinstance(q, str)}; S = [at[q] if isinstance(q, str) else q for q in S]
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True); open(os.path.join(ROOT, 'build/music.bin'), 'wb').write(blob)
    w = lambda L, n: ',\n    '.join(','.join(L[i:i + n]) for i in range(0, len(L), n))
    open(os.path.join(ROOT, 'src/music_data.h'), 'w').write('/* written by tools/make_music.py: where every song\'s phrases lie in build/music.bin */\n'
        'static const Phrase phrases[] = {\n    %s };\nstatic const u8 song_order[] = {\n    %s };\nstatic const Song songs[] = {\n    %s };\n' % (w(P, 5), w([str(v) for v in O], 40), ',\n    '.join('%s /* %s, %d s */' % (q[1], q[0], q[2]) for q in S)))
    print('music: %d bytes, %d phrases' % (len(blob), len(P)))


if __name__ == '__main__':
    if sys.argv[1] == 'table': table()
    else:
        from multiprocessing import Pool
        src, work = sys.argv[2:4]; os.makedirs(work, exist_ok=True); os.makedirs(os.path.join(ART, 'music'), exist_ok=True)
        subprocess.run(['cc', '-O3', '-march=native', '-ffast-math', '-w', '-o', os.path.join(work, 'mus_pack'), os.path.join(T, 'mus_pack.c'), '-lm'], check=True)
        with Pool(4) as p:
            for r in p.imap_unordered(song, [(s, src, work) for s in LIST if s.get('file') and (len(sys.argv) < 5 or s['name'] in sys.argv[4:])], chunksize=1): print(r, flush=True)
