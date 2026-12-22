# Downloads the free (CC0) source assets the art tools can build on into build/dl (git-ignored):
#   MakeHuman base body, body-shape targets, skeleton and skin weights (makehumancommunity/makehuman on GitHub)
#   Poly Haven photo-scanned props (api.polyhaven.com), 1k textures
# Usage: python3 tools/fetch_cc0.py [prop names...]
import json, os, sys, urllib.request
OUT = os.path.join(os.path.dirname(__file__), '..', 'build', 'dl')
UA = {'User-Agent': 'Mozilla/5.0 (asset fetch for a hobby game)'}
MH = 'https://raw.githubusercontent.com/makehumancommunity/makehuman/master/makehuman/data/'
MH_FILES = ['3dobjs/base.obj', 'rigs/default.mhskel', 'rigs/default_weights.mhw'] + ['targets/macrodetails/%s.target' % t for t in (
    'caucasian-female-young', 'caucasian-male-young', 'african-female-young', 'african-male-young', 'asian-female-young', 'asian-male-young',
    'universal-male-young-maxmuscle-averageweight', 'universal-male-young-averagemuscle-maxweight', 'universal-female-young-averagemuscle-minweight',
    'universal-female-young-averagemuscle-maxweight', 'universal-female-young-minmuscle-averageweight')]
PROPS = ['fire_hydrant', 'metal_trash_can', 'concrete_road_barrier', 'utility_box_01', 'exterior_aircon_unit',
         'modular_street_seating', 'trashbag', 'wooden_picnic_table']

def get(url, path):
    if os.path.exists(path): return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120).read()
    open(path, 'wb').write(data); print(path, len(data))

for f in MH_FILES: get(MH + f, os.path.join(OUT, 'mh', os.path.basename(f)))
for name in (sys.argv[1:] or PROPS):
    d = os.path.join(OUT, 'ph', name)
    info = json.loads(urllib.request.urlopen(urllib.request.Request('https://api.polyhaven.com/files/' + name, headers=UA), timeout=60).read())['gltf']
    g = info['1k' if '1k' in info else sorted(info)[0]]['gltf']
    get(g['url'], os.path.join(d, os.path.basename(g['url'])))
    for p, v in g['include'].items():
        if p.endswith('.bin') or 'diff' in p: get(v['url'], os.path.join(d, p))
