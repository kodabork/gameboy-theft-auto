"""The rolling credits (v3.11): src/credits.h from the text below and the car artists named in the two CREDITS.md files.
'*' starts a heading. The font has A-Z, 0-9 and ! $ * + - . / : ? ( ) , ' > % <   (at most 38 letters a line).
  python3 tools/make_credits.py src/credits.h
"""
import re, sys, unicodedata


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
            if name not in artists: artists.append(name)
    if 'fleet' in f and 'SPAEHLING' not in artists: artists.append('SPAEHLING')
lines = [x for a in artists for x in (a, '')]     # one to a line and room between: the screen has 96 letters (see below)

TEXT = ["*GAMEBOY THEFT AUTO", "*NEW YORK", '', '', "A GAME BY", 'KODABORK', '', '',
        '*THE PEOPLE OF NEW YORK', '', 'NIKO', 'ROMAN', 'MARTA', 'JINX', 'INES', 'ZOYA', 'DANNY', 'RICO', 'DEE', 'RUDY', '',
        '*AND THE ONES WHO HAD IT COMING', '', 'VICTOR MORAN', 'TESTA', 'BELLOSI', 'KANE', 'COLE MERCER', 'LEV', '', '',
        '*AND', '', 'STEVE THE ROACH', 'AS HIMSELF', '', '', '', '',
        '*CAR MODELS', '', 'FROM SKETCHFAB AND OBJAVERSE', 'CC BY 4.0, CHANGED FOR THIS GAME', '', '', '', ''] + lines + ['', '',
        '*PEOPLE', 'MAKEHUMAN', '', '', '*STREET FURNITURE AND LIGHT', 'POLY HAVEN', '', '', '*WALLS AND ROOFS', 'AMBIENTCG', '', '', '', '',
        'NO CATS WERE HARMED.', 'ONE PUDDLE WAS SWUM IN.', '', '', '', '', '*THANK YOU FOR PLAYING', '', 'THE CITY IS STILL YOURS']
for t in TEXT:
    assert len(t.lstrip('*')) <= 38 and re.fullmatch(r"[A-Z0-9 .'\-+*,:!?()/%$<>]*", t), t
# Letters are hardware sprites, 96 at most; what is over is drawn into the picture, which took the roll to 7 fps
n = [len(t.lstrip('*').replace(' ', '')) for t in TEXT]
worst = max(sum(n[i:i + 14]) for i in range(len(n)))
assert worst <= 96, [(sum(n[i:i + 14]), TEXT[i:i + 14]) for i in range(len(n)) if sum(n[i:i + 14]) > 96]
with open(sys.argv[1], 'w') as f:
    f.write('/* written by tools/make_credits.py; the car artists come from art/fleet and art/borough CREDITS.md */\n')
    f.write('static const char *const credit_lines[] = {\n' + ''.join('    "%s",\n' % t for t in TEXT) + '};\n#define NCREDITS %d\n' % len(TEXT))
print('credits:', len(TEXT), 'lines,', len(artists), 'car artists, at most', worst, 'letters at once')
