"""Solid-mode-like clay renders (grey, foliage keeps its alpha) from viewpoints matching the reference screenshots.
Usage: python3 clay.py file.blend outdir W H samples"""
import sys, os, math
import bpy
from mathutils import Vector

blend, outdir, W, H, S = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.samples = S
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 2
sc.cycles.transparent_max_bounces = 12
sc.render.resolution_x = W
sc.render.resolution_y = H
sc.view_settings.view_transform = 'Standard'
sc.view_settings.exposure = 0.0
w = sc.world.node_tree.nodes['Background']
w.inputs['Color'].default_value = (0.55, 0.55, 0.57, 1)
w.inputs['Strength'].default_value = 0.45
for o in bpy.data.objects:
    if o.type == 'LIGHT':
        o.hide_render = True

clay = bpy.data.materials.new('CLAY')
clay.use_nodes = True
bs = clay.node_tree.nodes['Principled BSDF']
bs.inputs['Base Color'].default_value = (0.62, 0.62, 0.62, 1)
bs.inputs['Roughness'].default_value = 0.9
leafm = bpy.data.materials.new('CLAY_LEAF')
leafm.use_nodes = True
nt = leafm.node_tree
b2 = nt.nodes['Principled BSDF']
b2.inputs['Base Color'].default_value = (0.5, 0.5, 0.5, 1)
tex = nt.nodes.new('ShaderNodeTexImage')
tex.image = bpy.data.images['T_Foliage_Atlas.png']
rnd = nt.nodes.new('ShaderNodeMath')
rnd.operation = 'ROUND'
nt.links.new(tex.outputs['Alpha'], rnd.inputs[0])
nt.links.new(rnd.outputs[0], b2.inputs['Alpha'])
water = bpy.data.materials.new('CLAY_WATER')
water.use_nodes = True
water.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.42, 0.42, 0.43, 1)
for o in bpy.data.objects:
    if o.type != 'MESH':
        continue
    for slot in o.material_slots:
        n = slot.material.name if slot.material else ''
        slot.material = leafm if n == 'M_Foliage' else (water if n == 'M_Water' else clay)

sun = bpy.data.lights.new('clay_sun', 'SUN')
sun.energy = 1.6
sun.angle = math.radians(8)
so = bpy.data.objects.new('clay_sun', sun)
so.rotation_euler = (math.radians(35), math.radians(10), math.radians(-30))
sc.collection.objects.link(so)
# key light ignores the canopy so the solid view stays readable (like the viewport)
blk = bpy.data.collections.new('clay_blk')
for o in bpy.data.objects:
    if o.type == 'MESH' and not o.name.startswith(('FOL_Canopy', 'FOL_Hanging')):
        blk.objects.link(o)
so.light_linking.blocker_collection = blk


def cam(name, loc, target, lens):
    cd = bpy.data.cameras.new(name)
    cd.lens = lens
    cd.clip_end = 500
    co = bpy.data.objects.new(name, cd)
    co.location = loc
    d = Vector(target) - Vector(loc)
    co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    sc.collection.objects.link(co)
    return co


views = {
    'REF_A_aerial_along_canal': cam('A', (7, -24, 36), (-2, 10, 0), 22),
    'REF_B_high_left_oblique': cam('B', (-10, -24, 38), (6, 10, 12), 20),
    'REF_C_canal_camera': bpy.data.objects['CAM_Canal_View'],
}
only = os.environ.get('VIEWS')
os.makedirs(outdir, exist_ok=True)
for k, c in views.items():
    if only and k[:5] not in only.split(','):
        continue
    sc.camera = c
    for o in bpy.data.objects:
        if o.name.startswith(('FOL_Canopy', 'FOL_Hanging', 'FOL_LeafCore')) or (o.name == 'TREE_Bark' and not k.startswith('REF_C')):
            o.hide_render = not k.startswith('REF_C')
    if k.startswith('REF_C'):
        sc.render.resolution_x, sc.render.resolution_y = W, int(W / 2.39)
    else:
        sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.render.filepath = os.path.join(outdir, k + '.png')
    bpy.ops.render.render(write_still=True)
    print('rendered', k)
