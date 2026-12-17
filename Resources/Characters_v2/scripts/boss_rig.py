"""Boss: new armature (body, ears, pendant, fingers, toes, tail, button eyes), skin on the low-poly mesh,
then subdivide (weights are interpolated) and add stylised fur tufts."""
import bpy, sys, math, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from riglib import *
from mathutils import Vector, Matrix
from mathutils.kdtree import KDTree

src, dst = sys.argv[-2], sys.argv[-1]
bpy.ops.wm.open_mainfile(filepath=src)
NAMES = {'球.015': 'Boss_Body', '球.016': 'Boss_SeamHead', '球.017': 'Boss_Button.L', '球.022': 'Boss_Button.R',
         '球.018': 'Boss_SeamDiagonal', '球.019': 'Boss_SeamLower', '球.020': 'Boss_MouthStitch', '球.021': 'Boss_Collar',
         '球.023': 'Boss_CollarInner', '球.024': 'Boss_SeamChest'}
for k, v in NAMES.items():
    bpy.data.objects[k].name = v
    bpy.data.objects[v].data.name = v
O = bpy.data.objects

B = [('root', (0, 0, 0), (0, 1.5, 0), None, False, False, 0),
     ('hips', (0, 0, 2.05), (0, 0.05, 3.0), 'root', False, True, 0),
     ('spine', (0, 0.05, 3.0), (0, -0.05, 3.7), 'hips', True, True, 0),
     ('chest', (0, -0.05, 3.7), (0, -0.11, 4.27), 'spine', True, True, 0),
     ('neck', (0, -0.11, 4.27), (0, -0.22, 4.66), 'chest', True, True, 0),
     ('head', (0, -0.22, 4.66), (0, -0.27, 6.6), 'neck', True, True, 0)]
for s, sx in (('L', 1), ('R', -1)):
    B += [('button_eye.' + s, (sx * 0.67, -1.3, 5.7), (sx * 0.67, -1.65, 5.7), 'head', False, True, 0),
          ('clavicle.' + s, (sx * 0.25, -0.11, 4.2), (sx * 1.05, -0.08, 4.09), 'chest', False, True, 0),
          ('upper_arm.' + s, (sx * 1.05, -0.08, 4.09), (sx * 2.1, -0.07, 3.28), 'clavicle.' + s, True, True, 0),
          ('forearm.' + s, (sx * 2.1, -0.07, 3.28), (sx * 2.83, -0.06, 1.93), 'upper_arm.' + s, True, True, 0),
          ('hand.' + s, (sx * 2.83, -0.06, 1.93), (sx * 3.08, -0.2, 1.0), 'forearm.' + s, True, True, 0),
          ('fingers.' + s, (sx * 3.08, -0.2, 1.0), (sx * 3.12, -0.72, 0.45), 'hand.' + s, True, True, 0),
          ('thumb.' + s, (sx * 2.85, -0.35, 1.25), (sx * 2.65, -0.75, 0.8), 'hand.' + s, False, True, 0),
          ('thigh.' + s, (sx * 0.6, 0, 2.1), (sx * 1.1, -0.1, 1.5), 'hips', False, True, 0),
          ('shin.' + s, (sx * 1.1, -0.1, 1.5), (sx * 1.35, -0.25, 0.45), 'thigh.' + s, True, True, 0),
          ('foot.' + s, (sx * 1.35, -0.25, 0.45), (sx * 1.4, -0.9, 0.2), 'shin.' + s, True, True, 0),
          ('toes.' + s, (sx * 1.4, -0.9, 0.2), (sx * 1.4, -1.45, 0.15), 'foot.' + s, True, True, 0)]
B += chain('ear.L', [(0.5, -0.85, 6.6), (0.64, -1.2, 8.05), (0.01, -1.08, 9.43), (-0.61, -0.5, 10.25), (-1.4, 0.02, 10.58)], 'head')
B += chain('ear.R', [(-0.78, -0.86, 6.35), (-1.5, -0.46, 7.72), (-1.6, 0.22, 8.34), (-1.48, 1.22, 8.84), (-0.93, 1.94, 9.06)], 'head')
B += chain('pendant', [(-0.93, 1.94, 9.06), (-0.93, 2.02, 8.18), (-0.93, 2.07, 7.57), (-0.93, 2.13, 6.82)], 'ear.R_04')
B += chain('tail', [(0, 0.9, 1.8), (0, 1.6, 1.2), (0, 2.3, 1.5), (0, 2.3, 2.4), (0, 1.8, 2.8)], 'hips')
arm = build_armature('Boss_Armature', B)
DEF = [b[0] for b in B if b[5]]
BODY = [b for b in DEF if not b.startswith('button_eye')]

skin(O['Boss_Body'], arm, BODY, power=3.0, top=4, smooth_iter=4, falloff=0.15)
TORSO = ['hips', 'spine', 'chest', 'neck', 'thigh.L', 'thigh.R', 'clavicle.L', 'clavicle.R']
for n in ('Boss_SeamDiagonal', 'Boss_SeamLower', 'Boss_SeamChest'):
    skin(O[n], arm, TORSO, power=3.0, top=3, heat=False, falloff=0.15)
for n in ('Boss_SeamHead', 'Boss_MouthStitch'):
    skin(O[n], arm, ['head', 'neck'], power=3.0, top=2, heat=False, falloff=0.15)
for n in ('Boss_Collar', 'Boss_CollarInner'):
    skin(O[n], arm, ['neck', 'chest', 'head'], power=3.0, top=3, heat=False, falloff=0.15)
skin(O['Boss_Button.L'], arm, ['button_eye.L'], rigid='button_eye.L')
skin(O['Boss_Button.R'], arm, ['button_eye.R'], rigid='button_eye.R')

for n in NAMES.values():
    lv = 2 if n in ('Boss_Body', 'Boss_Button.L', 'Boss_Button.R', 'Boss_Collar', 'Boss_CollarInner') else 1
    crease_and_subdivide(O[n], lv, sharp_deg=62)

# ------------------------------------------------------------------ fur tufts (stylised spikes along the silhouette)
body = O['Boss_Body']
me = body.data
lab = bpy.data.images.load(os.path.abspath('tex/boss_label.png'))
L = np.array(lab.pixels[:]).reshape(lab.size[1], lab.size[0], 4)[..., 0]
uvl = me.uv_layers['UVマップ'].data
nf = len(me.polygons)
rng = np.random.default_rng(5)
cent = np.empty(nf * 3); me.polygons.foreach_get('center', cent); cent = cent.reshape(-1, 3)
nrm = np.empty(nf * 3); me.polygons.foreach_get('normal', nrm); nrm = nrm.reshape(-1, 3)
area = np.empty(nf); me.polygons.foreach_get('area', area)
ls = np.empty(nf, np.int32); me.polygons.foreach_get('loop_start', ls)
uv0 = np.array([uvl[i].uv[:] for i in ls])
lab_at = L[np.clip((uv0[:, 1] * L.shape[0]).astype(int), 0, L.shape[0] - 1), np.clip((uv0[:, 0] * L.shape[1]).astype(int), 0, L.shape[1] - 1)]
x, y, z = cent[:, 0], cent[:, 1], cent[:, 2]
ax = np.abs(x)
region = (((ax > 1.5) & (z > 2.5) & (z < 4.3)) | ((ax > 2.2) & (z > 1.3) & (z < 2.7)) | ((z > 6.2) & (y > -0.6) & (z < 7.6) & (ax < 1.6))
          | ((z > 0.5) & (z < 2.0) & (ax > 1.5) & (ax < 2.4)) | ((y > 0.5) & (z > 2.4) & (z < 4.6)) | ((z > 4.9) & (z < 5.8) & (ax > 1.05)))
fur = np.abs(lab_at - 1 / 16) < 0.02
ok = region & fur & (nrm[:, 2] > -0.4)
cand = np.nonzero(ok)[0]
p = area[cand] / area[cand].sum()
pick = rng.choice(cand, size=min(320, len(cand)), replace=False, p=p)
T = MB = None
verts, faces, uvs = [], [], []
for fi in pick:
    c = Vector(cent[fi]); n = Vector(nrm[fi])
    tang = n.cross(Vector((0, 0, 1)))
    if tang.length < 1e-3:
        tang = Vector((1, 0, 0))
    tang.normalize()
    for k in range(3):
        base = c + tang * rng.uniform(-0.12, 0.12) + n.cross(tang) * rng.uniform(-0.12, 0.12) - n * 0.04
        d = (n * 0.75 + Vector((0, 0, -0.55)) + Vector(rng.normal(0, 0.18, 3))).normalized()
        Lg = rng.uniform(0.26, 0.52)
        bend = Vector((0, 0, -0.25 * Lg))
        rings = []
        for j, t in enumerate((0.0, 0.35, 0.7, 1.0)):
            ctr = base + d * Lg * t + bend * t * t
            rad = 0.085 * (1 - t) + 0.0
            ax_ = d.cross(Vector((0, 0, 1)))
            if ax_.length < 1e-3:
                ax_ = Vector((1, 0, 0))
            ax_.normalize(); bx = d.cross(ax_).normalized()
            if t == 1.0:
                rings.append([len(verts)]); verts.append(ctr); continue
            ring = []
            for q in range(5):
                a = 2 * math.pi * q / 5
                ring.append(len(verts)); verts.append(ctr + (ax_ * math.cos(a) + bx * math.sin(a)) * rad)
            rings.append(ring)
        for j in range(len(rings) - 1):
            A, Bb = rings[j], rings[j + 1]
            for q in range(5):
                if len(Bb) == 1:
                    faces.append((A[q], A[(q + 1) % 5], Bb[0]))
                else:
                    faces.append((A[q], A[(q + 1) % 5], Bb[(q + 1) % 5], Bb[q]))
        uvs.append((len(faces), tuple(uv0[fi])))
tm = bpy.data.meshes.new('Boss_FurTufts')
tm.from_pydata([tuple(v) for v in verts], [], faces)
uvl2 = tm.uv_layers.new(name='UVマップ')
fstart = 0
uvarr = np.zeros((len(tm.loops), 2))
prev = 0
for (fend, uvv) in uvs:
    for f in tm.polygons[prev:fend]:
        for li in f.loop_indices:
            uvarr[li] = uvv
    prev = fend
uvl2.data.foreach_set('uv', uvarr.ravel())
for f in tm.polygons:
    f.use_smooth = True
tob = bpy.data.objects.new('Boss_FurTufts', tm)
bpy.context.scene.collection.objects.link(tob)
# weights: copy from the nearest body vertex
BV = np.array([v.co for v in me.vertices])
kd = KDTree(len(BV))
for i, v in enumerate(BV):
    kd.insert(v, i)
kd.balance()
gidx = {g.index: g.name for g in body.vertex_groups}
for g in body.vertex_groups:
    tob.vertex_groups.new(name=g.name)
for i, v in enumerate(tm.vertices):
    _, bi, _ = kd.find(v.co)
    for ge in me.vertices[bi].groups:
        tob.vertex_groups[gidx[ge.group]].add([i], ge.weight, 'REPLACE')
mm = tob.modifiers.new('Armature', 'ARMATURE'); mm.object = arm
tob.parent = arm
bpy.data.images.remove(lab)
bpy.ops.wm.save_as_mainfile(filepath=dst)
tot = 0
for o in bpy.data.objects:
    if o.type == 'MESH':
        tot += len(o.data.polygons)
        print(o.name, len(o.data.vertices), 'verts', len(o.data.polygons), 'faces')
print('bones', len(arm.data.bones), 'faces total', tot)
