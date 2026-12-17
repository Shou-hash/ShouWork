"""Add a preview render setup (fog volume + unblocked fill light) to the game scene. Usage: python3 finalize.py in.blend out.blend"""
import sys, math
import bpy

src, dst = sys.argv[1], sys.argv[2]
bpy.ops.wm.open_mainfile(filepath=src)
sc = bpy.context.scene

prev = bpy.data.collections.new('PREVIEW_RenderOnly_NotForExport')
sc.collection.children.link(prev)

# fog volume (render only, hidden in the viewport)
bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, 30))
fog = bpy.context.active_object
fog.name = 'PREVIEW_FogVolume'
fog.scale = (66, 66, 64)
for c in fog.users_collection:
    c.objects.unlink(fog)
prev.objects.link(fog)
fm = bpy.data.materials.new('PREVIEW_Fog')
fm.use_nodes = True
nt = fm.node_tree
nt.nodes.clear()
o = nt.nodes.new('ShaderNodeOutputMaterial')
vs = nt.nodes.new('ShaderNodeVolumePrincipled')
vs.inputs['Density'].default_value = 0.0045
vs.inputs['Anisotropy'].default_value = 0.6
vs.inputs['Color'].default_value = (0.85, 0.9, 1.0, 1)
nt.links.new(vs.outputs[0], o.inputs['Volume'])
fog.data.materials.append(fm)
fog.hide_viewport = True
fog.hide_select = True

# fill light that only buildings / rocks / trunks can shadow (light linking), so the canyon stays readable
blk = bpy.data.collections.new('LL_FillBlockers')
for ob in bpy.data.objects:
    if ob.type == 'MESH' and ob.name.startswith(('ARCH', 'ROCKS', 'TREE', 'PREVIEW_Fog')):
        blk.objects.link(ob)
fl = bpy.data.lights.new('Sun_Fill', 'SUN')
fl.energy = 3.0
fl.angle = math.radians(50)
fl.color = (0.85, 0.92, 1.0)
fo = bpy.data.objects.new('Sun_Fill', fl)
fo.rotation_euler = (math.radians(12), 0, math.radians(180))
prev.objects.link(fo)
fo.light_linking.blocker_collection = blk
# move the key sun + cameras into the preview collection as well
for ob in list(bpy.data.objects):
    if ob.type in ('LIGHT', 'CAMERA') and ob.name != 'Sun_Fill':
        for c in list(ob.users_collection):
            c.objects.unlink(ob)
        prev.objects.link(ob)
for c in list(bpy.data.collections):
    if c.name == 'Lighting_FX' and len(c.objects) == 0:
        bpy.data.collections.remove(c)

sc.render.engine = 'CYCLES'
sc.cycles.samples = 64
sc.cycles.use_denoising = True
sc.cycles.transparent_max_bounces = 12
sc.cycles.max_bounces = 4
sc.render.resolution_x = 2360
sc.render.resolution_y = 988
sc.view_settings.view_transform = 'AgX'
sc.view_settings.exposure = 1.0
sc.camera = bpy.data.objects['CAM_Canal_View']
bpy.ops.wm.save_as_mainfile(filepath=dst)
print('finalized', dst)
