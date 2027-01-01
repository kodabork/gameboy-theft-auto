"""The rolling credits: src/credits.h from the text below and the car artists named in the two CREDITS.md files.
The models are CC BY 4.0: the names must be in every copy of the game (v3.12: out, then back in at the owner's word).
Their heading comes again every few names, so that nobody wonders who they are.
'*' starts a heading. The font has A-Z, 0-9 and ! $ * + - . / : ? ( ) , ' > % <   (at most 38 letters a line).
  python3 tools/make_credits.py src/credits.h
"""
import json, re, sys, unicodedata


def plain(name):
    name = unicodedata.normalize('NFKD', name.replace('\u2122', '')).encode('ascii', 'ignore').decode().upper()
    return re.sub(' +', ' ', re.sub(r"[^A-Z0-9 .'\-+]", ' ', name)).strip()


artists = []
for f in ('art/fleet/CREDITS.md', 'art/borough/CREDITS.md'):
    for line in open(f, encoding='utf-8'):
        if re.match(r'\| \d+ \|', line):
            links = re.findall(r'\[([^\]]+)\]\(https?://[^)]*\)', line)
            name = re.search(r'by \[([^\]]+)\]', line)
            name = plain(name.group(1) if name else links[-1])
            assert name, line
            if name.replace(' ', '') not in [a.replace(' ', '') for a in artists]: artists.append(name)
    if 'fleet' in f and 'SPAEHLING' not in artists: artists.append('SPAEHLING')
lines = []                                       # one to a line and room between: the screen has 96 letters (see below)
for i, a in enumerate(artists):
    if i % 6 == 0: lines += ['', '*CAR MODELS BY', '']
    lines += [a, '']

# The songs (art/sound/CREDITS.md): their licences want every artist and title named too
music = {}
for g in json.load(open('art/sound/songs.json')):
    if 'artist' in g: music.setdefault(plain(g['artist']), []).append(plain(re.sub(r' *\(.*', '', g['title'])))
songs = []
# the engines: these recordings are CC BY, so their names must stay
ENGINES = ['*ENGINES RECORDED BY', '', 'SOUNDHOLDER', '', 'YLEARKISTO', 'IKBENRAAR', 'ENGINEMUSIC', '', 'DEZORIS', 'BIHOLAO', '', '', 'FLORIANREICHELT', 'EDITBOY23', '', '', '', 'FREESOUND.ORG', 'CHANGED FOR THIS GAME', '', '', '', '', '']
# the voices: EARS and most of the others ask for it too
VOICES = ['*VOICES', '', '', 'THE 107 SPEAKERS OF EARS', '', '', 'JULIUS RICHTER', 'YI-CHIAO WU', '', 'STEVEN KRENN', 'SIMON WELKER', '', '', '', '', 'BUNLONG LAY', 'SHINJI WATANABE', '', '', 'ALEXANDER RICHARD', 'TIMO GERKMANN', '', '', '',
          '*POLICE VOICES', '', '', 'XCVG SYSTEMS', 'ANGUS MACNAUGHTON', '', 'TIM.KAHN', 'THEUNCERTAINMAN', '', '', '', 'MOUSEPATROL', 'PYRO13DJT', 'DERSUPERANTON', '', '', '', 'TEKGNOSIS', 'CONLEEC', 'THEF1LIKE', '', '', 'DRAGONBOI50120', 'CIARANM758', '', '',
          '', 'CUT FOR THIS GAME', '', '', '', '', '']
for i, (a, t) in enumerate(music.items()):
    if i % 4 == 0: songs += ['', '', '*MUSIC BY', '', '']
    songs += [a] + list(dict.fromkeys(t)) + ['', '']

TEXT = ["*GAMEBOY THEFT AUTO", "*NEW YORK", '', '', "A GAME BY", 'KODABORK', '', '',
        '*THE PEOPLE OF NEW YORK', '', 'NIKO', 'ROMAN', 'MARTA', 'JINX', 'INES', 'ZOYA', 'DANNY', 'RICO', 'DEE', 'RUDY', '',
        '*AND THE ONES WHO HAD IT COMING', '', 'VICTOR MORAN', 'TESTA', 'BELLOSI', 'KANE', 'COLE MERCER', 'LEV', '', '',
        '*AND', '', 'STEVE THE ROACH', 'AS HIMSELF', '', '', '', '',
        '*MADE WITH', '', 'MAKEHUMAN', 'POLY HAVEN', 'AMBIENTCG', 'FREESOUND', 'OPENGAMEART', 'MOCAP.CS.CMU.EDU', '', '', '', '', '', ''] + songs + ['', '', 'CREATIVE COMMONS SONGS,', 'CUT FOR THIS GAME', '', '', '', '', '', ''] + ENGINES + VOICES + ['', '', '', '',
        '*THE CARS', '', 'MODELS FROM SKETCHFAB AND OBJAVERSE', 'CC BY 4.0, CHANGED FOR THIS GAME', '', '', '', ''] + lines + ['', '', '', '',
        'NO CATS WERE HARMED.', 'ONE PUDDLE WAS SWUM IN.', '', '', '', '', '*THANK YOU FOR PLAYING', '', 'THE CITY IS STILL YOURS']
for t in TEXT:
    assert len(t.lstrip('*')) <= 38 and re.fullmatch(r"[A-Z0-9 .'\-+*,:!?()/%$<>]*", t), t
# Letters are hardware sprites, 96 at most; what is over is drawn into the picture, which took the roll to 7 fps
n = [len(t.lstrip('*').replace(' ', '')) for t in TEXT]
worst = max(sum(n[i:i + 14]) for i in range(len(n)))
assert worst <= 96, [(sum(n[i:i + 14]), TEXT[i:i + 14]) for i in range(len(n)) if sum(n[i:i + 14]) > 96]
with open(sys.argv[1], 'w') as f:
    f.write('/* written by tools/make_credits.py */\n')
    f.write('static const char *const credit_lines[] = {\n' + ''.join('    "%s",\n' % t for t in TEXT) + '};\n#define NCREDITS %d\n' % len(TEXT))
print('credits:', len(TEXT), 'lines,', len(artists), 'car artists, at most', worst, 'letters at once')
