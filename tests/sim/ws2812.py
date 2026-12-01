"""Decode WS2812 frames from a Wokwi VCD recording: high ~0.4 us = 0, ~0.8 us = 1, a long low = end of frame."""
import re


def _edges(path, sig):
    txt = open(path).read()
    ids = {name: code for code, name in re.findall(r"\$var wire 1 (\S+) (\S+) \$end", txt)}
    t, out = 0, []
    for line in txt.split("\n"):
        if line.startswith("#"):
            t = int(line[1:])
        elif line[:1] in "01" and line[1:] == ids[sig]:
            out.append((t, int(line[0])))
    return out


def frames(path, sig):
    """Returns (list of frames as bit lists, list of high-pulse widths in ns)."""
    out, bits, highs, rise, fall = [], [], [], None, None
    for t, v in _edges(path, sig):
        if v:
            if fall is not None and t - fall > 50000 and bits:
                out.append(bits)
                bits = []
            rise = t
        elif rise is not None:
            highs.append(t - rise)
            bits.append(1 if t - rise > 600 else 0)
            fall = t
    if bits:
        out.append(bits)
    return out, highs


def pixels(bits):
    return [int("".join(map(str, bits[i * 24:(i + 1) * 24])), 2) for i in range(len(bits) // 24)]


def shape(bits, serpentine=True):
    """8 strings of '#' (lit) and '.' as the panel shows them."""
    px = pixels(bits)
    return ["".join("#" if px[r * 8 + (7 - c if serpentine and r % 2 else c)] else "." for c in range(8)) for r in range(8)]


def colours(bits):
    names = set()
    for p in pixels(bits):
        g, r, b = p >> 16, p >> 8 & 255, p & 255
        names.add("off" if not p else "red" if r and not g and not b else "green" if g > max(r, b) else "blue" if b >= max(r, g) else "mixed")
    return names
