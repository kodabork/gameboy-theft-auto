"""Frame pacing over six seeded random city drives (police, crashes, close cars), at a realistic game step.
   python3 tools/random_drives.py ROM.gba [ROM2.gba ...]      needs tools/gbaprof (see CLAUDE.md, Testing)
Prints how many displayed frames took 2, 3 and 4 screen refreshes, and the frame rate. Use it next to
bench.sh: the fixed drives there miss stutters that need traffic close by (v2.36)."""
import concurrent.futures as cf, os, random, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))

def script(seed):
    r = random.Random(seed); n = 0
    p = ["40:0", "2:8", "13:0"] + ["2:1", "10:0"] * 5 + ["3:1", "15:0"] * 10 + ["3:100", "19:0"] * 6
    while n < 900:
        k = r.choice(['1', '1', '1', '1', '11', '21', '11', '21', '2', '101'])
        d = r.randrange(15, 90) if k == '1' else r.randrange(6, 30)
        p.append('%d:%s' % (d, k)); n += d
    return ','.join(p)

def run(job):
    rom, seed = job
    out = subprocess.run([os.path.join(HERE, 'gbaprof'), rom, '44', script(seed)], capture_output=True, text=True,
                         env=dict(os.environ, FIXDT='546', HIST='330-1000')).stdout
    h = re.search(r'vblanks per frame: (.*?)->', out)[1]
    return {int(x.split(':')[0]): int(x.split(':')[1]) for x in h.split()}

if __name__ == '__main__':
    jobs = [(rom, s) for rom in sys.argv[1:] for s in range(1, 7)]
    with cf.ThreadPoolExecutor(os.cpu_count()) as ex: res = list(ex.map(run, jobs))
    for rom in sys.argv[1:]:
        F = V = 0
        for (r, s), h in zip(jobs, res):
            if r != rom: continue
            f, v = sum(h.values()), sum(k * n for k, n in h.items()); F += f; V += v
            print(rom, 'drive', s, h, '%.2f fps' % (59.73 * f / v))
        print(rom, 'all: %.2f fps' % (59.73 * F / V))
