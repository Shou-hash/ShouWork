import bpy, sys, os
src, out, ratio = sys.argv[-3], sys.argv[-2], float(sys.argv[-1])
bpy.ops.wm.open_mainfile(filepath=src)
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
me = [o for o in bpy.data.objects if o.type == 'MESH'][0]
m = me.modifiers.new('Decimate_LOD1', 'DECIMATE'); m.ratio = ratio
bpy.context.view_layer.objects.active = me
bpy.ops.object.modifier_move_to_index(modifier=m.name, index=0)
bpy.ops.object.select_all(action='DESELECT'); arm.select_set(True); me.select_set(True); bpy.context.view_layer.objects.active = arm
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, bake_anim=True,
                         use_mesh_modifiers=True, path_mode='COPY', embed_textures=True, apply_unit_scale=True, mesh_smooth_type='FACE', use_tspace=True)
dg = bpy.context.evaluated_depsgraph_get(); ev = me.evaluated_get(dg).to_mesh()
print('LOD tris', sum(len(p.vertices) - 2 for p in ev.polygons))
