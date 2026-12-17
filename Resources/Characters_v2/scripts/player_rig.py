"""Player: subdivide parts, build a new armature (body + cloth chains) and skin everything."""
import bpy, sys, math, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from riglib import *

src, dst = sys.argv[-2], sys.argv[-1]
bpy.ops.wm.open_mainfile(filepath=src)
NAMES = {'球.023': 'Player_Cloak', '球.006': 'Player_Hood', '球.010': 'Player_Flower', '球.024': 'Player_Crown',
         '球.003': 'Player_Eye.L', '球.005': 'Player_Eye.R', '球.007': 'Player_Brooch', '球.025': 'Player_Ribbon',
         '球.021': 'Player_Leaf'}
for k, v in NAMES.items():
    bpy.data.objects[k].name = v
    bpy.data.objects[v].data.name = v
O = bpy.data.objects
cloak = np.array([v.co for v in O['Player_Cloak'].data.vertices])

# ------------------------------------------------------------------ bone layout (metres, feet at z=0, facing -Y)
B = []
B += [('root', (0, 0, 0), (0, 0.12, 0), None, False, False, 0)]
B += [('hips', (0, -0.02, 0.40), (0, -0.02, 0.50), 'root', False, True, 0),
      ('spine', (0, -0.02, 0.50), (0, -0.02, 0.58), 'hips', True, True, 0),
      ('chest', (0, -0.02, 0.58), (0, -0.02, 0.67), 'spine', True, True, 0),
      ('collar', (0, -0.02, 0.62), (0, -0.17, 0.62), 'chest', False, True, 0),
      ('neck', (0, -0.02, 0.67), (0, -0.02, 0.73), 'chest', True, True, 0),
      ('head', (0, -0.02, 0.73), (0, -0.02, 0.98), 'neck', True, True, 0),
      ('hood_top', (0, 0.0, 0.98), (0, 0.03, 1.10), 'head', False, True, 0),
      ('crown', (-0.12, 0.04, 1.00), (-0.12, 0.04, 1.26), 'head', False, True, 0),
      ('flower', (0.19, 0.0, 0.93), (0.21, -0.16, 0.98), 'head', False, True, 0)]
B += chain('hood_back', [(0, 0.05, 0.95), (0, 0.17, 0.90), (0, 0.235, 0.82)], 'head')
B += chain('hood_side.L', [(0.12, -0.05, 0.86), (0.23, -0.06, 0.80), (0.29, -0.05, 0.72)], 'head')
B += chain('hood_side.R', [(-0.12, -0.05, 0.86), (-0.23, -0.06, 0.80), (-0.29, -0.05, 0.72)], 'head')
B += chain('vine', [(0.21, 0.04, 1.00), (0.23, 0.09, 1.07), (0.25, 0.13, 1.14), (0.255, 0.135, 1.20), (0.25, 0.13, 1.235)], 'flower')
B += chain('ribbon', [(0.16, 0.0, 0.54), (0.30, 0.03, 0.535), (0.42, 0.06, 0.525), (0.53, 0.07, 0.52)], 'spine')
for s, sx in (('L', 1), ('R', -1)):
    B += [('thigh.' + s, (sx * 0.06, -0.04, 0.40), (sx * 0.06, -0.04, 0.22), 'hips', False, True, 0),
          ('shin.' + s, (sx * 0.06, -0.04, 0.22), (sx * 0.06, -0.04, 0.04), 'thigh.' + s, True, True, 0),
          ('foot.' + s, (sx * 0.06, -0.04, 0.04), (sx * 0.06, -0.10, 0.0), 'shin.' + s, True, True, 0)]
SECT = {0: 'L', 1: 'BL', 2: 'B', 3: 'BR', 4: 'R', 5: 'FR', 6: 'F', 7: 'FL'}
r = np.hypot(cloak[:, 0], cloak[:, 1])
ang = np.arctan2(cloak[:, 1], cloak[:, 0])
SKIRT = []
for k, nm in SECT.items():
    a = 2 * math.pi * k / 8
    d = np.abs((ang - a + np.pi) % (2 * np.pi) - np.pi)
    m = (d < 0.3) & (r > 0.12) & (cloak[:, 2] < 0.5)
    ca, sa = math.cos(a), math.sin(a)
    p0 = (0.15 * ca, 0.15 * sa - 0.02, 0.56)
    p1 = (0.27 * ca, 0.27 * sa - 0.02, 0.45)
    sel = cloak[m]
    p2 = sel[np.argmax(np.hypot(sel[:, 0], sel[:, 1]))]
    p3 = sel[np.argmin(sel[:, 2])]
    if p3[2] > p2[2] - 0.04:
        p3 = p2 + np.array([0.03 * ca, 0.03 * sa, -0.09])
    pts = [p0, p1, tuple(p2), tuple(p3)]
    B += chain('skirt_' + nm, pts, 'hips')
    SKIRT += ['skirt_%s_%02d' % (nm, i) for i in (1, 2, 3)]
arm = build_armature('Player_Armature', B)

# ------------------------------------------------------------------ geometry precision
LEVEL = {'Player_Cloak': 2, 'Player_Hood': 2, 'Player_Flower': 1, 'Player_Crown': 2, 'Player_Eye.L': 2, 'Player_Eye.R': 2,
         'Player_Brooch': 2, 'Player_Ribbon': 2, 'Player_Leaf': 2}
for n, lv in LEVEL.items():
    crease_and_subdivide(O[n], lv, sharp_deg=60 if n in ('Player_Crown', 'Player_Brooch') else 72)

# ------------------------------------------------------------------ skin
HOOD = ['head', 'neck', 'hood_top', 'hood_back_01', 'hood_back_02', 'hood_side.L_01', 'hood_side.L_02', 'hood_side.R_01', 'hood_side.R_02']
LEGS = [b + '.' + s for s in 'LR' for b in ('thigh', 'shin', 'foot')]
skin(O['Player_Cloak'], arm, ['hips', 'spine', 'chest', 'collar', 'neck'] + SKIRT + LEGS, power=3.0, top=4, smooth_iter=5)
skin(O['Player_Hood'], arm, HOOD + ['chest', 'collar'], power=3.0, top=4)
skin(O['Player_Flower'], arm, ['flower'] + ['vine_%02d' % i for i in range(1, 5)], power=5.0, top=2, smooth_iter=3, heat=False)
skin(O['Player_Ribbon'], arm, ['spine', 'hips', 'chest'] + ['ribbon_%02d' % i for i in range(1, 4)], power=4.0, top=3, heat=False)
skin(O['Player_Leaf'], arm, ['skirt_BL_02', 'skirt_BL_03', 'skirt_L_03'], power=3.0, top=2, heat=False)
for n, b in (('Player_Crown', 'crown'), ('Player_Eye.L', 'head'), ('Player_Eye.R', 'head'), ('Player_Brooch', 'collar')):
    skin(O[n], arm, [b], rigid=b)
bpy.ops.wm.save_as_mainfile(filepath=dst)
tot = 0
for o in bpy.data.objects:
    if o.type == 'MESH':
        tot += len(o.data.polygons)
        print(o.name, len(o.data.vertices), 'verts', len(o.data.polygons), 'faces', 'groups', len(o.vertex_groups))
print('bones', len(arm.data.bones), 'faces total', tot)
