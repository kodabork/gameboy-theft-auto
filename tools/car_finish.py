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
        self.lens = closest([[89,13,19],[174,24,29],[225,47,39],[238,125,45]])
        self.plate = closest([[27,28,32],[198,163,80],[230,200,124]])
        self.rgb = rgb
        # Quantize once for the cartridge's shared 119-colour sprite ramp.
        grid = np.indices((32,32,32)).reshape(3,-1).T*8
        self.lookup = np.concatenate([closest(chunk) for chunk in np.array_split(grid,32)])
        self.carbon = closest([[25,28,33],[54,62,68],[80,90,98]])

    def apply(self, pixels, tags, parts, sx, sy, slot, sn, cs, se, ce, scale, raw):
        body = (pixels != 0) & (pixels != 223)
        model = slot['id']
        _,height,length = slot['dims_m']
        z, lat, halfw, halfh, plate = REAR[model]
        # Use the authored render for lighting. The nearby paint codes
        # carry the game's body colour, stripes and service liveries.
        active = body & (parts>0)
        original = raw[active].astype(float)
        base = self.rgb[pixels[active]-104].astype(float)
        src = original @ [.30,.59,.11]
        value = base @ [.30,.59,.11]
        paint = parts[active]==1
        neutral = (base.max(1)-base.min(1)) < 34
        # Preserve stripes, service liveries and the AE86's white paint.
        metal = base*.64 + original*.36
        color = base*.74 + value[:,None]*.12 + src[:,None]*.14
        color += ((src-134)*.18)[:,None]
        color = np.where(neutral[:,None],metal,color)
        if model==32:
            color[neutral & (value>145)] *= 1.09
        if model==25:
            # Preserve the original metallic blue-grey finish of the coupe.
            color = original*.92
            color[src<32] = [17,22,27]
        base[paint] = color[paint]
        pane = (parts[active]==2) & (sy[active] > height*.54*ce - abs(cs)*se*length*.20)
        base[pane] = [9,15,22]+original[pane]*.30
        # Retain wheel spoke detail and dark tyre sidewalls.
        rim = (tags[active]==5)|(parts[active]==4)
        base[rim] = base[rim]*.52 + original[rim]*.52
        q = np.clip((base+4)//8,0,31).astype(int)
        pixels[active] = self.lookup[q @ [1024,32,1]]
        # Suppress isolated paint sparkles at native resolution while
        # leaving the silhouette, lamps, trim and material boundaries alone.
        solid = body & (parts==1)
        mid = pixels[1:-1,1:-1]
        keep = solid[1:-1,1:-1].copy()
        for a,b in [(0,1),(1,0),(2,1),(1,2)]:
            keep &= solid[a:a+mid.shape[0],b:b+mid.shape[1]]
        if keep.any():
            values = np.stack([p[keep] for p in (pixels[:-2,1:-1],pixels[2:,1:-1],
                               pixels[1:-1,:-2],pixels[1:-1,2:],mid)])
            levels = self.rgb[values-104] @ [.30,.59,.11]
            order = np.argsort(levels,axis=0)[2]
            k = np.arange(len(order))
            mid[keep] = np.where(abs(levels[order,k]-levels[-1])>38,values[order,k],values[-1])
        if model==25:
            # The wing's underside is in shadow behind the cabin.
            upper = sy > 1.23*ce - 1.85*cs*se
            if cs < -.45:
                blade = upper & body & (sy > 1.34*ce)
                pixels[blade] = self.carbon[np.clip(raw[blade,1]//80,0,2)]
                tags[blade] = 0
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
        pixels[surround & (parts != 1)] = self.plate[0]
        tags[surround] = 0
        pixels[lens] = self.lens[1]
        pixels[lens & (dy < -.48*halfh)] = self.lens[0]
        pixels[lens & (dy > .14*halfh)] = self.lens[2]
        pixels[lens & (dx > .66*halfw) & (dy > 0)] = self.lens[3]
        if plate and cs > .64:
            frame = body & (abs(u) < .212) & (abs(h-plate) < .104)
            pixels[frame] = self.plate[0]
            tags[frame] = 0
            panel = body & (abs(u) < .18) & (abs(h-plate) < .078)
            pixels[panel] = self.plate[1]
            pixels[panel & (h > plate+.022)] = self.plate[2]
            if scale < .065:
                text = panel & (abs(h-plate) < .030) & (abs(u)<.14)
                pixels[text & (np.cos(u*69) > -.16)] = self.plate[0]
