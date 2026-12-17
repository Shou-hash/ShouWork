"""Render preview images. Usage: python3 render.py file.blend outdir W H samples cam1,cam2,..."""
import sys, os, math, time
import bpy
import numpy as np

blend, outdir, W, H, S, cams = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]), sys.argv[6].split(',')
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = S
sc.cycles.use_denoising = True
try:
    sc.cycles.denoiser = 'OPENIMAGEDENOISE'
except Exception:
    pass
sc.cycles.max_bounces = 4
sc.cycles.diffuse_bounces = 2
sc.cycles.glossy_bounces = 2
sc.cycles.transparent_max_bounces = 10
sc.cycles.use_adaptive_sampling = True
sc.render.resolution_x = W
sc.render.resolution_y = H
sc.render.film_transparent = False
sc.view_settings.view_transform = 'AgX'
sc.view_settings.look = 'AgX - Medium High Contrast' if 'AgX - Medium High Contrast' in [i.name for i in bpy.types.ColorManagedViewSettings.bl_rna.properties['look'].enum_items] else 'None'
sc.view_settings.exposure = float(os.environ.get('EXPOSURE', '0.6'))
vl = sc.view_layers[0]
vl.use_pass_mist = True
sc.world.mist_settings.start = 4
sc.world.mist_settings.depth = 70
sc.world.mist_settings.falloff = 'QUADRATIC'
os.makedirs(outdir, exist_ok=True)
if os.environ.get('FOG', '1') == '1':
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, 30))
    fog = bpy.context.active_object
    fog.name = 'PREVIEW_FogVolume'
    fog.scale = (66, 66, 64)
    fm = bpy.data.materials.new('PREVIEW_Fog')
    fm.use_nodes = True
    nt = fm.node_tree
    nt.nodes.clear()
    o = nt.nodes.new('ShaderNodeOutputMaterial')
    vs = nt.nodes.new('ShaderNodeVolumePrincipled')
    vs.inputs['Density'].default_value = float(os.environ.get('FOGD', '0.0045'))
    vs.inputs['Anisotropy'].default_value = 0.6
    vs.inputs['Color'].default_value = (0.85, 0.9, 1.0, 1)
    nt.links.new(vs.outputs[0], o.inputs['Volume'])
    fog.data.materials.append(fm)
    sc.cycles.volume_step_rate = 4.0
    sc.cycles.volume_bounces = 0

# fill light that is not blocked by foliage (light linking) -> keeps the canyon readable like the reference
if os.environ.get('FILL', '1') == '1' and 'Sun_Fill' not in bpy.data.objects:
    blk = bpy.data.collections.new('LL_FillBlockers')
    for o in bpy.data.objects:
        if o.type == 'MESH' and (o.name.startswith('ARCH') or o.name.startswith('ROCK') or o.name.startswith('TREE') or o.name.startswith('PREVIEW_Fog')):
            blk.objects.link(o)
    fl = bpy.data.lights.new('Sun_Fill', 'SUN')
    fl.energy = float(os.environ.get('FILLE', '2.2'))
    fl.angle = math.radians(50)
    fl.color = (0.85, 0.92, 1.0)
    fo = bpy.data.objects.new('Sun_Fill', fl)
    fo.rotation_euler = (math.radians(12), 0, math.radians(180))
    sc.collection.objects.link(fo)
    fo.light_linking.blocker_collection = blk
# optional top-down orthographic plan camera
if 'TOP' in cams:
    cd = bpy.data.cameras.new('TOP')
    cd.type = 'ORTHO'
    cd.ortho_scale = 70
    co = bpy.data.objects.new('TOP', cd)
    co.location = (0, 0, 120)
    sc.collection.objects.link(co)

# compositor: mix mist haze (atmospheric perspective like the reference)
sc.use_nodes = True if hasattr(sc, 'use_nodes') else None
for cam in cams:
    ob = bpy.data.objects[cam]
    sc.camera = ob
    hidden = []
    if cam == 'TOP':
        for o in bpy.data.objects:
            if o.name.startswith('FOL_Canopy') or o.name.startswith('FOL_Hanging'):
                o.hide_render = True
                hidden.append(o)
    sc.render.filepath = os.path.join(outdir, cam + '.png')
    t = time.time()
    bpy.ops.render.render(write_still=True)
    print(cam, 'rendered %.1fs' % (time.time() - t))
    for o in hidden:
        o.hide_render = False
