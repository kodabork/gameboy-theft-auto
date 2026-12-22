"""The garage's material masks: which pixels of a car are paint (1), hub (4), rim (5) or none of these (0).

Within one car a pixel's colour and the material above it nearly always tell its material (v2.41). So each car has
a table of guesses, and a view only stores where the guess is wrong. render.c car_tune reads this:
  guess   a byte for each of the 120 sprite colours: two bits of next material for each material above it
  view    u16 number of codes, then codes: 0..191 = (code & 63) right guesses, then one pixel whose material is the
          guess ^ (1 + code / 64); 192..255 = (code - 192) right guesses
Transparent pixels never change the material. Materials are numbered 0..3 in the order above."""
import numpy as np

NUMBER = {0: 0, 1: 1, 4: 2, 5: 3}


def pack(views):
    """views: [(pixels, tags)] of one car. Returns its guesses and one stream per view."""
    seen = np.zeros((4, 256, 4), int)
    todo = []
    for pixels, tags in views:
        at, last = [], 0
        for colour, tag in zip(pixels, tags):
            tag = NUMBER[tag]
            if colour:
                assert 104 <= colour <= 223
                seen[last, colour, tag] += 1
                at.append((colour, last, tag))
            else:
                assert tag == last
                at.append((0, last, tag))
            last = tag
        todo.append(at)
    guess = seen.argmax(-1)
    guess[:, 223] = guess[:, 0] = range(4)              # the shadow carries on what is above it
    for m in range(4):
        guess[m, seen[m].sum(-1) == 0] = m
    out = []
    for at in todo:
        codes, run = bytearray(), 0
        for colour, last, tag in at:
            wrong = int(guess[last, colour]) ^ tag
            if wrong:
                codes.append((wrong - 1) * 64 + run)
                run = 0
            else:
                run += 1
                if run == 63:
                    codes.append(255)
                    run = 0
        if run:
            codes.append(192 + run)
        out.append(len(codes).to_bytes(2, "little") + bytes(codes))
    table = bytes(int(sum(int(guess[m, c]) << 2 * m for m in range(4))) for c in range(104, 224))
    for (pixels, tags), stream in zip(views, out):
        assert [NUMBER[t] for t in tags] == unpack(table, pixels, stream)
    return table, out


def unpack(table, pixels, stream):
    out, m = [], 0
    pixels = iter(pixels)

    def right():
        c = next(pixels)
        return table[c - 104] >> 2 * m & 3 if c else m

    for code in stream[2:]:
        for _ in range(code & 63):
            m = right()
            out.append(m)
        if code < 192:
            m = right() ^ (1 + (code >> 6))
            out.append(m)
    assert next(pixels, None) is None
    return out
