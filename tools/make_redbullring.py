"""Writes data/tracks/redbullring.txt from the open Red Bull Ring outline.

    python3 tools/make_redbullring.py at-1969.geojson data/tracks/redbullring.txt

at-1969.geojson: github.com/bacinger/f1-circuits (MIT licence), circuits/at-1969.geojson.
Longitude / latitude become metres, turned 335 degrees so the map looks like the usual
circuit map (Turn 1 at the bottom, Turn 3 on the far left, Turn 4 at the top, Turns 9-10 on the right).
"""
import json, math, sys

g = json.load(open(sys.argv[1]))
coords = g['features'][0]['geometry']['coordinates']
lat0 = sum(c[1] for c in coords) / len(coords)
lon0 = sum(c[0] for c in coords) / len(coords)
raw = [((c[0] - lon0) * math.cos(math.radians(lat0)) * 111320, -(c[1] - lat0) * 110540) for c in coords]
if math.dist(raw[0], raw[-1]) < 1:
    raw = raw[:-1]                                # the last point repeats point 0
a = math.radians(335)
raw = [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in raw]
xs = [p[0] for p in raw]; ys = [p[1] for p in raw]
raw = [(x - min(xs), y - min(ys)) for x, y in raw]  # positive numbers, top left at 0 0

MAX_SEG = 150.0                                  # long straights get extra points so the spline stays straight
labels = {0: 'start / finish', 1: 'Overtake Mode detection', 3: 'Turn 1 (Niki Lauda)', 10: 'Turn 2 (kink)',
          16: 'Turn 3 (Remus)', 20: 'uphill to Turn 4', 27: 'Turn 4 (Schlossgold)', 34: 'Turn 5',
          40: 'Turn 6 (Rauch)', 50: 'Turn 7 (Wuerth)', 57: 'Turn 8', 65: 'Turn 9 (Jochen Rindt)',
          71: 'Turn 10 (Red Bull Mobile)', 77: 'pit entry', 79: 'pit straight'}
pts, newIndex, notes = [], {}, []
for i, p in enumerate(raw):
    newIndex[i] = len(pts); pts.append(p); notes.append(labels.get(i, ''))
    q = raw[(i + 1) % len(raw)]
    d = math.dist(p, q)
    k = math.ceil(d / MAX_SEG) if d > 180 else 1
    for j in range(1, k):
        t = j / k
        pts.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)); notes.append('')
N = lambda i: newIndex[i]
firstBox = N(79) + 1                              # an inserted point on the pit straight
notes[firstBox] = 'first pit box'

out = []
w = out.append
w("# Tiny F1 26 - circuit file: Red Bull Ring, Spielberg (simplified)")
w("#")
w("# '#' starts a comment. Use '_' for spaces in names.")
w("# Distances are in metres, speeds in km/h. Adding a circuit = adding a file like this one.")
w("#")
w("# Points come from the open circuit outline in github.com/bacinger/f1-circuits (MIT licence),")
w("# converted from longitude / latitude to metres and turned so the map looks like the usual")
w("# circuit map (Turn 1 at the bottom, Turn 3 on the far left, Turn 4 at the top). Long straights")
w("# got extra points so the curve through them stays straight. `scale` makes the lap 4.32 km long.")
w("# Short lap, three long uphill / downhill straights into slow corners: Turns 1, 3 and 4.")
w("")
w("name Red_Bull_Ring")
w("scale SCALE")
w("width 14")
w("straight_speed 325")
w("")
w("# Racing line control points in driving order (clockwise). Point 0 is the start/finish line.")
for i, (x, y) in enumerate(pts):
    w(f"point {x:8.1f} {y:8.1f}    # {i}" + (f"  {notes[i]}" if notes[i] else ''))
w("")
w("# corner <name> <first point> <last point> <speed> <braking marker: metres before the first point>")
corners = [('Turn_1', 3, 5, 115, 100), ('Turn_3', 16, 19, 75, 115), ('Turn_4', 27, 33, 95, 105),
           ('Turn_6', 40, 48, 150, 60), ('Turn_7', 50, 55, 175, 40), ('Turn_9', 65, 70, 200, 55),
           ('Turn_10', 71, 76, 185, 50)]
for name, a_, b, v, m in corners: w(f"corner {name:<18} {N(a_):3d} {N(b):3d}  {v:3d}  {m:3d}")
w("")
w("# fast <name> <first point> <last point> <speed>   (flat-out curves: no braking)")
fast = [('Turn_2', 9, 12, 265), ('Turn_5', 33, 37, 205), ('Turn_8', 56, 62, 230)]
for name, a_, b, v in fast: w(f"fast {name:<20} {N(a_):3d} {N(b):3d}  {v:3d}")
w("")
w("# straight_zone <first point> <last point>   (Straight Mode allowed)")
for a_, b in [(77, 2), (5, 9), (12, 16), (19, 27), (62, 65)]: w(f"straight_zone {N(a_)} {N(b)}")
w("")
w("# detection <point>   (Overtake Mode detection line: before Turn 1, for the long run up to Turn 3)")
w(f"detection {N(1)}")
w("")
w("# pit <entry point> <exit point> <side: 1 right, -1 left> <offset m> <speed limit> <first box point>")
w(f"pit {N(77)} {N(2)} 1 26 80 {firstBox}")
w("")
w("# grid <driver codes from pole position>")
w("# No grid line yet: the cars line up by team pace. Add the real 2026 Austrian GP grid here.")
txt = "\n".join(out) + "\n"
L = sum(math.dist(pts[i], pts[(i + 1) % len(pts)]) for i in range(len(pts)))
txt = txt.replace("SCALE", f"{4318 / L:.4f}                 # every point below is multiplied by this")
open(sys.argv[2], 'w').write(txt)
print(len(pts), 'points; polyline', round(L))
