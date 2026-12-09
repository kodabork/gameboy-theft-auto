# The next version's car line-up: original designs with real-world proportions, from the 60s to today.
# Each car is given by its key measurements (metres, distances along the car measured from the front
# bumper), turned into the side profiles carmesh.MeshCar lofts.
from carmesh import MeshCar

def make(L, W, H, wb, fo, wr, nose, cowl, cowl_h, ws, roof_end, bl, deck_h, tail_z, ride=0.16, tw=0.22, **opt):
    L2 = L / 2
    X = lambda d: L2 - d
    body = [(L2, nose - 0.28), (L2 - 0.03, nose - 0.06), (L2 - 0.14, nose), (X(cowl * 0.55), nose + (cowl_h - nose) * 0.62), (X(cowl), cowl_h)]
    if L - bl > 0.25:                                   # a deck or tailgate step behind the rear glass
        body += [(X(bl), deck_h), (X(L - 0.16), tail_z), (-L2 + 0.03, tail_z - 0.05), (-L2, tail_z - 0.26)]
    else:                                               # rear glass runs down to the tail (hatch, wagon, SUV, van)
        body += [(X(L - 0.10), deck_h), (-L2 + 0.02, deck_h - 0.04), (-L2, deck_h - 0.24)]
    bulge = opt.pop('ws_bulge', 0.03)
    roof = [(X(cowl), cowl_h), (X(cowl + (ws - cowl) * 0.5), (cowl_h + H) / 2 + bulge), (X(ws), H - 0.02),
            (X((ws + roof_end) / 2), H), (X(roof_end), H - 0.03)]
    if bl - roof_end > 0.12:
        roof += [(X(roof_end + (bl - roof_end) * 0.5), (H + deck_h) / 2 + opt.pop('bl_bulge', 0.04)), (X(bl), deck_h)]
    else:
        roof += [(X(bl), deck_h)]
    bot = [(L2, ride + 0.10), (L2 - 0.30, ride), (-L2 + 0.30, ride), (-L2, ride + 0.12)]
    spec = dict(L=L, W=W, wb=wb, xf=L2 - fo, wr=wr, tw=tw, body=body, bot=bot, roof=roof)
    if opt.pop('pickup', False):
        spec['bed'] = (-L2 + 0.05, X(bl) - 0.03, ride + 0.62)
    spec.update(opt)
    return spec

M = {}
# ---------------------------------------------------------------- modern (2010s - 2020s)
M['sedan_mid'] = make(4.88, 1.85, 1.45, 2.83, 0.95, 0.34, 0.80, 1.50, 1.00, 2.30, 3.25, 3.95, 1.07, 1.04, drl=True, c_pillar=0.38, lamp_h=0.10, grille_w=0.42, grille_h=0.22, tail_h=0.16)
M['sedan_compact'] = make(4.55, 1.78, 1.44, 2.70, 0.90, 0.32, 0.78, 1.38, 0.98, 2.10, 3.00, 3.62, 1.05, 1.02, drl=True, c_pillar=0.34, lamp_h=0.10, grille_w=0.38, grille_h=0.18, tail_h=0.15)
M['hatch_modern'] = make(4.25, 1.79, 1.46, 2.62, 0.88, 0.32, 0.78, 1.35, 0.98, 2.05, 3.65, 4.05, 1.04, 1.04, drl=True, c_pillar=0.42, lamp_h=0.10, grille_w=0.40, grille_h=0.18, tail_h=0.22, tail_y0=0.55)
M['crossover'] = make(4.55, 1.86, 1.66, 2.68, 0.90, 0.36, 0.95, 1.35, 1.14, 2.05, 3.85, 4.30, 1.20, 1.18, ride=0.24, tw=0.24, drl=True, c_pillar=0.45, lamp_h=0.10, grille_w=0.44, grille_h=0.26, tail_h=0.20, rocker=0.16)
M['suv_large'] = make(5.10, 1.98, 1.80, 2.95, 0.95, 0.39, 1.05, 1.45, 1.22, 2.10, 4.70, 4.98, 1.30, 1.28, ride=0.25, tw=0.25, drl=True, c_pillar=0.20, lamp_h=0.12, grille_w=0.48, grille_h=0.36, grille_chrome=True, tail_h=0.24, rocker=0.12)
M['pickup_crew'] = make(5.85, 2.03, 1.92, 3.68, 1.00, 0.40, 1.15, 1.55, 1.30, 2.15, 3.45, 3.55, 1.34, 1.34, ride=0.28, tw=0.26, pickup=True, lamp_h=0.16, lamp_y0=0.50, grille_w=0.50, grille_h=0.42, grille_chrome=True, tail_h=0.30, tail_y0=0.82, chrome_bumper=True)
M['van_cargo'] = make(5.95, 2.02, 2.55, 3.66, 0.95, 0.36, 1.00, 1.00, 1.18, 1.75, 5.85, 5.92, 1.25, 1.25, ride=0.22, tw=0.24, blind=1.95, lamp_h=0.16, grille_w=0.45, grille_h=0.30, tail_h=0.50, tail_y0=0.85, ws_bulge=0.06)
M['minivan'] = make(5.15, 1.99, 1.75, 3.08, 0.95, 0.35, 0.95, 1.20, 1.10, 2.10, 4.70, 5.05, 1.20, 1.18, ride=0.18, tw=0.24, drl=True, c_pillar=0.30, lamp_h=0.12, grille_w=0.42, grille_h=0.20, tail_h=0.30, tail_y0=0.80)
M['luxury'] = make(5.20, 1.92, 1.48, 3.10, 0.95, 0.35, 0.82, 1.65, 1.02, 2.50, 3.55, 4.20, 1.08, 1.06, drl=True, chrome_trim=True, c_pillar=0.40, lamp_h=0.09, grille_w=0.30, grille_h=0.30, grille_chrome=True, tail_h=0.14, spokes=10, spoke_w=0.16)
M['pony_modern'] = make(4.80, 1.92, 1.38, 2.72, 0.92, 0.36, 0.84, 1.62, 1.02, 2.40, 3.08, 3.85, 1.06, 1.05, doors=2, tw=0.26, c_pillar=0.30, lamp_h=0.09, grille_w=0.48, grille_h=0.20, tail_h=0.14, tail_y0=0.30, spokes=10, spoke_w=0.14)
M['ev_fastback'] = make(4.70, 1.85, 1.44, 2.88, 0.85, 0.34, 0.72, 1.30, 0.92, 2.15, 2.90, 4.15, 1.02, 1.02, drl=True, c_pillar=0.25, lamp_h=0.06, grille_w=0.01, grille_h=0.01, tail_h=0.08, tail_y0=0.05, bl_bulge=0.10)
M['supercar'] = make(4.50, 1.98, 1.15, 2.65, 1.05, 0.34, 0.62, 1.55, 0.82, 2.30, 2.75, 3.80, 0.98, 0.96, ride=0.11, tw=0.29, doors=2, c_pillar=0.15, lamp_h=0.06, lamp_y0=0.55, grille_w=0.40, grille_h=0.10, tail_h=0.08, tail_y0=0.25, spokes=5, spoke_w=0.12, bl_bulge=0.08)
M['box_truck'] = make(7.20, 2.25, 2.35, 4.30, 1.10, 0.44, 1.20, 1.05, 1.40, 1.55, 2.05, 2.15, 1.55, 1.55, ride=0.32, tw=0.28, box=((-3.60, 1.42), (0.80, 3.30)), box_col=(0.88, 0.88, 0.86), lamp_h=0.18, grille_w=0.52, grille_h=0.40, tail_h=0.30)
M['police_suv'] = dict(M['crossover'], police=True)
M['taxi'] = dict(M['sedan_mid'], taxi=True)
# ---------------------------------------------------------------- 2000s
M['sedan_00s'] = make(4.82, 1.80, 1.46, 2.75, 0.95, 0.32, 0.82, 1.50, 1.00, 2.20, 3.20, 3.80, 1.04, 1.02, c_pillar=0.35, lamp_h=0.13, grille_w=0.40, grille_h=0.16, tail_h=0.18, ws_bulge=0.05, bl_bulge=0.06)
M['hatch_00s'] = make(4.00, 1.70, 1.48, 2.48, 0.85, 0.30, 0.80, 1.25, 0.98, 1.95, 3.45, 3.85, 1.02, 1.02, c_pillar=0.40, lamp_h=0.12, grille_w=0.34, grille_h=0.14, tail_h=0.24, tail_y0=0.60)
M['suv_00s'] = make(4.80, 1.90, 1.82, 2.85, 0.90, 0.38, 1.05, 1.35, 1.22, 1.95, 4.55, 4.75, 1.28, 1.28, ride=0.26, tw=0.24, c_pillar=0.25, lamp_h=0.14, grille_w=0.46, grille_h=0.32, grille_chrome=True, tail_h=0.30, tail_y0=0.82, rocker=0.10)
M['pickup_00s'] = make(5.40, 1.98, 1.85, 3.30, 0.95, 0.38, 1.10, 1.45, 1.26, 2.00, 2.75, 2.85, 1.30, 1.30, ride=0.26, tw=0.24, pickup=True, doors=2, lamp_h=0.16, grille_w=0.48, grille_h=0.38, grille_chrome=True, tail_h=0.30, tail_y0=0.82, chrome_bumper=True)
M['tuner_00s'] = make(4.40, 1.72, 1.36, 2.60, 0.92, 0.32, 0.72, 1.40, 0.95, 2.15, 2.85, 3.70, 1.00, 1.00, ride=0.10, doors=2, c_pillar=0.30, lamp_h=0.10, grille_w=0.38, grille_h=0.10, tail_h=0.12, spokes=6, spoke_w=0.12, alloy=(0.75, 0.76, 0.80), wing=True)
M['wagon_00s'] = make(4.80, 1.80, 1.48, 2.75, 0.92, 0.32, 0.82, 1.45, 1.00, 2.15, 4.40, 4.72, 1.06, 1.06, c_pillar=0.30, lamp_h=0.12, grille_w=0.40, grille_h=0.16, tail_h=0.30, tail_y0=0.78, rails=True)
# ---------------------------------------------------------------- 1990s
M['sedan_90s'] = make(4.75, 1.76, 1.40, 2.70, 0.95, 0.31, 0.78, 1.55, 0.96, 2.25, 3.25, 3.75, 1.00, 0.98, c_pillar=0.32, lamp_h=0.12, lamp_y0=0.42, grille_w=0.40, grille_h=0.10, tail_h=0.16, ws_bulge=0.01, bl_bulge=0.01, rc_f=0.22, rc_r=0.18)
M['police_90s'] = make(5.40, 1.98, 1.44, 2.92, 1.05, 0.33, 0.80, 1.85, 0.98, 2.55, 3.65, 4.15, 1.02, 1.00, c_pillar=0.35, lamp_h=0.12, grille_w=0.40, grille_h=0.14, chrome_bumper=True, tail_h=0.16, ws_bulge=0.01, rc_f=0.25, rc_r=0.20, police=True)
M['taxi_90s'] = dict(M['police_90s'], police=False, taxi=True)
M['tuner_90s'] = make(4.35, 1.75, 1.28, 2.45, 0.95, 0.31, 0.66, 1.55, 0.88, 2.25, 2.70, 3.65, 0.98, 0.98, ride=0.11, doors=2, c_pillar=0.25, lamp_h=0.07, lamp_y0=0.50, grille_w=0.35, grille_h=0.08, tail_h=0.12, tail_y0=0.10, spokes=5, spoke_w=0.13, bl_bulge=0.07)
M['hatch_90s'] = make(3.85, 1.65, 1.40, 2.42, 0.80, 0.29, 0.76, 1.20, 0.94, 1.85, 3.30, 3.70, 0.98, 0.98, c_pillar=0.38, lamp_h=0.11, grille_w=0.32, grille_h=0.10, tail_h=0.22, tail_y0=0.62, ws_bulge=0.01, rc_f=0.20, rc_r=0.16)
M['suv_90s'] = make(4.65, 1.82, 1.78, 2.75, 0.85, 0.37, 1.05, 1.30, 1.20, 1.80, 4.45, 4.60, 1.26, 1.26, ride=0.26, tw=0.24, c_pillar=0.20, lamp_h=0.14, grille_w=0.46, grille_h=0.28, tail_h=0.32, tail_y0=0.84, ws_bulge=0.0, rc_f=0.15, rc_r=0.12, rocker=0.10)
M['minivan_90s'] = make(4.90, 1.86, 1.70, 2.95, 0.90, 0.33, 0.85, 1.05, 1.02, 1.95, 4.55, 4.85, 1.10, 1.10, ride=0.17, c_pillar=0.28, lamp_h=0.11, grille_w=0.36, grille_h=0.10, tail_h=0.28, tail_y0=0.80, ws_bulge=0.02)
M['wagon_90s'] = make(4.85, 1.75, 1.45, 2.75, 0.95, 0.31, 0.78, 1.50, 0.96, 2.20, 4.50, 4.78, 1.00, 1.00, c_pillar=0.28, lamp_h=0.12, grille_w=0.38, grille_h=0.10, tail_h=0.30, tail_y0=0.80, ws_bulge=0.01, rc_f=0.20, rc_r=0.16, rails=True)
# ---------------------------------------------------------------- 1980s
M['sedan_80s'] = make(4.70, 1.72, 1.38, 2.65, 0.95, 0.30, 0.76, 1.55, 0.94, 2.10, 3.20, 3.55, 0.98, 0.96, c_pillar=0.30, lamp_h=0.13, lamp_y0=0.30, grille_w=0.30, grille_h=0.14, grille_chrome=True, chrome_bumper=True, chrome_trim=True, tail_h=0.18, ws_bulge=0.0, bl_bulge=0.0, rc_f=0.10, rc_r=0.10, roll=0.03)
M['wedge_80s'] = make(4.30, 1.76, 1.24, 2.45, 0.95, 0.31, 0.64, 1.65, 0.86, 2.30, 2.65, 3.45, 0.96, 0.96, ride=0.12, doors=2, c_pillar=0.20, lamp_h=0.05, grille_w=0.30, grille_h=0.06, tail_h=0.12, tail_y0=0.08, ws_bulge=0.0, bl_bulge=0.0, rc_f=0.15, rc_r=0.10)
M['pickup_80s'] = make(5.30, 1.98, 1.80, 3.30, 0.90, 0.38, 1.12, 1.40, 1.28, 1.85, 2.55, 2.60, 1.30, 1.30, ride=0.28, tw=0.24, pickup=True, doors=2, lamp_h=0.14, lamp_y0=0.55, grille_w=0.55, grille_h=0.32, grille_chrome=True, chrome_bumper=True, tail_h=0.30, tail_y0=0.82, ws_bulge=0.0, rc_f=0.10, rc_r=0.08, roll=0.02)
M['van_80s'] = make(5.10, 1.95, 2.05, 3.00, 0.80, 0.36, 1.00, 0.95, 1.12, 1.55, 4.95, 5.05, 1.20, 1.20, ride=0.22, tw=0.24, blind=1.70, lamp_h=0.14, grille_w=0.48, grille_h=0.26, chrome_bumper=True, tail_h=0.40, tail_y0=0.85, ws_bulge=0.0, rc_f=0.12, rc_r=0.10)
# ---------------------------------------------------------------- 1960s - 70s
M['muscle_fastback'] = make(4.65, 1.85, 1.30, 2.72, 0.92, 0.34, 0.86, 1.62, 0.98, 2.22, 2.68, 4.05, 1.00, 0.98, ride=0.14, tw=0.26, doors=2, c_pillar=0.0, lamp_h=0.12, lamp_y0=0.55, grille_w=0.80, grille_h=0.16, chrome_bumper=True, tail_h=0.12, tail_y0=0.18, spokes=5, spoke_w=0.12, ws_bulge=0.01, bl_bulge=0.0, rc_f=0.15, rc_r=0.12, stripe=(0.95, 0.95, 0.95))
M['muscle_coupe'] = make(4.90, 1.90, 1.32, 2.80, 0.98, 0.34, 0.88, 1.72, 1.00, 2.32, 3.05, 3.60, 1.02, 1.00, ride=0.14, tw=0.25, doors=2, c_pillar=0.30, lamp_h=0.13, lamp_y0=0.40, grille_w=0.80, grille_h=0.18, grille_chrome=True, chrome_bumper=True, chrome_trim=True, tail_h=0.14, tail_y0=0.20, ws_bulge=0.0, bl_bulge=0.0, rc_f=0.12, rc_r=0.10)
M['land_yacht'] = make(5.60, 2.00, 1.36, 3.10, 1.10, 0.34, 0.88, 2.05, 1.00, 2.65, 3.50, 3.85, 1.02, 1.00, ride=0.16, tw=0.23, doors=2, c_pillar=0.35, lamp_h=0.12, lamp_y0=0.38, grille_w=0.80, grille_h=0.20, grille_chrome=True, chrome_bumper=True, chrome_trim=True, tail_h=0.12, tail_y0=0.25, ws_bulge=0.0, bl_bulge=0.0, rc_f=0.10, rc_r=0.10, vinyl=True)
M['classic_pickup'] = make(5.00, 1.90, 1.75, 3.00, 0.85, 0.36, 1.10, 1.35, 1.24, 1.70, 2.35, 2.40, 1.26, 1.26, ride=0.26, tw=0.22, pickup=True, doors=2, lamp_h=0.16, lamp_y0=0.62, grille_w=0.50, grille_h=0.30, grille_chrome=True, chrome_bumper=True, tail_h=0.20, tail_y0=0.86, ws_bulge=0.0, rc_f=0.30, rc_r=0.10)
M['limo'] = make(7.20, 1.95, 1.48, 5.10, 0.95, 0.35, 0.82, 1.65, 1.02, 2.50, 5.50, 6.15, 1.08, 1.06, drl=True, chrome_trim=True, c_pillar=0.40, lamp_h=0.09, grille_w=0.30, grille_h=0.30, grille_chrome=True, tail_h=0.14, doors=4)
M['ambulance'] = make(6.60, 2.20, 2.30, 3.90, 0.95, 0.38, 1.05, 1.00, 1.20, 1.55, 2.00, 2.10, 1.40, 1.40, ride=0.26, tw=0.26, box=((-3.30, 1.35), (0.70, 2.95)), box_col=(0.94, 0.94, 0.93), lamp_h=0.16, grille_w=0.45, grille_h=0.30, tail_h=0.30, ambulance=True)

PAINT = {'white': (0.80, 0.80, 0.79), 'black': (0.035, 0.035, 0.04), 'grey': (0.32, 0.33, 0.35), 'silver': (0.56, 0.57, 0.59),
         'blue': (0.06, 0.10, 0.22), 'red': (0.42, 0.04, 0.05), 'green': (0.10, 0.18, 0.13), 'beige': (0.55, 0.50, 0.40),
         'yellow': (0.88, 0.66, 0.05), 'orange': (0.80, 0.30, 0.03), 'brown': (0.30, 0.20, 0.12), 'lime': (0.30, 0.60, 0.15)}
import os as _os
if _os.environ.get('LOOK2'):                        # brighter, cleaner colours: real paint in sunlight
    PAINT.update({'red': (0.62, 0.035, 0.04), 'blue': (0.07, 0.15, 0.40), 'green': (0.10, 0.28, 0.16), 'grey': (0.38, 0.39, 0.41)})

# ---------------------------------------------------------------- details: every car gets its own face, tail and wheels
DARKCLAD = (0.07, 0.07, 0.075)
STYLE = {
    'sedan_mid':       dict(hl='slim', gr='slot', tl='L', wh='spoke5', fog=True),
    'sedan_compact':   dict(hl='swept', gr='mesh', tl='corner', wh='multi', sunroof=True),
    'hatch_modern':    dict(hl='swept', gr='mesh', intake_w=0.80, tl='vertical', wh='turbine', lip=True),
    'crossover':       dict(hl='slim', gr='egg', tl='thin', wh='multi', rails=True, two_tone=DARKCLAD, fog=True),
    'suv_large':       dict(hl='rect', gr='big', tl='vertical', wh='multi', rails=True, sunroof=True, alloy=(0.75, 0.76, 0.79)),
    'pickup_crew':     dict(hl='rect', gr='big', tl='vertical', wh='truck', fog=True),
    'van_cargo':       dict(hl='stack', gr='bars', tl='vertical', wh='steel', front_plate=True),
    'minivan':         dict(hl='swept', gr='bars', grille_chrome=True, tl='vertical', wh='hubcap', moulding=True),
    'luxury':          dict(hl='slim', gr='vbars', grille_chrome=True, tl='bar', wh='multi', pipes=2, alloy=(0.78, 0.79, 0.82)),
    'pony_modern':     dict(hl='swept', gr='mesh', grille_w=0.55, tl='strip3', wh='spoke5', alloy=(0.16, 0.16, 0.17), pipes=2, scoop=True, hood_black=True),
    'ev_fastback':     dict(hl='slim', gr='none', tl='thin', wh='turbine', intake_w=0.40),
    'supercar':        dict(hl='slim', gr='mesh', grille_w=0.60, grille_h=0.10, tl='thin', wh='multi', alloy=(0.15, 0.15, 0.16), vent=True, lip=True, front_plate=False, pipes=2),
    'box_truck':       dict(hl='stack', gr='big', tl='round2', wh='truck'),
    'police_suv':      dict(hl='slim', gr='egg', tl='thin', wh='steel', bullbar=True, rails=False, two_tone=None),
    'taxi':            dict(wh='hubcap'),
    'sedan_00s':       dict(hl='rect', gr='bars', grille_chrome=True, tl='corner', wh='hubcap', moulding=True),
    'hatch_00s':       dict(hl='swept', gr='mesh', tl='vertical', wh='spoke5', lip=True),
    'suv_00s':         dict(hl='rect', gr='vbars', grille_chrome=True, tl='vertical', wh='multi', rails=True, two_tone=(0.40, 0.41, 0.43), fog=True),
    'pickup_00s':      dict(hl='stack', gr='egg', grille_chrome=True, tl='vertical', wh='truck', two_tone=(0.55, 0.56, 0.58)),
    'tuner_00s':       dict(hl='swept', gr='mesh', tl='round4', wh='mesh', vent=True, pipes=1),
    'wagon_00s':       dict(hl='rect', gr='bars', tl='L', wh='spoke5'),
    'sedan_90s':       dict(hl='rect', gr='bars', tl='bar', wh='hubcap', moulding=True),
    'police_90s':      dict(hl='rect', gr='bars', tl='corner', wh='steel'),
    'taxi_90s':        dict(hl='rect', gr='bars', grille_chrome=True, tl='corner', wh='hubcap'),
    'tuner_90s':       dict(hl='popup', gr='slot', tl='bar', wh='dish', lip=True),
    'hatch_90s':       dict(hl='rect', gr='bars', tl='vertical', wh='steel'),
    'suv_90s':         dict(hl='square4', gr='egg', tl='vertical', wh='truck', two_tone=(0.55, 0.48, 0.36)),
    'minivan_90s':     dict(hl='rect', gr='slot', tl='vertical', wh='hubcap', moulding=True),
    'wagon_90s':       dict(hl='rect', gr='egg', grille_chrome=True, tl='corner', wh='hubcap', wood=True),
    'sedan_80s':       dict(hl='square4', gr='vbars', tl='strip3', wh='hubcap'),
    'wedge_80s':       dict(hl='popup', gr='slot', tl='bar', wh='turbine', louvres=True, moulding=True),
    'pickup_80s':      dict(hl='square4', gr='egg', tl='vertical', wh='steel', two_tone=(0.60, 0.61, 0.63)),
    'van_80s':         dict(hl='square4', gr='bars', tl='vertical', wh='steel', moulding=True),
    'muscle_fastback': dict(hl='round2', gr='bars', tl='strip3', wh='rally', scoop=True, pipes=2),
    'muscle_coupe':    dict(hl='round4', gr='egg', tl='bar', wh='dish', scoop=True, hood_black=True, pipes=2),
    'land_yacht':      dict(hl='square4', gr='vbars', tl='bar', wh='hubcap', whitewall=True),
    'classic_pickup':  dict(hl='round2', gr='big', tl='round2', wh='steel', whitewall=True, two_tone=(0.90, 0.88, 0.80)),
    'limo':            dict(hl='slim', gr='vbars', grille_chrome=True, tl='bar', wh='multi', alloy=(0.80, 0.81, 0.84)),
    'ambulance':       dict(hl='stack', gr='bars', tl='vertical', wh='steel', fog=True),
}
for _n, _st in STYLE.items(): M[_n] = dict(M[_n], **_st)
