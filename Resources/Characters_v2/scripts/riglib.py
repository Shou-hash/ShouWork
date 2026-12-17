"""Shared helpers: subdivision with creases, armature building, skin weights, test poses."""
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix


def select_only(objs, active=None):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active or objs[0]


def crease_and_subdivide(ob, levels, sharp_deg=70.0, soft_deg=45.0, smooth_deg=38.0):
    """Crease sharp edges (keeps points / tips), Catmull-Clark subdivide, then smooth shade by angle."""
    me = ob.data
    if levels > 0:
        bm = bmesh.new()
        bm.from_mesh(me)
        cl = bm.edges.layers.float.get('crease_edge') or bm.edges.layers.float.new('crease_edge')
        for e in bm.edges:
            if len(e.link_faces) == 2:
                a = math.degrees(e.calc_face_angle(0.0))
                e[cl] = 0.95 if a > sharp_deg else (0.5 if a > soft_deg else 0.0)
            else:
                e[cl] = 1.0
        bm.to_mesh(me)
        bm.free()
        m = ob.modifiers.new('Subdiv', 'SUBSURF')
        m.levels = levels
        m.render_levels = levels
        m.uv_smooth = 'PRESERVE_BOUNDARIES'
        m.boundary_smooth = 'PRESERVE_CORNERS'
        select_only([ob])
        bpy.ops.object.modifier_move_to_index(modifier=m.name, index=0)
        bpy.ops.object.modifier_apply(modifier=m.name)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = math.degrees(e.calc_face_angle(0.0)) < smooth_deg
    bm.to_mesh(ob.data)
    bm.free()
    if 'crease_edge' in ob.data.attributes:
        ob.data.attributes.remove(ob.data.attributes['crease_edge'])


def build_armature(name, bones, coll=None):
    """bones: list of (name, head, tail, parent, connect, deform, roll)."""
    arm = bpy.data.armatures.new(name)
    arm.display_type = 'OCTAHEDRAL'
    ob = bpy.data.objects.new(name, arm)
    (coll or bpy.context.scene.collection).objects.link(ob)
    ob.show_in_front = True
    select_only([ob])
    bpy.ops.object.mode_set(mode='EDIT')
    eb = arm.edit_bones
    for (n, h, t, p, c, d, roll) in bones:
        b = eb.new(n)
        b.head = Vector(h)
        b.tail = Vector(t)
        b.roll = roll
        b.use_deform = d
        if p:
            b.parent = eb[p]
            b.use_connect = c
    bpy.ops.object.mode_set(mode='OBJECT')
    return ob


def chain(prefix, pts, parent, connect_first=False, deform=True):
    out = []
    for i in range(len(pts) - 1):
        n = '%s_%02d' % (prefix, i + 1)
        out.append((n, pts[i], pts[i + 1], parent if i == 0 else '%s_%02d' % (prefix, i), (i > 0) or connect_first, deform, 0.0))
    return out


def seg_dist(P, a, b):
    a = np.asarray(a); b = np.asarray(b)
    ab = b - a
    t = np.clip(((P - a) @ ab) / max(1e-9, ab @ ab), 0, 1)
    return np.linalg.norm(P - (a + t[:, None] * ab), axis=1)


def mesh_neighbors(me):
    E = np.empty(len(me.edges) * 2, np.int32)
    me.edges.foreach_get('vertices', E)
    return E.reshape(-1, 2)


def skin(ob, arm, allowed, power=4.0, top=3, smooth_iter=6, rigid=None, falloff=0.02, heat=True):
    """Weights: Blender heat weighting (when it works) restricted to `allowed` bones, filled/blended with
    inverse-distance-to-bone weights, then smoothed along mesh edges and limited to `top` influences."""
    me = ob.data
    P = np.array([ob.matrix_world @ v.co for v in me.vertices])
    n = len(P)
    bones = [arm.data.bones[b] for b in allowed]
    if rigid:
        W = np.zeros((n, 1)); W[:, 0] = 1.0
        names = [rigid]
    else:
        D = np.stack([seg_dist(P, arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local) for b in bones], 1)
        Wd = 1.0 / (D + falloff) ** power
        Wd /= Wd.sum(1, keepdims=True)
        Wh = np.zeros_like(Wd)
        if heat:
            ob.vertex_groups.clear()
            select_only([ob, arm], arm)
            try:
                bpy.ops.object.parent_set(type='ARMATURE_AUTO')
                for j, b in enumerate(allowed):
                    g = ob.vertex_groups.get(b)
                    if g is None:
                        continue
                    for i in range(n):
                        try:
                            Wh[i, j] = g.weight(i)
                        except RuntimeError:
                            pass
            except Exception as e:
                print('heat failed', ob.name, e)
            ob.parent = None
            ob.matrix_world = Matrix.Identity(4)
            for m in list(ob.modifiers):
                ob.modifiers.remove(m)
        hs = Wh.sum(1, keepdims=True)
        good = (hs[:, 0] > 0.2)
        Wh = np.where(hs > 0, Wh / np.maximum(hs, 1e-9), 0)
        W = np.where(good[:, None], 0.7 * Wh + 0.3 * Wd, Wd)
        E = mesh_neighbors(me)
        for _ in range(smooth_iter):
            acc = np.zeros_like(W); cnt = np.zeros(n)
            np.add.at(acc, E[:, 0], W[E[:, 1]]); np.add.at(acc, E[:, 1], W[E[:, 0]])
            np.add.at(cnt, E[:, 0], 1); np.add.at(cnt, E[:, 1], 1)
            W = 0.5 * W + 0.5 * acc / np.maximum(cnt, 1)[:, None]
        if top < W.shape[1]:
            idx = np.argsort(-W, 1)[:, top:]
            np.put_along_axis(W, idx, 0, 1)
        W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
        names = allowed
    ob.vertex_groups.clear()
    for j, b in enumerate(names):
        g = ob.vertex_groups.new(name=b)
        col = W[:, j]
        nz = np.nonzero(col > 0.002)[0]
        for i in nz:
            g.add([int(i)], float(col[i]), 'REPLACE')
    m = ob.modifiers.new('Armature', 'ARMATURE')
    m.object = arm
    ob.parent = arm


def look_at_cam(name, loc, target, lens=50, ortho=None):
    cd = bpy.data.cameras.new(name)
    cd.lens = lens
    if ortho:
        cd.type = 'ORTHO'
        cd.ortho_scale = ortho
    co = bpy.data.objects.new(name, cd)
    bpy.context.scene.collection.objects.link(co)
    co.location = loc
    co.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    return co
