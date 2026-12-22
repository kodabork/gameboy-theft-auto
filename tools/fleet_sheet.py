"""Display the 30 new cars directly from a built GBA cartridge."""

from pathlib import Path
from struct import unpack_from
import json
from car_pack import decode
from PIL import Image, ImageDraw, ImageFont
import subprocess

rom = Path("build/steelharbor.gba").read_bytes()
symbols = {
    a[2]: int(a[0], 16) - 0x08000000
    for line in subprocess.check_output(
        ["llvm-nm", "build/steelharbor.elf"], text=True
    ).splitlines()
    if len(a := line.split()) == 3
}
base = symbols["spr_pack"]


def read(fmt, offset):
    return unpack_from("<" + fmt, rom, offset)


pal = [(0, 0, 0)] * 104
for value in read("120H", symbols["spr_palette"]):
    pal.append(tuple(round(255 * ((value >> shift) & 31) / 31) for shift in (0, 5, 10)))
pal[223] = (101, 113, 122)


def sprite(index):
    w, h = read("BB", symbols["spr_frames"] + 12 * index)
    table = base + read("I", base + index * 4)[0]
    address = read("I", table)[0]
    start = base + (address & 0x7fffffff)
    pixels = decode(rom, start) if address >> 31 else memoryview(rom)[start:]
    out = Image.new("RGBA", (w, h))
    for x in range(w):
        off, lo, hi = read("HBB", table + 4 + 4 * x)
        for y in range(lo, hi):
            pixel = pixels[off + y - lo]
            if pixel:
                out.putpixel((x, y), pal[pixel] + (255,))
    return out


def font(size, face="SansCondensed-Bold"):
    return ImageFont.truetype("DejaVu" + face + ".ttf", size)


names = [
    c["display"].upper()
    for c in json.loads(Path("art/borough/catalog.json").read_text())
]
assert len(set(names)) == 30
# Ignore colors so that a repainted copy also fails this check. Compare
# silhouettes across views, since several models have similar rear profiles.
seen = {}
for number in range(1, 70):
    shapes = []
    for angle in (0, 10, 16, 24, 32):
        mask = sprite((number - 1) * 100 + angle).getchannel("A")
        assert mask.getbbox()
        shape = mask.crop(mask.getbbox()).resize((64, 32), Image.Resampling.NEAREST)
        shapes.append(shape.tobytes())
    key = tuple(shapes)
    if number >= 40 and key in seen:
        raise ValueError(f"Cars {seen[key]} and {number} have identical silhouettes")
    seen[key] = number
print(
    f"Checked 30 additions against 39 original cars, {len(seen)} distinct silhouette sets"
)
paper = "#dbe0e1"
ink = "#192632"
orange = "#fa6a30"
page = Image.new("RGB", (2320, 2656), ink)
draw = ImageDraw.Draw(page)
draw.rectangle((50, 42, 61, 132), fill=orange)
draw.text(
    (86, 36),
    "GAMEBOY THEFT AUTO    /    NEW YORK",
    font=font(25, "SansMono-Bold"),
    fill="#a6b5c0",
)
draw.text((82, 62), "Borough Collection", font=font(65), fill="white")
draw.text((2268, 76), "30 NEW CARS", font=font(43), fill=orange, anchor="rm")
draw.text(
    (2268, 125),
    "REAR  +  FRONT     /     2× PIXELS",
    font=font(21, "SansMono-Bold"),
    fill="white",
    anchor="rm",
)
for n, name in enumerate(names):
    x = 48 + (n % 3) * 744
    y = 174 + (n // 3) * 246
    draw.rectangle((x, y, x + 734, y + 236), fill=paper)
    draw.rectangle((x, y, x + 734, y + 45), fill="#354555")
    draw.text(
        (x + 17, y + 9), str(n + 40), fill="#ff995a", font=font(23, "SansMono-Bold")
    )
    draw.text((x + 69, y + 7), name, fill="white", font=font(25))
    for offset, pose in ((184, 10), (550, 24)):
        car = sprite(3900 + n * 100 + pose)
        w, h = car.size
        assert w * 2 <= 358 and h * 2 <= 182
        car = car.resize((w * 2, h * 2), Image.Resampling.NEAREST)
        page.paste(car, (x + offset - w * 2 // 2, y + 141 - h * 2 // 2), car)
page.save("build/Borough-Collection.png")
