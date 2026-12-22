"""Pack repeated garage material runs independently per view, for random access."""

def compress(runs):
    # Codes 0..191 are literal (six materials x 32 lengths).
    # Codes 192..255 copy 3..66 previous runs, distance 1..256.
    out = bytearray()
    i = 0
    while i < len(runs):
        start = max(0, i-256)
        n = 3
        at = runs.rfind(runs[i:i+n], start, i+n-1) if i+n <= len(runs) else -1
        if at < 0:
            assert runs[i] < 192
            out.append(runs[i])
            i += 1
            continue
        while n < 66 and i+n < len(runs) and runs[at+n] == runs[i+n]:
            n += 1
        out.extend((192+n-3,i-at-1))
        i += n
    # Check every byte, including overlapping copies.
    check = bytearray()
    stream = iter(out)
    for code in stream:
        if code < 192:
            check.append(code)
        else:
            distance = next(stream)+1
            for _ in range(code-192+3):
                check.append(check[-distance])
    assert check == runs
    return out
