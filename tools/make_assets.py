# Renders every sprite frame, builds one shared palette, writes src/assets.c + build/assets.bin.
import sys, os, time, numpy as np
sys.path.insert(0, os.path.dirname(__file__))
from sprites_sdf import *
from frame_render import crop, run_all

OUT_C, OUT_BIN = sys.argv[1], sys.argv[2]
NCOL = 120                       # sprite colours (palette indices 104..254); 0 = transparent

frames = []                      # (rgb_logical, mask, shadowmask, ox, oy, upx_q8)

def add_image(col, mask, smask, ox, oy, upx):
    frames.append(crop(col, mask, smask, ox, oy, upx))

jobs = []                        # deferred SDF renders: run in parallel (and cached) before the palette
def add(model, yaw, elev, s, w_sq, up, down, shadow=True, ss=1, outline=False):
    frames.append(len(jobs))
    jobs.append((model, (yaw, elev, s, w_sq, up, down), dict(shadow=shadow, ss=ss, outline=outline)))

sets = []
def begin(name): sets.append((name, len(frames)))

t0 = time.time()
from sprites_people import Human, SportCar, blood_pool
from cars_real import RealCar
from cars3 import Car3
NEXT = bool(os.environ.get('NEXT_ASSETS'))            # next version: photoreal mesh cars and people
if NEXT:
    from carmesh import MeshCar
    from car_models import M as CM, PAINT as CP
    from humanmesh import MeshHuman
    def mc(n, col): return MeshCar(CM[n], CP[col])
    # the game's 26 car slots (names kept for the game code), filled with the new line-up
    CARS = [('CAR_COUPE_BLUE', mc('tuner_00s', 'lime')), ('CAR_COUPE_BLACK', mc('pony_modern', 'grey')),
            ('CAR_MUSCLE_ORANGE', mc('muscle_coupe', 'orange')), ('CAR_MUSCLE_SILVER', mc('muscle_fastback', 'blue')),
            ('CAR_HATCH_LIME', mc('hatch_modern', 'red')), ('CAR_HATCH_WHITE', mc('hatch_90s', 'white')),
            ('CAR_SUPER_RED', mc('supercar', 'red')), ('CAR_SUPER_YELLOW', mc('tuner_90s', 'white')),
            ('CAR_SEDAN_SILVER', mc('sedan_mid', 'silver')), ('CAR_SEDAN_BLUE', mc('sedan_90s', 'blue')),
            ('CAR_TAXI', mc('taxi', 'yellow')), ('CAR_SUV_BLACK', mc('suv_large', 'black')), ('CAR_SUV_WHITE', mc('crossover', 'white')),
            ('CAR_POLICE', mc('police_90s', 'black')), ('CAR_HATCH5_RED', mc('sedan_compact', 'white')), ('CAR_HATCH5_GREEN', mc('hatch_00s', 'silver')),
            ('CAR_PICKUP_WHITE', mc('pickup_crew', 'white')), ('CAR_PICKUP_BLUE', mc('pickup_80s', 'blue')), ('CAR_VAN_WHITE', mc('van_cargo', 'white')),
            ('CAR_WAGON_BROWN', mc('wagon_90s', 'green')), ('CAR_TUNER_GREEN', mc('ev_fastback', 'white')), ('CAR_LUXURY_BLACK', mc('luxury', 'black')),
            ('CAR_MINIVAN_SILVER', mc('minivan', 'blue')), ('CAR_BOXTRUCK_WHITE', mc('box_truck', 'white')), ('CAR_YACHT_MAROON', mc('land_yacht', 'green')),
            ('CAR_AMBULANCE', mc('ambulance', 'white')),
            # the other 13 models of the line-up, as new slots after the original 26
            ('CAR_SEDAN00', mc('sedan_00s', 'beige')), ('CAR_SUV00', mc('suv_00s', 'green')), ('CAR_PICKUP00', mc('pickup_00s', 'red')),
            ('CAR_WAGON00', mc('wagon_00s', 'grey')), ('CAR_TAXI90', mc('taxi_90s', 'yellow')), ('CAR_SUV90', mc('suv_90s', 'brown')),
            ('CAR_MINIVAN90', mc('minivan_90s', 'silver')), ('CAR_SEDAN80', mc('sedan_80s', 'brown')), ('CAR_WEDGE80', mc('wedge_80s', 'red')),
            ('CAR_VAN80', mc('van_80s', 'beige')), ('CAR_CLASSIC_PICKUP', mc('classic_pickup', 'red')), ('CAR_LIMO', mc('limo', 'black')),
            ('CAR_POLICE_SUV', mc('police_suv', 'black'))]
    HUMAN, PED_SS, CAR_SS, CAR_OUT = MeshHuman, 3, 4, False
    # street people on MakeHuman bodies (v2.0) when the CC0 files are fetched (tools/fetch_cc0.py); MH_PEOPLE=0 keeps the lofted ones
    if os.environ.get('MH_PEOPLE', '1') != '0' and os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'dl', 'mh', 'base.obj')):
        import mh_street
        HUMAN = mh_street.StreetMH
    print('people:', HUMAN.__name__, flush=True)
else:
    HUMAN, PED_SS, CAR_SS, CAR_OUT = Human, 1, 2, True
if not NEXT: CARS = [('CAR_COUPE_BLUE', Car3('gt', (0.60, 0.04, 0.04))),
        ('CAR_COUPE_BLACK', Car3('gt', (0.025, 0.025, 0.03))),
        ('CAR_MUSCLE_ORANGE', Car3('muscle', (0.80, 0.30, 0.03), stripe=(0.03, 0.03, 0.03))),
        ('CAR_MUSCLE_SILVER', Car3('muscle', (0.60, 0.61, 0.64), stripe=(0.05, 0.10, 0.40))),
        ('CAR_HATCH_LIME', Car3('compact', (0.06, 0.18, 0.58), sport_wheels=True)),
        ('CAR_HATCH_WHITE', Car3('compact', (0.82, 0.83, 0.84))),
        ('CAR_SUPER_RED', Car3('super', (0.62, 0.63, 0.66))),
        ('CAR_SUPER_YELLOW', Car3('super', (0.88, 0.66, 0.05))),
        ('CAR_SEDAN_SILVER', Car3('fullsize', (0.62, 0.60, 0.55))),
        ('CAR_SEDAN_BLUE', Car3('fullsize', (0.09, 0.17, 0.14))),
        ('CAR_TAXI', Car3('fullsize', (0.86, 0.64, 0.07), taxi=True)),
        ('CAR_SUV_BLACK', Car3('suv', (0.03, 0.03, 0.035))),
        ('CAR_SUV_WHITE', Car3('suv', (0.82, 0.82, 0.80))),
        ('CAR_POLICE', Car3('fullsize', (0.03, 0.03, 0.035), police=True)),
        ('CAR_HATCH5_RED', Car3('hatch5', (0.55, 0.06, 0.07))),
        ('CAR_HATCH5_GREEN', Car3('hatch5', (0.14, 0.26, 0.20))),
        ('CAR_PICKUP_WHITE', Car3('pickup', (0.80, 0.80, 0.78))),
        ('CAR_PICKUP_BLUE', Car3('pickup', (0.10, 0.18, 0.38))),
        ('CAR_VAN_WHITE', Car3('van', (0.84, 0.84, 0.82))),
        ('CAR_WAGON_BROWN', Car3('wagon', (0.42, 0.30, 0.18))),
        ('CAR_TUNER_GREEN', Car3('tuner', (0.20, 0.65, 0.25))),
        ('CAR_LUXURY_BLACK', Car3('luxury', (0.03, 0.03, 0.035))),
        ('CAR_MINIVAN_SILVER', Car3('minivan', (0.60, 0.61, 0.63))),
        ('CAR_BOXTRUCK_WHITE', Car3('boxtruck', (0.90, 0.90, 0.88))),
        ('CAR_YACHT_MAROON', Car3('yacht', (0.40, 0.05, 0.08))),
        ('CAR_AMBULANCE', Car3('van', (0.93, 0.93, 0.92), ambulance=True))]
# camera elevation levels: the game picks the one matching each car's real view angle
ELEV = [(16, 0.040, 136, 62, 24), (11, 0.050, 112, 46, 20), (7, 0.065, 86, 30, 14), (4, 0.090, 62, 18, 10)]
group_of = []
def group(): group_of.append(len(frames))
# frames per car set: 64 view angles at the two nearest elevations, 32 at the two far ones
CAR_ANGLES = (64, 64, 32, 32)
car_dims = []
# the owner's fleet (tools/fleet.py, art/fleet): pre-rendered frames replace the mesh cars (FLEET=0: old cars)
FLEET_DIR = os.path.join(os.path.dirname(__file__), '..', 'art', 'fleet')
FLEET = NEXT and os.environ.get('FLEET', '1') != '0' and os.path.exists(os.path.join(FLEET_DIR, 'fleet.json'))
if FLEET:
    import fleet
    FL = fleet.load(FLEET_DIR)
    assert [s_['slot'] for s_ in FL['slots']] == [n for n, _ in CARS]
    assert [tuple(x[:2]) for x in FL['elev']] == [(e, s_) for e, s_, *_ in ELEV] and tuple(FL['angles']) == CAR_ANGLES
    for sl in FL['slots']:
        begin(sl['slot'])
        for f in fleet.frames(FLEET_DIR, sl): add_image(*f)
        car_dims.append(fleet.dims(sl))
    print('fleet cars', round(time.time() - t0, 1), flush=True)
for name, car in ([] if FLEET else CARS):
    begin(name)
    tall = max(0, car.top_z() - 2.2) if hasattr(car, 'top_z') else (max(0, max([z for _, z in car.S['top']] + [car.S.get('box_z', (0, 0))[1]]) - 2.2) if hasattr(car, 'S') else 0)
    for (e, s_, w, up, dn), na in zip(ELEV, CAR_ANGLES):
        upx = up + int(np.ceil(tall / s_)) + (6 if tall else 0)
        # only headings 0..180 degrees are stored; the game mirrors them for the other half
        for i in range(na // 2 + 1): add(car, i * 2 * np.pi / na, np.radians(e), s_, w, upx, dn, ss=CAR_SS, outline=CAR_OUT)
    if hasattr(car, 'S'): car_dims.append((int(round((car.S['L'] / 2 - 0.05) * 16)), int(round((car.S['W'] / 2) * 16))))
    print(name, round(time.time() - t0, 1), flush=True)
group()
# people: 16 view directions, of which 9 (0..180 degrees) are stored and the rest drawn mirrored.
# Per stored direction 37 frames = idle (breathing) 0-3, walk 0-15, run 0-15, aim; then 8 knocked-down frames
# (8 directions) and 24 ragdoll tumble frames (3 views: from behind, side, front x 8 pitch angles).
PED_DIRS, PED_IDLE, PED_CYCLE = 9, 4, 16
PED_DIR_FRAMES = PED_IDLE + 2 * PED_CYCLE + 1
def ped_block(outfit, elev, s_, w, up, dn, samples=PED_SS):
    for d in range(PED_DIRS):
        yaw = d * 2 * np.pi / 16
        for f in range(PED_IDLE): add(HUMAN(outfit, f * 2 * np.pi / PED_IDLE, mode='idle'), yaw, np.radians(elev), s_, w, up, dn, ss=samples)
        for f in range(PED_CYCLE): add(HUMAN(outfit, f * 2 * np.pi / PED_CYCLE, mode='walk'), yaw, np.radians(elev), s_, w, up, dn, ss=samples)
        for f in range(PED_CYCLE): add(HUMAN(outfit, f * 2 * np.pi / PED_CYCLE, mode='run'), yaw, np.radians(elev), s_, w, up, dn, ss=samples)
        add(HUMAN(outfit, 0, mode='aim'), yaw, np.radians(elev), s_, w, up, dn, ss=samples)
    for d in range(8):
        add(HUMAN(outfit, 0, mode='down', down_seed=d % 3), d * 2 * np.pi / 8, np.radians(elev), s_, int(w * 2), up // 3, dn * 2, ss=samples)
    for view in (0.0, np.pi / 2, np.pi):
        for k in range(8):
            add(HUMAN(outfit, mode='tumble', tumble=k * 2 * np.pi / 8), view, np.radians(elev), s_, int(w * 2), int(up * 1.15), dn, shadow=False, ss=samples)
PED_DOWN = PED_DIRS * PED_DIR_FRAMES
PED_TUMBLE = PED_DOWN + 8
PED_BLOCK = PED_TUMBLE + 24
# The near camera projects the player at about 100 px. Keep a full stride
# and the grounded shadow inside the source canvas at every heading.
begin('PED_PLAYER')
PLAYER_ELEV = 21  # atan(camera height / distance) across all three foot views
ped_block('player', PLAYER_ELEV, 0.016, 128, 132, 24, samples=2)
# the player's two-handed weapon stances, stored after the player's (only) block:
# PED_PLAYER + PED_STANCE + direction * PED_NSTANCE + (SMG, shotgun, rifle, rocket launcher)
STANCES = ('smg', 'shotgun', 'rifle', 'rocket')
for d in range(PED_DIRS):
    for wpn in STANCES:
        add(HUMAN('player', 0, mode='aim', weapon=wpn), d * 2 * np.pi / 16, np.radians(PLAYER_ELEV), 0.016, 156, 132, 24, ss=2)
print('PED_PLAYER', round(time.time() - t0, 1), flush=True)
for name, outfit in (('PED_GREY', 'grey'), ('PED_RED', 'red'), ('PED_NAVY', 'navy'), ('PED_SUIT', 'suit'),
                     ('PED_GREEN', 'green'), ('PED_WHITE', 'white'), ('PED_COP', 'cop'),
                     ('PED_BOHDAN', 'bohdan'), ('PED_DEE', 'dee'), ('PED_MARTA', 'marta'), ('PED_WOMAN_A', 'woman_a'), ('PED_WOMAN_B', 'woman_b')):
    begin(name)
    ped_block(outfit, 15, 0.032, 72, 68, 14, samples=2)          # near
    ped_block(outfit, 6, 0.060, 40, 38, 8, samples=2)           # far (index + PED_BLOCK)
    print(name, round(time.time() - t0, 1), flush=True)
begin('BLOOD_POOL')
for e in (24, 12, 6):
    for k, sz in enumerate((0.30, 0.55, 0.80, 1.05)):
        col, m_, ox, oy = blood_pool(sz, np.radians(e), 0.03, k + e)
        add_image(col, m_, np.zeros_like(m_), ox, oy, int(round(0.03 * 16 * 256)))
begin('BLOOD_DROP')
col = np.zeros((4, 3, 3)); col[:] = (0.45, 0.03, 0.04); m_ = np.array([[0,1,0],[1,1,1],[1,1,1],[0,1,0]], bool)
add_image(col, m_, np.zeros_like(m_), -1, -2, int(round(0.03 * 16 * 256)))
# effects
def blob(w, h, color, core=None):
    j, i = np.mgrid[0:h, 0:w].astype(np.float32)
    r = np.sqrt(((i - w / 2 + 0.5) / (w / 2)) ** 2 + ((j - h / 2 + 0.5) / (h / 2)) ** 2)
    col = np.zeros((h, w, 3), np.float32); col[:] = color
    if core is not None: col[r < 0.45] = core
    return col, r < 1.0
begin('FX_SIREN')      # 0 red, 1 blue
for c in ((1.0, 0.10, 0.08), (0.15, 0.35, 1.0)):
    col, mm = blob(9, 5, c, (1, 1, 1)); add_image(col, mm, np.zeros_like(mm), -4, -2, int(0.03 * 16 * 256))
begin('FX_FLASH')
j, i = np.mgrid[0:9, 0:9]
star = (np.abs(i - 4) + np.abs(j - 4) <= 2) | ((i == 4) | (j == 4)) & (np.abs(i - 4) + np.abs(j - 4) <= 4)
col = np.zeros((9, 9, 3), np.float32); col[:] = (1.0, 0.85, 0.35); col[np.abs(i - 4) + np.abs(j - 4) <= 1] = (1, 1, 0.9)
add_image(col, star, np.zeros_like(star), -4, -4, int(0.025 * 16 * 256))
begin('FX_MARKER')     # 0 yellow (job start), 1 green (destination / checkpoint)
for c in ((1.0, 0.82, 0.10), (0.20, 0.95, 0.35)):
    W_, H_ = 24, 120
    j, i = np.mgrid[0:H_, 0:W_].astype(np.float32)
    xr = np.abs(i - W_ / 2 + 0.5) / (W_ / 2)
    fade = 1 - j / H_
    dens = (1 - xr ** 2) * (0.25 + 0.75 * (1 - fade) ** 0.5)
    thr = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])[(j.astype(int) & 3), (i.astype(int) & 3)] + 0.5) / 16
    mm = dens * 0.85 > thr
    col = np.zeros((H_, W_, 3), np.float32); col[:] = c
    col[xr < 0.3] = np.minimum(np.array(c) * 1.2 + 0.2, 1)
    add_image(col, mm, np.zeros_like(mm), -W_ // 2, -H_, int(0.035 * 16 * 256))
begin('FX_PICKUP')     # 0 pistol, 1 SMG, 2 health, 3 shotgun, 4 rifle, 5 rocket launcher
for kind in range(6):
    col = np.zeros((14, 18, 3), np.float32); mm = np.zeros((14, 18), bool)
    if kind == 2:
        mm[3:11, 7:11] = True; mm[5:9, 4:14] = True; col[:] = (0.95, 0.15, 0.15)
        ring = np.zeros_like(mm); ring[2:12, 3:15] = True; ring &= ~mm
        col[ring] = (0.95, 0.95, 0.95); mm |= ring
    else:
        if kind == 5:      # rocket launcher: fat tube, flared muzzle, grip and sight
            mm[3:8, 0:18] = True; mm[2:9, 0:2] = True; mm[8:11, 7:9] = True; mm[8:10, 11:13] = True; mm[1:3, 9:12] = True
        elif kind == 3:    # shotgun: long twin barrel, pump, stock
            mm[4:6, 0:18] = True; mm[6:8, 7:12] = True; mm[5:10, 0:4] = True; mm[6:9, 13:15] = True
        elif kind == 4:    # rifle: barrel, curved magazine, grip, stock
            mm[3:6, 0:18] = True; mm[6:9, 9:11] = True; mm[9:11, 10:12] = True; mm[6:10, 5:7] = True; mm[4:9, 0:3] = True
        else:
            mm[3:7, 2:16 if kind else 13] = True; mm[6:12, 4:7] = True
            if kind: mm[6:11, 10:12] = True; mm[4:6, 16:18] = True
        col[:] = (0.20, 0.21, 0.23) if kind != 5 else (0.24, 0.30, 0.16); col[3:4] = (0.55, 0.56, 0.60)
        glow = np.zeros_like(mm); glow[1:13, 0:18] = True; glow &= ~mm
        gj, gi = np.nonzero(glow); keep = (gi + gj) % 2 == 0
        g2 = np.zeros_like(mm); g2[gj[keep], gi[keep]] = True
        col[g2] = (0.35, 1.0, 0.45); mm |= g2
    add_image(col, mm, np.zeros_like(mm), -9, -18, int(0.03 * 16 * 256))
begin('FX_ROCKET')     # rocket in flight: hot exhaust core in a flame halo
col, mm = blob(9, 7, (1.0, 0.55, 0.10), (1.0, 0.95, 0.70)); add_image(col, mm, np.zeros_like(mm), -4, -3, int(0.03 * 16 * 256))
group()
begin('TREE'); add(Tree(), 0.0, np.radians(9), 0.05, 136, 142, 16)
begin('LAMP')
for i in range(8): add(Lamp(), i * 2 * np.pi / 8, np.radians(9), 0.05, 96, 145, 8)
group()
print('rendering', len(jobs), 'frames', flush=True)
# Posed models keep their mesh after rendering. Bound the live meshes
# by retiring the worker pool between batches, including on a cold build.
# Consume jobs in order so the palette samples and frame IDs stay stable.
cache = os.path.join(os.path.dirname(OUT_BIN), 'cache')
done = []
while jobs:
    done.extend(run_all(jobs[:256], cache, procs=min(8, os.cpu_count() or 1)))
    del jobs[:256]
frames = [done[f] if isinstance(f, int) else f for f in frames]
print('rendered', round(time.time() - t0, 1), flush=True)

# ----------------------------------------------------------- player frames at screen size
# v2.20: the player block is rendered at 0.016 m per pixel (from when the near camera showed the player at
# about 100 px), but the foot cameras now show the player at about 45 px, so the blitter skipped 2 of every
# 2.5 source pixels and the jacket, arms and face broke into noise. Average each 2x2 block (weighted by
# coverage) into a 0.032 m frame, the same scale as the other people's near frames: the drawn size is the
# same (upx doubles), the picture is properly filtered, and the player frames take a quarter of the ROM.
# PLAYER_DS=1 keeps the old frames.
PLAYER_DS = int(os.environ.get('PLAYER_DS', '2'))
frames_pal = list(frames)          # the palette is built from the frames as rendered, so no colour changes
def shrink(f, k, cv=0.5):
    rgb, mask, smask, ox, oy, upx = f
    px, py = ox % k, oy % k                              # pad so the block grid lines up with the anchor
    h, w = mask.shape
    H, W = -(-(h + py) // k) * k, -(-(w + px) // k) * k
    R = np.zeros((H, W, 3), np.float32); M_ = np.zeros((H, W), np.float32); S_ = np.zeros((H, W), np.float32)
    R[py:py + h, px:px + w] = rgb * mask[..., None]; M_[py:py + h, px:px + w] = mask; S_[py:py + h, px:px + w] = smask
    blk = lambda a: a.reshape(H // k, k, W // k, k, *a.shape[2:]).sum((1, 3))
    cov, sh = blk(M_), blk(S_)
    out = blk(R) / np.maximum(cov, 1e-6)[..., None]
    m = cov >= k * k * cv
    s = (sh + cov >= k * k / 2) & ~m
    return crop(out, m, s, (ox - px) // k, (oy - py) // k, upx * k)
if PLAYER_DS > 1:
    a = dict(sets)['PED_PLAYER']; b = min(s for _, s in sets if s > a)
    for i in range(a, b): frames[i] = shrink(frames[i], PLAYER_DS)
    print('player frames shrunk', b - a, flush=True)

# ----------------------------------------------------------- faraway people (v2.29)
# The far block (used past 13 m) is resampled from 0.060 to 0.080 m per pixel, area-weighted: about one source
# pixel per screen pixel at the switch, so the blitter no longer skips pixels and drops faces and legs.
# Its dark outline goes AROUND the person (outline_out below): drawn inside, it covered most of a body that is
# only 4 to 8 pixels wide. PED_FAR=0 keeps the old frames.
PED_FAR = os.environ.get('PED_FAR', '1') != '0'
FAR_SETS = []
def enlarge(f, k):
    rgb, mask, smask, ox, oy, upx = f
    r = lambda a: a.repeat(k, 0).repeat(k, 1)
    return (r(rgb), r(mask), r(smask), ox * k, oy * k, upx / k)
def far_frame(f):
    rgb, mask, smask, ox, oy, upx = shrink(enlarge(f, 3), 4, 0.6)
    return (rgb, mask, smask, ox, oy, int(round(upx)))
if PED_FAR:
    for name, a in sets:
        if name.startswith('PED_') and name != 'PED_PLAYER':
            FAR_SETS.append(name)
            for i in range(a + PED_BLOCK, a + 2 * PED_BLOCK): frames[i] = far_frame(frames[i])
    print('far people', len(FAR_SETS), 'sets', flush=True)
def outline_out(f, c=0.09):
    pad = lambda a: np.pad(a, ((1, 1), (1, 1)) + ((0, 0),) * (a.ndim - 2))
    rgb, mask, smask, ox, oy, upx = f
    if not mask.any(): return f
    r2, m, s = pad(rgb).copy(), pad(mask), pad(smask)
    g = m.copy(); g[1:] |= m[:-1]; g[:-1] |= m[1:]; g[:, 1:] |= m[:, :-1]; g[:, :-1] |= m[:, 1:]
    g &= ~m; r2[g] = c
    return (r2, m | g, s & ~g, ox - 1, oy - 1, upx)

# ----------------------------------------------------------- crisper sprites (v2.32)
# Averaging a render down to a game pixel softens faces, collars, belts, panel gaps and window frames. Give each
# pixel back the difference from its neighbours inside the silhouette (an unsharp mask on brightness, so hues
# stay). SHARP_PED / SHARP_CAR set the strength, 0 = off. Applied after the cache and after the palette samples.
SHARP_PED = float(os.environ.get('SHARP_PED', '0.7')); SHARP_CAR = float(os.environ.get('SHARP_CAR', '0.45'))
def sharpen(f, k):
    rgb, mask, smask, ox, oy, upx = f
    if mask.size < 25 or not mask.any(): return f
    l = rgb.mean(-1) * mask
    P, Q = np.pad(l, 1), np.pad(mask.astype(np.float32), 1)
    h, w = mask.shape
    W3 = ((1, 2, 1), (2, 4, 2), (1, 2, 1))
    s = sum(W3[i][j] * P[i:i + h, j:j + w] for i in range(3) for j in range(3))
    n = sum(W3[i][j] * Q[i:i + h, j:j + w] for i in range(3) for j in range(3))
    b = s / np.maximum(n, 1)
    g = np.clip((l + k * (l - b)) / np.maximum(l, 0.02), 0.55, 1.6)
    return (np.clip(np.where(mask[..., None], rgb * g[..., None], rgb), 0, 1), mask, smask, ox, oy, upx)
for (name, a), b in zip(sets, [s for _, s in sets[1:]] + [len(frames)]):
    k = SHARP_PED if name.startswith('PED_') else SHARP_CAR if name.startswith('CAR_') else 0
    if k:
        for i in range(a, b): frames[i] = sharpen(frames[i], k)

# ----------------------------------------------------------- outlines
# A dark line along the inside of each silhouette (the sprite keeps its size, so drawing costs nothing
# extra): cars and people read better against the busy facades and streets. Applied after the render
# cache, so changing it never re-renders. Off since v2.32 (owner: it covers detail); SPR_OUTLINE=1 brings it back; OUTLINE_CAR / OUTLINE_PED are the
# brightness kept on the edge pixels (0 = black, 1 = no outline); OUTLINE_SETS picks the sets by prefix
# (trees and lamps use OUTLINE_CAR; the street props in append_props.py use OUTLINE_PROP).
SPR_OUTLINE = os.environ.get('SPR_OUTLINE', '0') != '0'
def outline_frame(f, k):
    rgb, mask, smask, ox, oy, upx = f
    if mask.size < 4 or not mask.any(): return f
    m = np.pad(mask, 1)
    inner = m[1:-1, 1:-1] & m[:-2, 1:-1] & m[2:, 1:-1] & m[1:-1, :-2] & m[1:-1, 2:]
    edge = mask & ~inner
    rgb = rgb.copy(); rgb[edge] *= k
    return (rgb, mask, smask, ox, oy, upx)
if SPR_OUTLINE:
    k_car = float(os.environ.get('OUTLINE_CAR', '0.15'))
    k_ped = float(os.environ.get('OUTLINE_PED', '0.18'))
    pick = tuple(os.environ.get('OUTLINE_SETS', 'CAR_,PED_,TREE,LAMP').split(','))
    ends = [s for _, s in sets[1:]] + [len(frames)]
    n_out = 0
    for (name, a), b in zip(sets, ends):
        if not name.startswith(pick) or name.startswith('CAR_WRECK'): continue
        k = k_ped if name.startswith('PED_') else k_car
        for i in range(a, b): frames[i] = outline_out(frames[i]) if name in FAR_SETS and i >= a + PED_BLOCK else outline_frame(frames[i], k); n_out += 1
    print('outlined', n_out, 'frames', flush=True)

# ----------------------------------------------------------- palette (k-means)
rng = np.random.default_rng(1)
bounds = [0] + group_of
quota = {0: 110000, 1: 90000, 2: 25000}
# v2.2: k-means in CIELAB, and every car set gets the same share of the car samples (by pixel count the
# big vans and the near views took most of the colours; the blue Camaro and the navy wagon suffered).
# PAL_LAB=0 brings back the old palette (sqrt-RGB, samples by pixel count).
PAL_LAB = os.environ.get('PAL_LAB', '1') != '0'
NSETF = sum(n // 2 + 1 for n in CAR_ANGLES)
samp = []
for gi in range(len(group_of)):
    fr_g = frames_pal[bounds[gi]:bounds[gi + 1]]
    if PAL_LAB and gi == 0 and len(fr_g) % NSETF == 0:
        nset = len(fr_g) // NSETF
        for k in range(nset):
            px = np.concatenate([f[0][f[1]] for f in fr_g[k * NSETF:(k + 1) * NSETF]]).astype(np.float32)
            samp.append(px[rng.choice(len(px), min(quota[gi] // nset, len(px)), replace=False)])
        continue
    px = np.concatenate([f[0][f[1]] for f in fr_g]).astype(np.float32)
    samp.append(px[rng.choice(len(px), min(quota[gi], len(px)), replace=False)])
samp = np.concatenate(samp)
def srgb2lab(c):
    c = np.clip(c, 0, 1)
    l = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]], np.float32)
    xyz = l @ M.T / np.array((0.9505, 1.0, 1.089), np.float32)
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1).astype(np.float32)
if PAL_LAB:
    tolab = srgb2lab
else:
    def tolab(c): return np.sqrt(np.clip(c, 0, 1)) * np.array((1.0, 1.25, 0.8), np.float32)  # rough perceptual
S = tolab(samp)
cent = S[rng.choice(len(S), NCOL - 1, replace=False)]
for it in range(18):
    lab = np.empty(len(S), np.int32)
    for k in range(0, len(S), 20000):
        lab[k:k + 20000] = ((S[k:k + 20000, None, :] - cent[None]) ** 2).sum(-1).argmin(1)
    for c in range(len(cent)):
        m = lab == c
        cent[c] = S[m].mean(0) if m.any() else S[rng.integers(len(S))]
if PAL_LAB:
    for k in range(0, len(S), 20000):                         # each colour = the mean of its samples, in RGB
        lab[k:k + 20000] = ((S[k:k + 20000, None, :] - cent[None]) ** 2).sum(-1).argmin(1)
    pr = np.stack([samp[lab == c].mean(0) if (lab == c).any() else samp[0] for c in range(NCOL - 1)])
    pal_rgb = np.concatenate([pr, SHADOW[None]]).astype(np.float32)
    pal_lab = tolab(pal_rgb)
else:
    pal_lab = np.concatenate([cent, tolab(SHADOW[None])])        # last = shadow colour
    pal_rgb = (pal_lab / np.array((1.0, 1.25, 0.8), np.float32)) ** 2
SH_IDX = NCOL                                                # index of shadow colour (1-based)

# ------------------------------------------------------------------- write
BAYER2 = (np.array([[0, 2], [3, 1]], np.float32) + 0.5) / 4 - 0.5
DITHER_AMP = float(os.environ.get('DITHER_AMP', '0.015'))
blob = bytearray(); table = []
for col, mask, smask, ox, oy, upx in frames:
    h, w = mask.shape
    lab = np.zeros((h, w), np.uint8)
    if mask.any():
        yy, xx = np.mgrid[0:h, 0:w]                          # a trace of 2x2 dither (0.05 until v2.32: its dots read as low resolution)
        cd = np.clip(col + (BAYER2[yy & 1, xx & 1] * DITHER_AMP)[..., None], 0, 1)
        L_ = tolab(cd[mask])
        idx = np.empty(len(L_), np.int32)
        for k in range(0, len(L_), 20000):
            idx[k:k + 20000] = ((L_[k:k + 20000, None, :] - pal_lab[None, :NCOL - 1]) ** 2).sum(-1).argmin(1)
        lab[mask] = idx + 1
    lab[smask] = SH_IDX
    off = len(blob)
    blob += lab.T.tobytes()                                  # column-major
    while len(blob) % 4: blob.append(0)
    table.append((w, h, ox, oy, upx, off))
open(OUT_BIN, 'wb').write(blob)

L = ['#include "assets.h"', '', 'const SprFrame spr_frames[%d] = {' % len(table)]
for w, h, ox, oy, upx, off in table:
    L.append('  {%d,%d,%d,%d,%d,%d},' % (w, h, ox, oy, upx, off))
L.append('};')
L.append('const unsigned short spr_palette[%d] = {' % NCOL)
def rgb15(c):
    r, g, b = [min(31, int(round(v * 31))) for v in np.clip(c, 0, 1)]
    return r | (g << 5) | (b << 10)
L.append('  ' + ','.join(str(rgb15(c)) for c in pal_rgb) + ',')
L.append('};')
def lamp_info(self):
    """where the lamps are, for the game's night light dots (1/16 m): front height, rear height,
    front half-spacing, rear half-spacing, roof height (siren)"""
    S, L2 = self.S, self.L / 2
    zbf = float(self.bot(L2 - 0.15)); hood = float(self.body(L2 - 0.15)) - zbf
    fh = zbf + hood - S.get('lamp_top', 0.06) - S.get('lamp_h', 0.11) / 2 + 0.03
    zbr = float(self.bot(-L2 + 0.15)); deck = float(self.body(-L2 + 0.15)) - zbr
    rh = zbr + deck - 0.04 - S.get('tail_h', 0.20) / 2
    flat = self.hw * (S.get('lamp_y0', 0.45) + S.get('lamp_y1', 0.90)) / 2
    rlat = self.hw * (0.80 if S.get('tl', 'corner') in ('vertical',) else 0.72)
    roof = self.top_z()
    q = lambda v: int(round(v * 16))
    return [q(fh), q(rh), q(flat), q(rlat), q(roof)]
car_lamps = [fleet.lamps(sl) for sl in FL['slots']] if FLEET else \
            [lamp_info(car) if hasattr(car, 'top_z') else [10, 13, 11, 12, 24] for _, car in CARS]
L.append('const unsigned char car_lamps[%d][5] = {' % len(car_lamps))
L.append('  ' + ' '.join('{%s},' % ','.join(str(v) for v in c) for c in car_lamps))
L.append('};')
L.append('const unsigned char car_dims[%d][2] = {' % len(car_dims))
L.append('  ' + ' '.join('{%d,%d},' % d for d in car_dims))
L.append('};')
open(OUT_C, 'w').write('\n'.join(L) + '\n')
H = ['#ifndef ASSETS_H', '#define ASSETS_H',
     'typedef struct { unsigned char w, h; signed char ox; signed short oy; unsigned short upx; unsigned int off; } SprFrame;',
     'extern const SprFrame spr_frames[];', 'extern const unsigned short spr_palette[];',
     'extern const unsigned char spr_pixels[];', '#define SPR_NCOL %d' % NCOL, '#define SPR_PAL_BASE 103',
     'extern const unsigned char car_dims[][2];   /* half length, half width per car set (1/16 m) */',
     'extern const unsigned char car_lamps[][5];  /* front/rear lamp height, front/rear half spacing, roof height (1/16 m) */',
     '#define CAR_SET_FRAMES %d' % sum(n // 2 + 1 for n in CAR_ANGLES), '#define CAR_NSETS %d' % len(car_dims),
     '#define PED_DIR_FRAMES %d' % PED_DIR_FRAMES, '#define PED_CYCLE %d' % PED_CYCLE, '#define PED_IDLE %d' % PED_IDLE, '#define PED_DOWN %d' % PED_DOWN,
     '#define PED_TUMBLE %d' % PED_TUMBLE, '#define PED_BLOCK %d' % PED_BLOCK,
     '#define PED_STANCE %d' % PED_BLOCK, '#define PED_NSTANCE %d' % len(STANCES)]
for name, base in sets: H.append('#define %s %d' % (name, base))
H.append('#define SPR_NFRAMES %d' % len(table))
H.append('#endif')
open(os.path.join(os.path.dirname(OUT_C), 'assets.h'), 'w').write('\n'.join(H) + '\n')
print('frames', len(table), 'bytes', len(blob), 'time', round(time.time() - t0, 1))

# contact sheet for review
if len(sys.argv) > 3:
    from PIL import Image
    pal8 = np.zeros((256, 3)); pal8[1:NCOL + 1] = pal_rgb; pal8[0] = (0.42, 0.42, 0.44)
    names = dict(sets)
    pick = [names[n] + k for n in ('CAR_HATCH5_RED', 'CAR_PICKUP_WHITE', 'CAR_VAN_WHITE') for k in (4, 12, 20)] + [names['CAR_POLICE'] + 4] + \
           [names['PED_PLAYER'] + k for k in (0, 3, 13, 17, 36, 39)] + [names['PED_COP'] + k for k in (13, 35, PED_BLOCK + 13)] + \
           [names['PED_WHITE'] + 4, names['PED_GREEN'] + 22, names['PED_GREY'] + 144, names['FX_MARKER'], names['FX_PICKUP'] + 1, names['FX_SIREN']]
    tiles = []
    for fi in pick:
        w, h, ox, oy, upx, off = table[fi]
        a = np.frombuffer(blob[off:off + w * h], np.uint8).reshape(w, h).T
        img = pal8[a]
        canvas = np.full((160, 140, 3), 0.42); canvas[:min(160, h), :min(140, w)] = img[:160, :140]
        tiles.append(canvas)
    rows = [np.concatenate(tiles[i:i + 8], 1) for i in range(0, len(tiles) - len(tiles) % 8, 8)]
    Image.fromarray((np.concatenate(rows, 0) * 255).astype(np.uint8)).save(sys.argv[3])
