"""Delete every face that can not be seen from the canal (player stage), then add Decimate modifiers.
Usage: python3 optimize.py in.blend out.blend"""
import sys, time, math
import bpy, bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

src, dst = sys.argv[1], sys.argv[2]
bpy.ops.wm.open_mainfile(filepath=src)
t0 = time.time()

# ------------------------------------------------------------------ viewpoints on the canal surface
VPS = []
for z in (1.7, 4.5, 8.0):            # character eye height, 3rd-person camera, raised camera / jump
    for y in np.arange(-25.5, 20.6, 3.5):
        for x in (-4.6, 0.0, 4.6):
            VPS.append((x, y, z))
VPS = np.array(VPS)
print('viewpoints', len(VPS))

OCC_PREFIX = ('ARCH', 'ROCKS', 'TREE_Bark', 'WATER')
TARGET_PREFIX = ('ARCH', 'ROCKS', 'TREE_Bark', 'FOL_LeafCore')
CARD_PREFIX = ('FOL_Canopy', 'FOL_Hanging', 'FOL_Bushes')


def mesh_arrays(ob):
    me = ob.data
    V = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get('co', V)
    V = V.reshape(-1, 3)
    M = np.array(ob.matrix_world)
    V = V @ M[:3, :3].T + M[:3, 3]
    return V


occ_v = []
occ_f = []
base = 0
for ob in bpy.data.objects:
    if ob.type == 'MESH' and ob.name.startswith(OCC_PREFIX):
        V = mesh_arrays(ob)
        occ_v.append(V)
        for p in ob.data.polygons:
            occ_f.append([base + i for i in p.vertices])
        base += len(V)
OV = np.concatenate(occ_v)
bvh = BVHTree.FromPolygons(OV.tolist(), occ_f, all_triangles=False, epsilon=0.0)
print('occluder bvh: %d faces  %.1fs' % (len(occ_f), time.time() - t0))

ray_count = 0


def visible_points(pts, nrm, double_sided):
    """pts: (k,3) sample points of one face. Return True if any is visible from any viewpoint."""
    global ray_count
    c = pts[0]
    d = VPS - c
    dist = np.linalg.norm(d, axis=1)
    if not double_sided:
        front = (d @ nrm) > 0.02 * dist
        cand = np.nonzero(front)[0]
    else:
        cand = np.arange(len(VPS))
    if len(cand) == 0:
        return False
    cand = cand[np.argsort(dist[cand])]
    for vi in cand:
        vp = VPS[vi]
        vpv = Vector(vp)
        for p in pts:
            dv = p - vp
            L = float(np.linalg.norm(dv))
            if L < 1e-4:
                return True
            ray_count += 1
            hit = bvh.ray_cast(vpv, Vector(dv / L), L - 0.04)
            if hit[0] is None:
                return True
    return False


stats = []
for ob in list(bpy.data.objects):
    if ob.type != 'MESH':
        continue
    is_card = ob.name.startswith(CARD_PREFIX)
    if not (is_card or ob.name.startswith(TARGET_PREFIX)):
        continue
    t = time.time()
    me = ob.data
    V = mesh_arrays(ob)
    nf = len(me.polygons)
    keep = np.zeros(nf, bool)
    pn = np.empty(nf * 3, np.float32)
    me.polygons.foreach_get('normal', pn)
    pn = pn.reshape(-1, 3)
    for i, p in enumerate(me.polygons):
        idx = list(p.vertices)
        P = V[idx]
        c = P.mean(0)
        n = pn[i]
        off = 0.0 if is_card else 0.03
        pts = [c + n * off] + [c + (q - c) * 0.88 + n * off for q in P]
        # large faces: add a grid of interior sample points (fan triangles, ~1.2 m spacing)
        if not is_card and p.area > 1.5:
            k = len(P)
            for j in range(1, k - 1):
                A, B, Cc = P[0], P[j], P[j + 1]
                m = int(min(14, max(2, max(np.linalg.norm(B - A), np.linalg.norm(Cc - A), np.linalg.norm(Cc - B)) / 1.2)))
                for a_ in range(m + 1):
                    for b_ in range(m + 1 - a_):
                        w1, w2 = a_ / m, b_ / m
                        q = A + (B - A) * w1 + (Cc - A) * w2
                        pts.append(c + (q - c) * 0.97 + n * off)
        keep[i] = visible_points(np.array(pts), n, is_card)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    dele = [bm.faces[i] for i in range(nf) if not keep[i]]
    v_before = len(bm.verts)
    bmesh.ops.delete(bm, geom=dele, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    v_after = len(bm.verts)
    bm.to_mesh(me)
    bm.free()
    me.update()
    stats.append((ob.name, nf, int(keep.sum()), v_before, v_after))
    print('%-22s faces %7d -> %7d   verts %7d -> %7d   %.1fs' % (ob.name, nf, keep.sum(), v_before, v_after, time.time() - t))

print('rays cast', ray_count, ' cull time %.1fs' % (time.time() - t0))

# ------------------------------------------------------------------ decimate modifiers
DEC = {
    '_Round': ('COLLAPSE', 0.5),
    'ROCKS': ('COLLAPSE', 0.35),
    'TREE_Bark': ('COLLAPSE', 0.45),
    'FOL_LeafCore': ('COLLAPSE', 0.5),
}
for ob in bpy.data.objects:
    if ob.type != 'MESH' or len(ob.data.polygons) == 0:
        continue
    mode = None
    for k, v in DEC.items():
        if k in ob.name:
            mode = v
    if ob.name.startswith('ARCH') and '_Round' not in ob.name:
        mode = ('DISSOLVE', 2.0)
    if mode is None:
        continue
    m = ob.modifiers.new('Decimate', 'DECIMATE')
    if mode[0] == 'COLLAPSE':
        m.decimate_type = 'COLLAPSE'
        m.ratio = mode[1]
        m.use_collapse_triangulate = False
    else:
        m.decimate_type = 'DISSOLVE'
        m.angle_limit = math.radians(mode[1])
        m.delimit = {'MATERIAL', 'UV'}

# empty objects (fully hidden) are removed
for ob in list(bpy.data.objects):
    if ob.type == 'MESH' and len(ob.data.polygons) == 0:
        bpy.data.objects.remove(ob)

dg = bpy.context.evaluated_depsgraph_get()
tot0 = tot1 = 0
print('\n%-22s %9s %9s' % ('object', 'verts', 'after dec'))
for ob in bpy.data.objects:
    if ob.type != 'MESH':
        continue
    ev = ob.evaluated_get(dg)
    me = ev.to_mesh()
    n1 = len(me.vertices)
    t1 = sum(len(p.vertices) - 2 for p in me.polygons)
    ev.to_mesh_clear()
    n0 = len(ob.data.vertices)
    tot0 += n0
    tot1 += n1
    print('%-22s %9d %9d  (%d tris)' % (ob.name, n0, n1, t1))
print('TOTAL verts after culling %d, after decimate %d' % (tot0, tot1))
bpy.ops.wm.save_as_mainfile(filepath=dst)
print('saved', dst, ' total %.1fs' % (time.time() - t0))
