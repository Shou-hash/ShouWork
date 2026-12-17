"""Add a looping test animation, tidy the scene, export .blend / FBX / GLB.
Usage: python3 finalize_char.py in.blend player|boss outdir"""
import bpy, sys, os, math

src, who, outdir = sys.argv[-3], sys.argv[-2], sys.argv[-1]
os.makedirs(outdir, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=src)
sc = bpy.context.scene
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
mesh = [o for o in bpy.data.objects if o.type == 'MESH'][0]
coll = bpy.data.collections.new('Player' if who == 'player' else 'Boss')
sc.collection.children.link(coll)
for o in (arm, mesh):
    for c in list(o.users_collection):
        c.objects.unlink(o)
    coll.objects.link(o)
for o in list(bpy.data.objects):
    if o.type in ('CAMERA', 'LIGHT'):
        bpy.data.objects.remove(o)

# bone colour groups for readability in the viewport
pal = {'skirt': 'THEME04', 'hood': 'THEME03', 'vine': 'THEME03', 'ribbon': 'THEME09', 'ear': 'THEME04',
       'pendant': 'THEME09', 'tail': 'THEME03', 'fingers': 'THEME09', 'thumb': 'THEME09', 'button': 'THEME09'}
for b in arm.data.bones:
    for k, v in pal.items():
        if b.name.startswith(k):
            b.color.palette = v

act = bpy.data.actions.new('Test_Idle')
arm.animation_data_create()
arm.animation_data.action = act
F = 48
sc.frame_start, sc.frame_end = 1, F
sc.render.fps = 24


def key_rot(bname, fn, axis=0):
    pb = arm.pose.bones.get(bname)
    if pb is None:
        return
    pb.rotation_mode = 'XYZ'
    for f in range(1, F + 2, 4):
        t = (f - 1) / F * 2 * math.pi
        e = [0.0, 0.0, 0.0]
        v = fn(t)
        if isinstance(v, tuple):
            e = list(v)
        else:
            e[axis] = v
        pb.rotation_euler = [math.radians(x) for x in e]
        pb.keyframe_insert('rotation_euler', frame=f)


def key_loc(bname, fn):
    pb = arm.pose.bones[bname]
    for f in range(1, F + 2, 4):
        t = (f - 1) / F * 2 * math.pi
        pb.location = fn(t)
        pb.keyframe_insert('location', frame=f)


S = math.sin
if who == 'player':
    key_loc('hips', lambda t: (0, 0.012 * S(t), 0))          # bone-local Y = up for a vertical bone
    key_rot('spine', lambda t: (2 * S(t), 0, 3 * S(t + 0.5)))
    key_rot('head', lambda t: (3 * S(t + 1.0), 0, -4 * S(t)))
    key_rot('crown', lambda t: (0, 0, 2 * S(t + 2)))
    for b in [b.name for b in arm.data.bones if b.name.startswith('skirt_')]:
        lvl = int(b[-1])
        ph = hash(b.split('_')[1]) % 7
        key_rot(b, lambda t, lvl=lvl, ph=ph: (4 * lvl * S(t + ph + lvl * 0.6), 0, 2 * lvl * S(t * 1 + ph)))
    for i in range(1, 5):
        key_rot('vine_%02d' % i, lambda t, i=i: (6 * S(t + i * 0.7), 0, 5 * S(t + i)))
    for i in range(1, 4):
        key_rot('ribbon_%02d' % i, lambda t, i=i: (0, 8 * S(t + i * 0.8), 6 * S(t + i * 0.5)))
    for n in ('hood_back_01', 'hood_back_02', 'hood_side.L_01', 'hood_side.R_01', 'hood_side.L_02', 'hood_side.R_02'):
        key_rot(n, lambda t: (4 * S(t + 1.5), 0, 0))
    key_rot('thigh.L', lambda t: (8 * S(t), 0, 0)); key_rot('thigh.R', lambda t: (-8 * S(t), 0, 0))
else:
    key_rot('spine', lambda t: (2.5 * S(t), 0, 0))
    key_rot('chest', lambda t: (2.5 * S(t + 0.4), 0, 2 * S(t * 0.5)))
    key_rot('head', lambda t: (4 * S(t + 0.8), 0, 6 * S(t)))
    for i in range(1, 5):
        key_rot('ear.L_%02d' % i, lambda t, i=i: (5 * S(t + i * 0.6), 0, 3 * S(t + i)))
        key_rot('ear.R_%02d' % i, lambda t, i=i: (4 * S(t + i * 0.6 + 1), 0, -3 * S(t + i)))
        key_rot('tail_%02d' % i, lambda t, i=i: (4 * S(t + i * 0.7), 0, 8 * S(t + i * 0.5)))
    for i in range(1, 4):
        key_rot('pendant_%02d' % i, lambda t, i=i: (10 * S(t + i * 0.9), 0, 8 * S(t + i * 0.4)))
    for s in 'LR':
        key_rot('upper_arm.' + s, lambda t: (3 * S(t + 1), 0, 0))
        key_rot('fingers.' + s, lambda t: (-12 * (0.5 + 0.5 * S(t * 2)), 0, 0))
for fc in act.fcurves if hasattr(act, 'fcurves') else []:
    for kp in fc.keyframe_points:
        kp.interpolation = 'BEZIER'
sc.frame_set(1)

base = 'Player' if who == 'player' else 'Boss'
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(outdir, base + '.blend'), compress=True)
bpy.ops.object.select_all(action='DESELECT')
arm.select_set(True); mesh.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.export_scene.fbx(filepath=os.path.join(outdir, base + '.fbx'), use_selection=True, object_types={'ARMATURE', 'MESH'},
                         add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, path_mode='COPY', embed_textures=True,
                         apply_unit_scale=True, mesh_smooth_type='FACE', use_tspace=True, primary_bone_axis='Y', secondary_bone_axis='X')
bpy.ops.export_scene.gltf(filepath=os.path.join(outdir, base + '.glb'), export_format='GLB', use_selection=True, export_animations=True,
                          export_skins=True, export_yup=True)
print('exported', base, 'bones', len(arm.data.bones), 'verts', len(mesh.data.vertices), 'tris', sum(len(p.vertices) - 2 for p in mesh.data.polygons))
