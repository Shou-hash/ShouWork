"""Measure how much of each reference view is covered by vegetation (alpha respected).
Usage: python3 coverage.py file.blend cam1,cam2"""
import sys, bpy, os
import numpy as np

blend, cams = sys.argv[1], sys.argv[2].split(',')
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.samples = 4
sc.cycles.use_denoising = False
sc.cycles.max_bounces = 0
sc.cycles.transparent_max_bounces = 16
sc.render.resolution_x = 480
sc.render.resolution_y = 200
sc.view_settings.view_transform = 'Standard'
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.0
for o in bpy.data.objects:
    if o.type == 'LIGHT':
        o.hide_render = True


def emit_mat(name, val, rgb=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    em = nt.nodes.new('ShaderNodeEmission')
    em.inputs['Color'].default_value = (*(rgb if rgb else (val, val, val)), 1)
    if name == 'COV_Leaf':
        tex = nt.nodes.new('ShaderNodeTexImage')
        tex.image = bpy.data.images['T_Foliage_Atlas.png']
        tr = nt.nodes.new('ShaderNodeBsdfTransparent')
        mix = nt.nodes.new('ShaderNodeMixShader')
        rnd = nt.nodes.new('ShaderNodeMath')
        rnd.operation = 'ROUND'
        nt.links.new(tex.outputs['Alpha'], rnd.inputs[0])
        nt.links.new(rnd.outputs[0], mix.inputs[0])
        nt.links.new(tr.outputs[0], mix.inputs[1])
        nt.links.new(em.outputs[0], mix.inputs[2])
        nt.links.new(mix.outputs[0], out.inputs['Surface'])
    else:
        nt.links.new(em.outputs[0], out.inputs['Surface'])
    return m


leaf = emit_mat('COV_Leaf', 1.0, (0, 1, 0))
solid_leaf = emit_mat('COV_LeafSolid', 1.0, (0, 1, 0))
other = emit_mat('COV_Other', 1.0, (1, 0, 0))
water = emit_mat('COV_Water', 1.0, (0, 0, 1))
for o in bpy.data.objects:
    if o.type != 'MESH':
        continue
    for slot in o.material_slots:
        n = slot.material.name if slot.material else ''
        if n == 'M_Foliage':
            slot.material = leaf
        elif n in ('M_LeafCore', 'M_Bark') or o.name.startswith('TREE'):
            slot.material = solid_leaf
        elif n == 'M_Water':
            slot.material = water
        else:
            slot.material = other
for c in cams:
    sc.camera = bpy.data.objects[c]
    sc.render.filepath = '/tmp/cov_%s.png' % c
    bpy.ops.render.render(write_still=True)
    import cv2
    a = cv2.imread(sc.render.filepath)[..., ::-1].astype(float) / 255.0
    lin = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    arch, veg, wat = lin[..., 0].mean(), lin[..., 1].mean(), lin[..., 2].mean()
    sky = max(0.0, 1 - arch - veg - wat)
    print('COVERAGE %s  vegetation %.1f%%  architecture %.1f%%  water %.1f%%  sky %.1f%%  | vegetation share excl. water %.1f%%' % (c, veg * 100, arch * 100, wat * 100, sky * 100, veg / max(1e-6, veg + arch + sky) * 100))
