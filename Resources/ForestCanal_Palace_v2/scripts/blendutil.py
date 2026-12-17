"""Blender object/material creation from MeshBuilder data."""
import os
import bpy
import bmesh
import numpy as np
from meshlib import *

TEX = os.environ.get('TEXDIR', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'textures'))


def img(name, noncolor=False):
    path = os.path.join(TEX, name)
    im = bpy.data.images.get(name) or bpy.data.images.load(path)
    if noncolor:
        im.colorspace_settings.name = 'Non-Color'
    return im


def principled(name, tex=None, color=(0.8, 0.8, 0.8), rough=0.7, metal=0.0, alpha_clip=False, normal_tex=None,
               spec=0.5, nstrength=0.3, emission=None):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    out.location = (600, 0)
    bs = nt.nodes.new('ShaderNodeBsdfPrincipled')
    bs.location = (250, 0)
    nt.links.new(bs.outputs['BSDF'], out.inputs['Surface'])
    bs.inputs['Roughness'].default_value = rough
    bs.inputs['Metallic'].default_value = metal
    if 'Specular IOR Level' in bs.inputs:
        bs.inputs['Specular IOR Level'].default_value = spec
    bs.inputs['Base Color'].default_value = (*color, 1)
    if tex:
        t = nt.nodes.new('ShaderNodeTexImage')
        t.image = img(tex)
        t.location = (-350, 100)
        nt.links.new(t.outputs['Color'], bs.inputs['Base Color'])
        if alpha_clip:
            rnd = nt.nodes.new('ShaderNodeMath')
            rnd.operation = 'ROUND'
            rnd.location = (-50, -150)
            nt.links.new(t.outputs['Alpha'], rnd.inputs[0])
            nt.links.new(rnd.outputs[0], bs.inputs['Alpha'])
            try:
                m.surface_render_method = 'DITHERED'
            except Exception:
                pass
            try:
                m.blend_method = 'CLIP'
            except Exception:
                pass
            m.use_backface_culling = False
    if normal_tex:
        t2 = nt.nodes.new('ShaderNodeTexImage')
        t2.image = img(normal_tex, True)
        t2.location = (-350, -250)
        nm = nt.nodes.new('ShaderNodeNormalMap')
        nm.location = (-50, -300)
        nm.inputs['Strength'].default_value = nstrength
        nt.links.new(t2.outputs['Color'], nm.inputs['Color'])
        nt.links.new(nm.outputs['Normal'], bs.inputs['Normal'])
    if emission:
        bs.inputs['Emission Color'].default_value = (*emission[0], 1)
        bs.inputs['Emission Strength'].default_value = emission[1]
    return m


def make_materials():
    M = {}
    M['M_Stone'] = principled('M_Stone', 'T_Stone_Ashlar.png', rough=0.78)
    M['M_StoneRustic'] = principled('M_StoneRustic', 'T_Stone_Rustic.png', rough=0.85)
    M['M_Plaster'] = principled('M_Plaster', 'T_Plaster.png', rough=0.8)
    M['M_Copper'] = principled('M_Copper', 'T_Copper.png', rough=0.55, metal=0.15)
    M['M_Slate'] = principled('M_Slate', 'T_Slate.png', rough=0.6)
    M['M_Window'] = principled('M_Window', 'T_Window.png', rough=0.12, spec=0.9)
    M['M_Dark'] = principled('M_Dark', None, color=(0.012, 0.013, 0.014), rough=1.0, spec=0.1)
    M['M_Bark'] = principled('M_Bark', 'T_Bark.png', rough=0.9)
    M['M_Foliage'] = principled('M_Foliage', 'T_Foliage_Atlas.png', rough=0.6, alpha_clip=True, spec=0.35)
    M['M_LeafCore'] = principled('M_LeafCore', None, color=(0.018, 0.04, 0.012), rough=0.9, spec=0.2)
    M['M_Water'] = principled('M_Water', None, color=(0.012, 0.03, 0.03), rough=0.03, spec=0.8, normal_tex='T_Water_N.png', nstrength=0.25)
    M['M_Rock'] = principled('M_Rock', 'T_Rock.png', rough=0.9)
    M['M_Paving'] = principled('M_Paving', 'T_Paving.png', rough=0.85)
    return [M[n] for n in MATS]


def box_uvs(V, loop_v, poly_of_loop, pn, pmat):
    P = V[loop_v]
    N = pn[poly_of_loop]
    ax = np.argmax(np.abs(N), axis=1)
    sgn = np.sign(N[np.arange(len(N)), ax])
    sgn[sgn == 0] = 1
    u = np.where(ax == 0, P[:, 1] * sgn, np.where(ax == 1, -P[:, 0] * sgn, P[:, 0]))
    v = np.where(ax == 2, P[:, 1], P[:, 2])
    lut = np.array([UV_SCALE.get(i, 3.0) for i in range(len(MATS))])
    s = lut[pmat[poly_of_loop]]
    return np.stack([u / s, v / s], 1)


def make_object(mb, name, coll, mats, merge=True, smooth_split=False):
    V = mb.arrays()
    if len(mb.faces) == 0:
        return None
    me = bpy.data.meshes.new(name)
    me.from_pydata(V.tolist(), [], mb.faces)
    nf = len(me.polygons)
    assert nf == len(mb.faces)
    for m in mats:
        me.materials.append(m)
    me.polygons.foreach_set('material_index', np.array(mb.fmat, np.int32))
    me.polygons.foreach_set('use_smooth', np.array(mb.fsmooth, bool))
    nl = len(me.loops)
    loop_v = np.empty(nl, np.int32)
    me.loops.foreach_get('vertex_index', loop_v)
    ls = np.empty(nf, np.int32)
    me.polygons.foreach_get('loop_start', ls)
    lt = np.empty(nf, np.int32)
    me.polygons.foreach_get('loop_total', lt)
    pn = np.empty(nf * 3, np.float32)
    me.polygons.foreach_get('normal', pn)
    pn = pn.reshape(-1, 3)
    poly_of_loop = np.repeat(np.arange(nf), lt)
    pmat = np.array(mb.fmat, np.int32)
    uv = box_uvs(V, loop_v, poly_of_loop, pn, pmat)
    for fi, fu in enumerate(mb.fuv):
        if fu is not None:
            s = ls[fi]
            uv[s:s + len(fu)] = fu
    ul = me.uv_layers.new(name='UVMap')
    ul.data.foreach_set('uv', uv.astype(np.float32).ravel())
    if mb.cn is not None:
        CN = np.concatenate(mb.cn)
        me.normals_split_custom_set_from_vertices(CN.tolist())
    me.validate(clean_customdata=False)
    if merge and mb.cn is None:
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.003)
        bm.to_mesh(me)
        bm.free()
    me.update()
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def split_by_smooth(mb):
    """Return two builders: flat faces and smooth faces (for different decimation)."""
    V = mb.arrays()
    out = []
    for want in (False, True):
        nb = MB(mb.name + ('_Round' if want else ''))
        idx = [i for i, s in enumerate(mb.fsmooth) if s == want]
        used = sorted(set(v for i in idx for v in mb.faces[i]))
        remap = {v: k for k, v in enumerate(used)}
        if used:
            nb.vchunks = [V[used]]
            nb.nv = len(used)
        for i in idx:
            nb.faces.append([remap[v] for v in mb.faces[i]])
            nb.fmat.append(mb.fmat[i])
            nb.fuv.append(mb.fuv[i])
            nb.fsmooth.append(mb.fsmooth[i])
        out.append(nb)
    return out


def get_coll(name, parent=None):
    c = bpy.data.collections.get(name)
    if not c:
        c = bpy.data.collections.new(name)
        (parent or bpy.context.scene.collection).children.link(c)
    return c
