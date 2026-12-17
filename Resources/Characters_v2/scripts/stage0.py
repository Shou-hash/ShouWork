"""Load original, drop old rig, bake transforms, recentre (feet at z=0, facing -Y), rename parts."""
import bpy, sys, numpy as np
from mathutils import Vector, Matrix
src, dst, shift = sys.argv[-3], sys.argv[-2], [float(v) for v in sys.argv[-1].split(',')]
bpy.ops.wm.open_mainfile(filepath=src)
for o in list(bpy.data.objects):
    if o.type in ('CAMERA', 'LIGHT'):
        bpy.data.objects.remove(o)
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
for o in bpy.data.objects:
    if o.type != 'MESH':
        continue
    for m in list(o.modifiers):
        o.modifiers.remove(m)
    mw = o.matrix_world.copy()
    o.parent = None
    o.data.transform(mw)
    o.matrix_world = Matrix.Identity(4)
    o.data.transform(Matrix.Translation(Vector(shift)))
    o.vertex_groups.clear()
bpy.data.objects.remove(arm)
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)
bpy.ops.wm.save_as_mainfile(filepath=dst)
for o in bpy.data.objects:
    V = np.array([v.co for v in o.data.vertices])
    print(o.name, len(V), 'min', V.min(0).round(3), 'max', V.max(0).round(3))
