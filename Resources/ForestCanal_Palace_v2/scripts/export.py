"""Export game formats + packed .blend. Usage: python3 export.py in.blend outdir basename"""
import sys, os
import bpy

src, outdir, base = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(outdir, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=src)
sc = bpy.context.scene

# packed .blend (textures inside, modifiers kept live so Decimate can be tuned)
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(outdir, base + '.blend'), compress=True)

# select only meshes for export
for o in bpy.data.objects:
    o.select_set(o.type == 'MESH' and not o.name.startswith('PREVIEW'))

bpy.ops.export_scene.fbx(filepath=os.path.join(outdir, base + '.fbx'), use_selection=True, object_types={'MESH'},
                         use_mesh_modifiers=True, mesh_smooth_type='FACE', use_tspace=True, path_mode='COPY',
                         embed_textures=True, apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL',
                         bake_space_transform=False, axis_forward='-Z', axis_up='Y')
print('fbx ok')
bpy.ops.export_scene.gltf(filepath=os.path.join(outdir, base + '.glb'), export_format='GLB', use_selection=True,
                          export_apply=True, export_yup=True, export_cameras=False, export_lights=False,
                          export_image_format='AUTO')
print('glb ok')
