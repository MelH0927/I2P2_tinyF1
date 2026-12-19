import json, math, sys
raw = json.load(open(sys.argv[1]))[:-1]          # the last point repeats point 0
# Rotate 90 degrees so north points left, like the usual Las Vegas circuit map (the Strip along the bottom).
raw = [(y, -x) for x, y in raw]
MAX_SEG = 150.0                                  # long straights get extra points so the spline stays straight
labels = {0:'start / finish', 3:'Turn 1', 12:'Turn 2', 17:'Turn 4', 20:'Koval Lane', 21:'Turn 5',
          25:'Turn 6', 34:'Turn 7 (Sphere)', 36:'Turn 8', 41:'Turn 9', 46:'Sands Avenue', 48:'Turn 10',
          52:'Turn 11', 57:'Turn 12', 60:'Las Vegas Strip', 82:'Turn 14', 85:'Turn 15', 87:'Turn 16',
          89:'Harmon Avenue', 93:'pit entry', 95:'Turn 17', 98:'pit straight'}
pts, newIndex, notes = [], {}, []
for i, p in enumerate(raw):
    newIndex[i] = len(pts); pts.append(p); notes.append(labels.get(i, ''))
    q = raw[(i + 1) % len(raw)]
    d = math.dist(p, q)
    k = math.ceil(d / MAX_SEG) if d > 180 else 1
    for j in range(1, k):
        t = j / k
        pts.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)); notes.append('')
newIndex[len(raw)] = 0
N = lambda i: newIndex[i]
# the inserted points on the pit straight (raw 98 -> 0)
firstBox = N(98) + 1
notes[firstBox] = 'first pit box'
out = []
w = out.append
w("# Tiny F1 26 - circuit file: Las Vegas Strip Circuit (simplified)")
w("#")
w("# '#' starts a comment. Use '_' for spaces in names.")
w("# Distances are in metres, speeds in km/h. Adding a circuit = adding a file like this one.")
w("#")
w("# Points come from the open circuit outline in github.com/bacinger/f1-circuits (MIT licence),")
w("# converted from longitude / latitude to metres and turned so north points left, as on the usual")
w("# circuit map (the Strip along the bottom, Koval Lane along the top). Long straights got extra points")
w("# so the curve through them stays straight. `scale` makes the lap 6.20 km long.")
w("")
w("name Las_Vegas")
w("scale SCALE")
w("width 14")
w("straight_speed 335      # low downforce: the fastest straights of the season")
w("theme night             # a night race: dark city ground and street lights")
w("")
w("# Racing line control points in driving order (anticlockwise). Point 0 is the start/finish line.")
for i, (x, y) in enumerate(pts):
    w(f"point {x:8.1f} {y:8.1f}    # {i}" + (f"  {notes[i]}" if notes[i] else ''))
w("")
w("# corner <name> <first point> <last point> <speed> <braking marker: metres before the first point>")
corners = [('Turn_1', 3, 8, 90, 100), ('Turns_2-4', 12, 20, 150, 40), ('Turn_5', 21, 23, 95, 110),
           ('Turn_6', 25, 27, 160, 45), ('Sphere_chicane', 33, 45, 115, 85), ('Turn_12', 57, 59, 105, 80),
           ('Turn_14', 82, 84, 85, 120)]
for name, a, b, v, m in corners: w(f"corner {name:<18} {N(a):3d} {N(b):3d}  {v:3d}  {m:3d}")
w("")
w("# fast <name> <first point> <last point> <speed>   (flat-out curves: no braking)")
fast = [('Turn_1_exit', 8, 11, 160), ('Sands_curve', 28, 33, 220), ('Turn_10', 47, 50, 250),
        ('Turn_11', 52, 54, 230), ('Turns_15-16', 85, 89, 170), ('Turn_17', 94, 98, 250)]
for name, a, b, v in fast: w(f"fast {name:<20} {N(a):3d} {N(b):3d}  {v:3d}")
w("")
w("# straight_zone <first point> <last point>   (Straight Mode allowed)")
for a, b in [(98, 2), (20, 21), (46, 47), (60, 81), (89, 94)]: w(f"straight_zone {N(a)} {N(b)}")
w("")
w("# detection <point>   (Overtake Mode detection line: before Turn 12, for the run down the Strip)")
w(f"detection {N(56)}")
w("")
w("# pit <entry point> <exit point> <side: 1 right, -1 left> <offset m> <speed limit> <first box point>")
w(f"pit {N(93)} {N(2)} -1 26 80 {firstBox}")
w("")
w("# grid <driver codes from pole position>")
w("# 2026 Las Vegas Grand Prix starting grid. Camara (absent from our roster) started 15th: OCO takes that slot.")
w("grid VER RUS NOR HAD LIN ANT LAW GAS COL LEC HAM HUL BOR ALB OCO PER PIA ALO BOT SAI STR BEA")
txt = "\n".join(out) + "\n"
L = sum(math.dist(pts[i], pts[(i+1) % len(pts)]) for i in range(len(pts)))
txt = txt.replace("SCALE", f"{6201/L:.4f}                 # every point below is multiplied by this")
open(sys.argv[2], 'w').write(txt)
print(len(pts), 'points; polyline', round(L))
