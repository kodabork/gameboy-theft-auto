# Generates lookup tables for the engine (sin, reciprocal depth, row distance, ground tile, atan).
import math, sys, os
from sky_palette import SKY, CLOUD
FX, FY, HORIZON = 86, 172, 80
out = []
def arr(ctype, name, vals, per=16):
    out.append(f"const {ctype} {name}[{len(vals)}] = {{")
    for i in range(0, len(vals), per):
        out.append("  " + ",".join(str(v) for v in vals[i:i+per]) + ",")
    out.append("};")
sine = [round(math.sin(i*2*math.pi/4096)*16384) for i in range(4096)]
arr("short", "sin_tab", sine)

# Bake the integer engine synthesizer at each volume. Continue its
# xorshift sequence at the same sample when the game starts.
def clip(v):
    if v > 96: v = 96 + ((v - 96) >> 2)
    elif v < -96: v = -96 + ((v + 96) >> 2)
    return max(-128, min(127, v))

seed = 0x9E3779B9
wave = []
raw = []
for i in range(256):
    t = i & 127
    v = (sine[(t*96)&4095] * (127-t)) >> 14
    v += (sine[i*16] * 30) >> 14
    v += (sine[(i*48)&4095] * 18) >> 14
    if i >= 128: v = int(v*7/8)
    seed ^= (seed << 13) & 0xffffffff
    seed ^= seed >> 17
    seed ^= (seed << 5) & 0xffffffff
    raw.append(v)
# v3.13: a round purr. The wave had hiss and hard corners in it, which buzzed at every speed: now only its first 14 overtones
# are left, the upper ones softer and softer, at the loudness it had.
ft = [sum(raw[i] * complex(math.cos(2*math.pi*k*i/256), -math.sin(2*math.pi*k*i/256)) for i in range(256)) / 128 for k in range(15)]
soft = [sum((ft[k] * complex(math.cos(2*math.pi*k*i/256), math.sin(2*math.pi*k*i/256))).real / (1 + (k / 7) ** 2) for k in range(1, 15)) for i in range(256)]
gain = math.sqrt(sum(v*v for v in raw) / sum(v*v for v in soft))
wave = [max(-127, min(127, round(v * gain))) for v in soft]
out.append(f"const unsigned int engine_seed = {seed}u;")
levels = [(v*vol)>>6 for vol in range(65) for v in wave]
arr("unsigned char", "engine_raw", [v + 128 for v in levels], 32)          # bytes + 128 (mix.s)
arr("signed char", "engine_limited", [clip(v) for v in levels], 32)
arr("signed char", "mix_limited", [clip(v if v<32768 else v-65536) for v in range(65536)], 32)
# Tyre squeal (sound.c), 8192 samples (0.8 s) that join up. Samples are bytes + 128, four to a word in the order 0 2 1 3;
# the first 44 words follow again at the end (one mixer block). v3.13: rubber on asphalt, a low trembling tone in a band of
# noise round it; it was a bare 1.27 kHz whistle.
N, x, noise_ = 8192, 0x1234567, []
for i in range(N):
    x ^= (x << 13) & 0xffffffff; x ^= x >> 17; x ^= (x << 5) & 0xffffffff
    noise_.append(((x & 255) - 128) / 128)
sq, y1, y2, w0 = [0.0] * N, 0.0, 0.0, 2 * math.pi * 760 / 10512
for turn in range(2):                                # a ringing filter at 760 Hz; the second time round it starts as it ended
    for i in range(N):
        y1, y2 = noise_[i] + 2 * 0.955 * math.cos(w0) * y1 - 0.955 ** 2 * y2, y1
        sq[i] = y1
peak = max(abs(v) for v in sq)
tone = [math.sin(2 * math.pi * (round(620 * N / 10512) * i / N) + 1.6 * math.sin(2 * math.pi * 9 * i / N) + 0.7 * math.sin(2 * math.pi * 23 * i / N)) for i in range(N)]
sq = [round(127 * max(-1, min(1, 0.78 * v / peak + 0.30 * t))) + 128 for v, t in zip(sq, tone)]
sq = [sq[i] | sq[i+2] << 8 | sq[i+1] << 16 | sq[i+3] << 24 for i in range(0, N, 4)]
arr("unsigned int", "skid_loop", sq + sq[:44], 8)
arr("int", "recip_z", [0x7fffffff if z == 0 else round(FY*65536/z) for z in range(4096)], 8)
arr("int", "row_k", [round(FY*65536/(y+0.5-HORIZON)) if y > HORIZON else 0 for y in range(160)], 8)
# atan for ratio 0..256 (Q8) -> angle in 4096-per-turn units (0..512)
arr("short", "atan_tab", [round(math.atan(i/256)*4096/(2*math.pi)) for i in range(257)])
# ground tile for one 64m city block, 0.5m texels.
# 0=lot 1=asphalt 2=sidewalk 3=yellow 4=crosswalk 5=asphalt dark 6=sidewalk seam 7=curb
import random
random.seed(7)
patch = {(i, j): random.random() < 0.07 for i in range(64) for j in range(64)}
t = []
for ly in range(128):
    for lx in range(128):
        rx, ry = lx < 24, ly < 24
        if rx or ry:
            v = 5 if patch[(lx >> 1, ly >> 1)] else 1
            if rx and not ry:
                if lx in (4, 8, 15, 19) and v == 1 and (ly // 3) % 4 == 0: v = 5
                if lx in (11, 12): v = 3
                if (24 <= ly < 30 or ly >= 122) and lx % 4 < 2: v = 4
            if ry and not rx:
                if ly in (4, 8, 15, 19) and v == 1 and (lx // 3) % 4 == 0: v = 5
                if ly in (11, 12): v = 3
                if (24 <= lx < 30 or lx >= 122) and ly % 4 < 2: v = 4
        elif lx < 30 or ly < 30 or lx >= 122 or ly >= 122:
            v = 2
            if lx in (24, 127) or ly in (24, 127): v = 7
            elif (lx % 3 == 0) or (ly % 3 == 0): v = 6
        else:
            v = 0 if (lx % 4 and ly % 4) else 8      # 8 = lot seam / texture
        t.append(v)
# manhole covers mid-block in the lanes (9) and sidewalk tree pits (10)
def disc(cx, cy, r, v):
    for yy in range(int(cy - r - 1), int(cy + r + 2)):
        for xx in range(int(cx - r - 1), int(cx + r + 2)):
            if 0 <= xx < 128 and 0 <= yy < 128 and (xx - cx) ** 2 + (yy - cy) ** 2 <= r * r:
                t[yy * 128 + xx] = v
disc(6, 74, 1.6, 9); disc(18, 44, 1.6, 9); disc(74, 6, 1.6, 9); disc(44, 18, 1.6, 9)
for k in (40, 72, 104):
    for a in (25, 26, 27):
        for b in (k - 1, k, k + 1):
            t[b * 128 + a] = 10; t[a * 128 + b] = 10            # strips along both roads
            t[b * 128 + (a + 99)] = 10; t[(a + 99) * 128 + b] = 10
# Cylindrical sky panorama. Each angular sample is one ROM column so the
# renderer can stop at the first roof without unpacking cloud coverage.
def panorama():
    width = 1024
    rng = random.Random(71)
    # Use the extra palette steps instead of spatial dithering. The
    # angular sampling skips columns at the centre of the screen, which
    # makes regular dithers shimmer while turning.
    row = [SKY[min(len(SKY)-1, y//5)] for y in range(81)]
    sky = [row.copy() for x in range(width)]

    def rect(x, y, w, h, p):
        for i in range(x,x+w):
            for j in range(max(y,0),min(y+h,81)):
                sky[i % width][j] = p

    # Two star colours exactly track the underlying zenith bands by day.
    # Place before clouds, so no stars ever shine through a cloud bank.
    for x in range(0,width,8):
        i, y = x+rng.randrange(8), rng.randrange(10)
        if sky[i][y] < 2:
            sky[i][y] += 250

    # A low sun over the harbour. The cool rim becomes moonlight at night.
    for dx in range(-20,21):
        for dy in range(-20,21):
            r = math.hypot(dx,dy)
            x,y = 994+dx,37+dy
            if r < 7: sky[x][y] = 254
            elif r < 8: sky[x][y] = 6
            elif r < 16:
                sky[x][y] = SKY[min(13, y//5 + round((16-r)*.55))]

    if os.environ.get('OLD_CLOUDS') != '1':
        cumulus(sky, rng, width)
    else:
        old_clouds(sky, rng, width, rect)
    return finish(sky, rng, width, rect)

def cumulus(sky, rng, width):
    """v2.20: puffy cumulus. Each cloud is a row of round puffs (bigger in the middle) on a flat base.
    Lit (6) where a puff faces up or toward the sun, shaded (7) on the lower half, a blue-grey band
    along the flat underside, and the lightest sky step as a 1 px soft rim on the sunny tops.
    Same places and sizes as the old clouds, so the sky costs the same to draw."""
    for k in range(24):
        x0 = k*43+rng.randrange(-12,12)
        base = rng.choice([15,25,36,46,52,57])+rng.randrange(-3,4)
        w = rng.randrange(29,77)
        hmax = min(base-2, rng.randrange(7,12) + w//40)          # the old clouds reached 13 rows
        puffs = []
        n = max(2, w//15)
        for j in range(n):
            t = (j+.5)/n
            r = hmax*(.42+.30*math.sin(math.pi*t))*rng.uniform(.85,1.1)
            cx = x0 + t*w + rng.uniform(-2,2)
            cy = base - r*.35 - hmax*.30*math.sin(math.pi*t)**1.5
            puffs.append((cx,cy,r,max(r*rng.uniform(1.2,1.5), .6*w/n)))   # neighbours overlap   # wider than tall: distant cumulus
        for j in range(rng.randrange(2,5)):
            c = rng.choice(puffs[1:-1] or puffs)
            r = c[2]*rng.uniform(.4,.6)
            puffs.append((c[0]+rng.uniform(-c[3]*.4,c[3]*.4), c[1]-c[2]*.45, r, r*1.3))
        sx, sy = .45, -.89                      # light from above, a little from the sun side
        xa, xb = int(min(c[0]-c[3] for c in puffs))-1, int(max(c[0]+c[3] for c in puffs))+2
        ya = max(0, int(min(c[1]-c[2] for c in puffs))-1, base-hmax-1)
        inside = {}
        for x in range(xa, xb):
            for y in range(ya, base+1):
                best = None
                for cx,cy,r,rx in puffs:
                    dx, dy = (x+.5-cx)/rx, (y+.5-cy)/r
                    f = 1 - (dx*dx+dy*dy)
                    if f > 0 and (best is None or f > best[0]): best = (f, dx, dy)
                if best: inside[x,y] = best
        for (x,y),(f,nx,ny) in inside.items():
            lit = nx*sx + ny*sy
            p = 6 if lit > -.05 else 7
            if y >= base-1 and (x,y-3) in inside: p = 7
            sky[x % width][y] = p
        # flat grey-blue underside and a soft rim above the sunlit tops
        for (x,y) in inside:
            if (x,y+1) not in inside and (x,y-4) in inside and y >= base-1:
                sky[x % width][y] = SKY[min(12, 9+y//16)]
            if (x,y-1) not in inside and y-1 >= 0:
                q = sky[x % width][y-1]
                if q in SKY and inside[x,y][1]*sx + inside[x,y][2]*sy > .55:
                    sky[x % width][y-1] = SKY[min(13, SKY.index(q)+4)]
        # a thin wisp trailing off one side
        if rng.random() < .6:
            y = base - rng.randrange(1,4); x = xb + rng.randrange(1,4)
            for i in range(rng.randrange(4,12)): sky[(x+i) % width][y] = 7

def old_clouds(sky, rng, width, rect):
    # Layered cumulus, with broken horizontal wisps below the cloud deck.
    for k in range(24):
        x = k*43+rng.randrange(-12,12)
        y = rng.choice([15,25,36,46,52,57])+rng.randrange(-3,4)
        w = rng.randrange(29,77)
        lobes = [(rng.randrange(w), rng.randrange(4,14), rng.randrange(3,13)) for _ in range(8)]
        for i in range(w):
            top = max(h*(1-((i-c)/r)**2) for c,r,h in lobes)
            h = round((max(0,top)+1)*math.sin(math.pi*i/w)**.55)
            if h < 1: continue
            # Soft shelf beneath the lobes, with a second bank of
            # sunlit tufts crossing the shaded side of the cloud.
            base = y+round(.6*math.sin(i*.13+k))
            crown = base-h
            shelf = min(base, crown+max(1,round(h*.49+1.4*math.sin(i*.28+k))))
            rect(x+i,crown,1,shelf-crown,6)
            rect(x+i,shelf,1,base-shelf,7)
            if h >= 4:
                rect(x+i,base-1,1,1,SKY[min(12,9+y//16)])
        rect(x+w+3,y-2,rng.randrange(3,10),1,7)
        rect(x+w//3,y+2,rng.randrange(5,16),1,7)

def finish(sky, rng, width, rect):
    # The glass fog ramps give three depths of skyline. Light-facing
    # windows warm up with the same palette entries as the street facades.
    for layer in range(2):
        x = 0
        while x < width:
            w = rng.randrange(5,13)
            height = rng.randrange(5,16) if layer == 0 else rng.randrange(3,10)
            if 925 < x < 1010: height = max(2,height//2)
            y = 81-height
            shade, sun = (78,79) if layer == 0 else (76,77)
            rect(x,y,w,height,shade)
            rect(x,y,max(1,w//3),height,sun)
            if height >= 12:
                rect(x+1,y-2,w-2,2,shade)
                rect(x+w//2,y-5,1,3,shade)
            elif rng.random() < .45:
                rect(x+1,y-1,2,1,shade)
            for j in range(y+2,80,3):
                if rng.random() < .6: rect(x+w//2,j,1,1,sun)
            x += w+rng.randrange(1,5)

    # Setbacks, aerials and unevenly lit floors on landmark towers.
    for x,h in [(13,25),(138,21),(362,27),(388,19),(580,23),(785,26),(893,20)]:
        for inset, rise in [(0,0),(1,5),(3,9)]:
            y = 81-h+rise
            half = 2+inset
            rect(x-half,y,half*2+1,81-y,76)
            rect(x-half,y,half,81-y,77)
            for j in range(y+1, min(y+rise+4,81),2):
                for i in range(x,x+half,2):
                    if rng.randrange(3)==0: rect(i,j,1,1,75)
        rect(x,74-h,1,7,76)
        rect(x,74-h,1,1,73)

    # Two stepped crowns with narrow lit ribs and a rooftop beacon.
    for x, top in [(8, 44), (573, 48)]:
        rect(x, top, 1, 9, 76)
        rect(x, top, 1, 1, 73)
        for step,half in enumerate((1,2,3,4,6)):
            y = top+8+step*3
            rect(x-half,y,half*2+1,81-y,76)
            rect(x-half,y,half,81-y,77)
            rect(x-half,y,half*2+1,1,78)
            for j in range(-half+1,half,2):
                rect(x+j,y+1,1,2,75 if j%3 else 74)
        for j in range(top+22,80,2):
            for i in range(-5,6,2):
                if (i*7+j*13) % 11 < 4: rect(x+i,j,1,1,75)

    # Cable bridge across a gap in the distant waterfront.
    for i in range(-46,47):
        y = 58 + round(12*(1-(i/25)**2)) if abs(i)<25 else 58+round((abs(i)-25)*.78)
        rect(966+i,y,1,1,74)
        if i%4 == 0: rect(966+i,y,1,74-y,76)
    rect(920,74,93,2,74)
    for i in range(924,1011,7): rect(i,73,1,1,75)
    for x in (941,991):
        rect(x-2,56,5,25,74)
        rect(x-1,61,3,13,78)
        rect(x-1,65,3,1,74)
        rect(x-1,70,3,1,74)
        rect(x-2,56,1,25,75)
        rect(x-2,55,1,1,73)
    # One adjacent bearing per physical pixel. Increasing screen x
    # decreases the bearing, including at the north seam. Two rows/word.
    pairs = [[col[y] | (sky[x-1][y] << 8) for y in range(81)] + [0]
             for x,col in enumerate(sky)]
    return [col[y] | (col[y+1] << 16) for col in pairs for y in range(0,82,2)]

arr("unsigned char", "sky_slots", SKY + CLOUD)
sky_words = panorama()
arr("unsigned int", "sky_panorama", sky_words, 10)
# Two bearings can reuse the part of their sky that matches this
# common gradient. Compare complete words, never just one pixel.
from collections import Counter
gradient = [Counter(sky_words[y::41]).most_common(1)[0][0] for y in range(40)]
prefix = [next((2*y for y in range(40) if sky_words[x*41+y] != gradient[y]), 80)
          for x in range(1024)]
arr("unsigned char", "sky_common", prefix, 32)
# Adjacent views also share stars, clouds and parts of the skyline.
# Both turn directions use the same comparison (reverse the endpoints).
if len(sys.argv) > 2:
    with open(sys.argv[2], "wb") as turns:
        for delta in range(1, 33):
            for x in range(1024):
                a, b = x*41, ((x+delta) % 1024)*41
                n = next((2*y for y in range(40) if sky_words[a+y] != sky_words[b+y]), 80)
                turns.write(bytes([n]))
arr("unsigned char", "ground_tile", t, 32)
arr("int", "recip_atan", [0] + [round((256 << 16) / n) for n in range(1, 512)], 8)
# PSG frequency register values per MIDI note
def f(n): return 440.0 * 2 ** ((n - 69) / 12)
arr("unsigned short", "psg_sq", [max(0, min(2047, round(2048 - 131072 / f(n)))) for n in range(128)])
arr("unsigned short", "psg_wave", [max(0, min(2047, round(2048 - 65536 / f(n)))) for n in range(128)])
open(sys.argv[1], "w").write('#include "tables.h"\n' + "\n".join(out) + "\n")
