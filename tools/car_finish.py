"""Bake material highlights and model-specific rear details into garage and street sprites."""
import numpy as np

# Height of lens, lateral centre, half width, half height and plate height
# in metres. Zero plate height preserves an existing badge, spare or grille.
REAR = {
    1:(.77,.73,.16,.08,.68), 2:(.73,.73,.18,.09,.52), 3:(.85,.80,.09,.19,.69),
    4:(.80,1.03,.09,.18,0), 5:(.91,1.06,.11,.12,0), 6:(.92,1.02,.10,.14,0),
    7:(.66,.72,.085,.13,.52), 8:(.86,.76,.09,.21,.65), 9:(.85,.66,.07,.19,.64),
    10:(.70,.64,.20,.095,.48), 11:(.70,.52,.13,.09,.51), 12:(.68,.64,.18,.09,.50),
    13:(.74,.65,.20,.08,.57), 14:(.87,.62,.24,.092,.56), 15:(.77,.78,.14,.09,.55),
    16:(.68,.65,.13,.08,.50), 17:(.74,.70,.19,.08,.51), 18:(.73,.72,.19,.09,.48),
    19:(.63,.65,.22,.08,.43), 20:(.67,.72,.21,.08,.43), 21:(.70,.65,.17,.08,.45),
    22:(.72,.68,.18,.09,.44), 23:(.69,.72,.16,.07,0), 24:(.76,.69,.23,.09,.50),
    25:(.77,.72,.19,.10,.51), 26:(.69,.64,.17,.085,.49), 27:(.68,.59,.17,.085,.46),
    28:(.72,.56,.16,.08,.49), 29:(.67,.65,.18,.08,.48), 30:(.90,.66,.09,.17,.66),
    31:(.84,.71,.16,.09,.63), 32:(.68,.54,.22,.085,.65), 33:(.86,.65,.19,.09,.59),
    34:(.92,.72,.09,.19,.70), 35:(.67,.59,.08,.105,.48), 36:(.81,.73,.18,.08,.62),
    37:(.74,.79,.10,.14,0), 38:(.91,.92,.10,.18,0), 39:(.96,.85,.13,.23,.62)
}


class Finish:
    def __init__(self, rgb):
        def closest(c):
            return 104 + ((np.asarray(c)[...,None,:] - rgb)**2 @ [.30,.59,.11]).argmin(-1)
        self.lens = closest([[89,13,19],[214,20,24],[252,67,45],[252,145,52]])
        self.plate = closest([[23,25,33],[235,191,81],[248,221,135]])
        self.glass = closest([[24,34,46],[36,52,71],[49,74,95],[68,96,119],[98,130,150],[152,179,196]])
        self.lum = rgb @ [.30,.59,.11]
        self.rim = closest(rgb*1.42+10)
        self.white = closest(rgb*1.19+6)
        self.coat = closest(rgb*.81 + [39,43,48])

    def apply(self, pixels, tags, parts, sx, sy, slot, sn, cs, se, ce, scale):
        """Project in the car's local coordinates, using the original material mask."""
        body = (pixels != 0) & (pixels != 223)
        idx = np.maximum(pixels.astype(int)-104, 0)
        idx[~body] = 0
        model = slot['id']
        _,height,length = slot['dims_m']
        z, lat, halfw, halfh, plate = REAR[model]
        # Cabin glass catches the sky at its upper edge and a narrow
        # diagonal reflection. Keep low glass (lamps) and dark trim intact.
        pane = (parts == 2) & body & (sy > height*.55*ce - abs(cs)*se*length*.20)
        if pane.any():
            v = np.clip((sy-sy[pane].min()) / max(.20, np.ptp(sy[pane])), 0, 1)
            band = abs(sx + .65*sy - .45)
            light = .5 + 2.9*v + np.clip(self.lum[idx]/75-.6,-.4,1)
            light += np.clip(1-band/.23,0,1)*1.85
            pixels[pane] = self.glass[np.clip(light[pane].astype(int),0,5)]
            tags[pane] = 0
        rim = body & (tags == 5)
        pixels[rim] = self.rim[idx[rim]]
        # Catch light along the upper crease without bleaching white roofs.
        edge = (parts == 1) & body & (np.roll(parts,1,axis=0) != 1)
        edge &= (sy > height*.47) & (self.lum[idx] > 45) & (self.lum[idx] < 190)
        edge[0] = False
        pixels[edge] = self.coat[idx[edge]]
        if model == 32:  # White AE86 upper panels, retain the black lower trim.
            lacquer = (parts == 1) & body & (self.lum[idx] > 105)
            pixels[lacquer] = self.white[idx[lacquer]]
        if cs < .38:
            return
        # Recover lateral coordinate and height on the rear face.
        f = .12 - length*.5
        u = (sx + f*sn)/cs
        h = (sy - (f*cs + u*sn)*se)/ce
        dx,dy = abs(u)-lat,h-z
        visible = body & ((u < 0) | (cs > .68))
        lens = visible & (abs(dx) < halfw) & (abs(dy) < halfh)
        if model in (11,16,20,25,26,27,28,29,35):
            lens &= ((abs(dx)-halfw*.49)/(.5*halfw))**2 + (dy/halfh)**2 <= 1
        elif model in (10,12,14):
            lens &= abs(abs(dx)-halfw*.33) > max(.021, scale*.45)
        surround = visible & (abs(dx)<halfw+.026) & (abs(dy)<halfh+.032)
        pixels[surround] = self.plate[0]
        tags[surround] = 0
        pixels[lens] = self.lens[1]
        pixels[lens & (dy < -.48*halfh)] = self.lens[0]
        pixels[lens & (dy > .14*halfh)] = self.lens[2]
        pixels[lens & (dx > .66*halfw) & (dy > 0)] = self.lens[3]
        if plate and cs > .58:
            frame = body & (abs(u) < .212) & (abs(h-plate) < .104)
            pixels[frame] = self.plate[0]
            tags[frame] = 0
            panel = body & (abs(u) < .18) & (abs(h-plate) < .078)
            pixels[panel] = self.plate[1]
            pixels[panel & (h > plate+.022)] = self.plate[2]
            if scale < .065:
                text = panel & (abs(h-plate) < .030) & (abs(u)<.14)
                pixels[text & (np.cos(u*69) > -.16)] = self.plate[0]
