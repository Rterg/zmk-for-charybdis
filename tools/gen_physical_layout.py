"""Generates the Charybdis 4x6 physical layout (56 keys) for charybdis.dtsi.

Usage (from the repository root), after editing the numbers below:

    python tools/gen_physical_layout.py config/boards/shields/charybdis/charybdis.dtsi

It rewrites the `keys` block of the physical layout in place.

Position order matches the vendor matrix transform: 4 rows of 12 (left outer->inner,
then right inner->outer), then thumbs: 3 left + 2 right, then 2 left + 1 right.
Units are centi-keys; rotation is centi-degrees clockwise around the key center.
"""
import io, re, sys

TOTAL = 15.5  # overall width in key units; right half is the mirror image of the left
STAGGER = [0.40, 0.40, 0.15, 0.00, 0.15, 0.30]  # column drop: outer pinky .. inner index

# Left thumb cluster: (x, y, clockwise degrees), outer -> inner
THUMB_TOP = [(3.55, 4.40, 10), (4.65, 4.62, 20), (5.75, 5.05, 30)]
THUMB_BOTTOM = [(4.30, 5.68, 20), (5.40, 6.10, 30)]

def mirror(key):
    x, y, r = key
    return (TOTAL - 1 - x, y, -r)

keys = []
for row in range(4):
    left = [(col, row + STAGGER[col], 0) for col in range(6)]
    keys += left + [mirror(k) for k in reversed(left)]
# thumbs row 1: left 48,49,50 then right 51 (innermost), 52
keys += THUMB_TOP + [mirror(THUMB_TOP[2]), mirror(THUMB_TOP[1])]
# thumbs row 2: left 53,54 then right 55 (innermost)
keys += THUMB_BOTTOM + [mirror(THUMB_BOTTOM[1])]
assert len(keys) == 56

def cell(v):
    v = int(round(v))
    return f"({v})" if v < 0 else str(v)

lines = []
for i, (x, y, r) in enumerate(keys):
    cx, cy = x * 100 + 50, y * 100 + 50
    vals = [100, 100, x * 100, y * 100, r * 100, cx if r else 0, cy if r else 0]
    body = " ".join(cell(v).rjust(w) for v, w in zip(vals, (3, 3, 5, 5, 7, 5, 5)))
    lead = "= " if i == 0 else ", "
    lines.append(f"            {lead}<&key_physical_attrs {body}>")
block = "        keys  //                     w   h     x     y     rot    rx    ry\n" + "\n".join(lines) + "\n            ;\n"

path = sys.argv[1]
text = io.open(path, encoding="utf-8", newline="").read()
nl = "\r\n" if "\r\n" in text else "\n"
pattern = re.compile(r"[ \t]*keys[ \t]*//[^\n]*\n.*?\n[ \t]*;[ \t]*\r?\n", re.S)
assert len(pattern.findall(text)) == 1, "expected exactly one keys block"
text = pattern.sub(lambda m: block.replace("\n", nl), text, count=1)
text = text.replace('display-name = "default_transform";', 'display-name = "Charybdis 4x6";')
io.open(path, "w", encoding="utf-8", newline="").write(text)
print("keys:", len(keys))
