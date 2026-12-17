"""Join a rigged character, give it clean non-overlapping UVs, and bake a detailed PBR texture set from a
procedural 'paint-over' shader that reads the remapped original texture through the original UVs.
Usage: python3 bake_char.py in.blend out.blend player|boss"""
import bpy, sys, os, math
import numpy as np, cv2

src, dst, who = sys.argv[-3], sys.argv[-2], sys.argv[-1]
HERE = os.path.dirname(os.path.abspath(__file__))
bpy.ops.wm.open_mainfile(filepath=src)
P = dict(
    player=dict(prefix='Player_', name='Player_Mesh', size=2048, ao=0.035, height=1.27),
    boss=dict(prefix='Boss_', name='Boss_Mesh', size=4096, ao=0.35, height=10.6),
)[who]
S = P['size']
OUTDIR = os.path.join(HERE, 'out_' + who, 'textures')
os.makedirs(OUTDIR, exist_ok=True)

# ------------------------------------------------------------------ join + UVs
arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
meshes = [o for o in bpy.data.objects if o.type == 'MESH']
for o in meshes:
    uvs = o.data.uv_layers
    keep = uvs['UVマップ']
    for u in list(uvs):
        if u.name != 'UVマップ':
            uvs.remove(u)
    uvs['UVマップ'].name = 'UVorig'
PART = {'Player_Ribbon': 1.0}
for o in meshes:
    a = o.data.attributes.new('part', 'FLOAT', 'POINT')
    a.data.foreach_set('value', [PART.get(o.name, 0.0)] * len(o.data.vertices))
bpy.ops.object.select_all(action='DESELECT')
body = max(meshes, key=lambda o: len(o.data.vertices))
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
ob.name = P['name']
ob.data.name = P['name']
nu = ob.data.uv_layers.new(name='UVMap')
ob.data.uv_layers.active = nu
nu.active_render = True
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.0012, area_weight=0.0, correct_aspect=True)
bpy.ops.object.mode_set(mode='OBJECT')
print('uv done', len(ob.data.polygons))

# ------------------------------------------------------------------ bake shader
mat = bpy.data.materials.new('BAKE_' + who)
mat.use_nodes = True
nt = mat.node_tree
N, Lk = nt.nodes, nt.links
N.clear()
out = N.new('ShaderNodeOutputMaterial')


def node(t, **kw):
    n = N.new(t)
    for k, v in kw.items():
        setattr(n, k, v)
    return n


def val(v):
    n = node('ShaderNodeValue'); n.outputs[0].default_value = v; return n.outputs[0]


def rgb(c):
    n = node('ShaderNodeRGB'); n.outputs[0].default_value = (*c, 1); return n.outputs[0]


def math_(op, a, b=None, clamp=False):
    n = node('ShaderNodeMath', operation=op, use_clamp=clamp)
    for i, x in enumerate((a, b)):
        if x is None:
            continue
        if isinstance(x, (int, float)):
            n.inputs[i].default_value = x
        else:
            Lk.new(x, n.inputs[i])
    return n.outputs[0]


def mrange(x, a, b, c, d, clamp=True):
    n = node('ShaderNodeMapRange', clamp=clamp)
    Lk.new(x, n.inputs['Value'])
    n.inputs['From Min'].default_value, n.inputs['From Max'].default_value = a, b
    n.inputs['To Min'].default_value, n.inputs['To Max'].default_value = c, d
    return n.outputs['Result']


def mix(fac, a, b, blend='MIX'):
    n = node('ShaderNodeMix', data_type='RGBA', blend_type=blend)
    ins = [s for s in n.inputs if s.type == 'RGBA']
    if isinstance(fac, (int, float)):
        n.inputs['Factor'].default_value = fac
    else:
        Lk.new(fac, n.inputs['Factor'])
    for s, x in zip(ins, (a, b)):
        if isinstance(x, tuple):
            s.default_value = (*x, 1)
        else:
            Lk.new(x, s)
    return [o for o in n.outputs if o.type == 'RGBA'][0]


def scale_col(c, f):
    return mix(1.0, c, f if not isinstance(f, (int, float)) else (f, f, f), 'MULTIPLY')


uvo = node('ShaderNodeUVMap', uv_map='UVorig')
tc = node('ShaderNodeTexCoord')
obj = tc.outputs['Object']
img_remap = bpy.data.images.load(os.path.join(HERE, 'tex', who + '_remap.png'))
img_label = bpy.data.images.load(os.path.join(HERE, 'tex', who + '_label.png'))
img_label.colorspace_settings.name = 'Non-Color'
t_remap = node('ShaderNodeTexImage', image=img_remap, interpolation='Linear')
t_label = node('ShaderNodeTexImage', image=img_label, interpolation='Closest')
Lk.new(uvo.outputs[0], t_remap.inputs[0]); Lk.new(uvo.outputs[0], t_label.inputs[0])
label = t_label.outputs['Color']
lab_bw = node('ShaderNodeRGBToBW'); Lk.new(label, lab_bw.inputs[0]); label = lab_bw.outputs[0]


def mask(k):
    return math_('COMPARE', label, k * 16 / 255.0) if False else _cmp(k)


def _cmp(k):
    n = node('ShaderNodeMath', operation='COMPARE')
    Lk.new(label, n.inputs[0]); n.inputs[1].default_value = k * 16 / 255.0; n.inputs[2].default_value = 0.02
    return n.outputs[0]


geo = node('ShaderNodeNewGeometry')
sep = node('ShaderNodeSeparateXYZ'); Lk.new(obj, sep.inputs[0])
zf = math_('DIVIDE', sep.outputs['Z'], P['height'])
base = t_remap.outputs['Color']
point = geo.outputs['Pointiness']


def noise(vec, scale, detail=2.0, rough=0.5, distortion=0.0):
    n = node('ShaderNodeTexNoise')
    Lk.new(vec, n.inputs['Vector'])
    n.inputs['Scale'].default_value = scale
    n.inputs['Detail'].default_value = detail
    n.inputs['Roughness'].default_value = rough
    n.inputs['Distortion'].default_value = distortion
    return n.outputs['Fac']


def mapping(vec, sc=(1, 1, 1), rot=(0, 0, 0)):
    n = node('ShaderNodeMapping')
    Lk.new(vec, n.inputs['Vector'])
    n.inputs['Scale'].default_value = sc
    n.inputs['Rotation'].default_value = rot
    return n.outputs['Vector']


if who == 'player':
    m_pur, m_cre, m_gold, m_dark, m_leaf, m_eye = [_cmp(k) for k in (1, 2, 3, 4, 5, 6)]
    m_cloth = math_('MAXIMUM', m_pur, m_cre)
    # vertical gradient (lighter towards the shoulders, deeper at the hem) on cloth
    grad = mrange(zf, 0.05, 0.75, 0.82, 1.08)
    col = mix(m_cloth, base, scale_col(base, grad))
    # fine cloth weave
    weave = mrange(noise(obj, 260.0, 1.0), 0.3, 0.7, 0.93, 1.05)
    col = mix(m_cloth, col, scale_col(col, weave))
    # star speckles in the violet fabric (concept: starry cloak)
    vor = node('ShaderNodeTexVoronoi'); Lk.new(mapping(obj, (95, 95, 95)), vor.inputs['Vector'])
    star = math_('LESS_THAN', vor.outputs['Distance'], 0.075)
    wn = node('ShaderNodeTexWhiteNoise'); Lk.new(vor.outputs['Position'], wn.inputs['Vector'])
    star = math_('MULTIPLY', star, math_('GREATER_THAN', wn.outputs['Value'], 0.55))
    col = mix(math_('MULTIPLY', star, math_('MULTIPLY', m_pur, 0.75)), col, (0.86, 0.80, 1.0))
    # gold piping on the rims of the cloth panels (convex thin edges)
    rim = mrange(point, 0.535, 0.62, 0.0, 1.0)
    col = mix(math_('MULTIPLY', rim, m_cloth), col, (0.93, 0.74, 0.34))
    # gold: warm gradient + bright edges
    gold_hi = mix(mrange(point, 0.48, 0.6, 0.0, 1.0), scale_col(base, 0.82), (1.0, 0.88, 0.55))
    col = mix(m_gold, col, gold_hi)
    # dark body: violet gradient
    col = mix(m_dark, col, mix(mrange(zf, 0.0, 0.7, 0.0, 1.0), (0.018, 0.010, 0.032), (0.05, 0.028, 0.085)))
    # golden ribbon ring (concept: gold band floating around the body)
    attr = node('ShaderNodeAttribute', attribute_name='part', attribute_type='GEOMETRY')
    m_rib = math_('GREATER_THAN', attr.outputs['Fac'], 0.5)
    col = mix(m_rib, col, mix(mrange(point, 0.48, 0.58, 0, 1), (0.78, 0.55, 0.18), (1.0, 0.85, 0.5)))
    m_gold = math_('MAXIMUM', m_gold, m_rib)
    # leaves: light tips
    col = mix(m_leaf, col, mix(mrange(point, 0.5, 0.6, 0, 1), base, (0.62, 0.82, 0.55)))
    m_cloth = math_('MULTIPLY', m_cloth, math_('SUBTRACT', 1.0, m_rib))
    rough = math_('ADD', math_('MULTIPLY', m_cloth, 0.86), math_('ADD', math_('MULTIPLY', m_gold, 0.32),
            math_('ADD', math_('MULTIPLY', m_dark, 0.78), math_('ADD', math_('MULTIPLY', m_leaf, 0.55), math_('MULTIPLY', m_eye, 0.25)))))
    rim_gold = math_('MULTIPLY', rim, m_cloth)
    metal = math_('MAXIMUM', math_('MULTIPLY', m_gold, 0.85), math_('MULTIPLY', rim_gold, 0.7))
    rough = mix(rim_gold, rough, (0.35, 0.35, 0.35))
    emis = mix(m_eye, (0, 0, 0), base)
    height = math_('ADD', math_('MULTIPLY', noise(obj, 260.0, 1.0), math_('MULTIPLY', m_cloth, 0.6)), math_('MULTIPLY', rim_gold, 0.8))
    bump_strength, bump_dist = 0.35, 0.002
else:
    m_fur, m_red, m_ora = [_cmp(k) for k in (1, 2, 3)]
    grad = mrange(zf, 0.0, 0.8, 0.8, 1.06)
    col = scale_col(base, grad)
    # fur strokes: anisotropic noise flowing downwards
    strokes = noise(mapping(obj, (9, 9, 2.2)), 3.0, 6.0, 0.62, 0.6)
    fur_s = mrange(strokes, 0.3, 0.7, 0.72, 1.22)
    tint = mix(mrange(noise(obj, 0.6, 2.0), 0.35, 0.65, 0, 1), (0.03, 0.018, 0.02), (0.085, 0.04, 0.032))
    furcol = mix(0.35, scale_col(col, fur_s), scale_col(tint, fur_s))
    col = mix(m_fur, col, furcol)
    # red patches: woven fabric with a faint diamond lattice (concept)
    rot = mapping(obj, (2.2, 2.2, 2.2), (0, 0, 0))
    w1 = node('ShaderNodeTexWave', wave_type='BANDS', bands_direction='DIAGONAL'); Lk.new(mapping(obj, (2.0, 2.0, 2.0), (0, 0, 0.785)), w1.inputs['Vector'])
    w2 = node('ShaderNodeTexWave', wave_type='BANDS', bands_direction='DIAGONAL'); Lk.new(mapping(obj, (2.0, 2.0, 2.0), (0, 0, -0.785)), w2.inputs['Vector'])
    for w in (w1, w2):
        w.inputs['Scale'].default_value = 1.3
    lat = math_('MINIMUM', mrange(w1.outputs['Fac'], 0.0, 0.08, 0, 1), mrange(w2.outputs['Fac'], 0.0, 0.08, 0, 1))
    redc = scale_col(col, mrange(lat, 0, 1, 0.72, 1.0))
    redc = scale_col(redc, mrange(noise(obj, 140.0, 1.0), 0.3, 0.7, 0.9, 1.06))
    col = mix(m_red, col, redc)
    # orange stitches / cuffs: bright on convex edges
    orc = mix(mrange(point, 0.5, 0.6, 0, 1), scale_col(col, 0.85), (1.0, 0.5, 0.13))
    col = mix(m_ora, col, orc)
    rough = math_('ADD', math_('MULTIPLY', m_fur, 0.95), math_('ADD', math_('MULTIPLY', m_red, 0.8), math_('MULTIPLY', m_ora, 0.55)))
    metal = val(0.0)
    emis = rgb((0, 0, 0))
    height = math_('ADD', math_('MULTIPLY', strokes, math_('MULTIPLY', m_fur, 1.0)), math_('ADD', math_('MULTIPLY', m_ora, 0.6),
                   math_('MULTIPLY', lat, math_('MULTIPLY', m_red, 0.25))))
    bump_strength, bump_dist = 0.6, 0.02

emit = node('ShaderNodeEmission')
bsdf = node('ShaderNodeBsdfPrincipled')
bump = node('ShaderNodeBump'); bump.inputs['Strength'].default_value = bump_strength; bump.inputs['Distance'].default_value = bump_dist
Lk.new(height, bump.inputs['Height']); Lk.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
ob.data.materials.clear()
ob.data.materials.append(mat)

sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.render.bake.margin = 24
sc.render.bake.use_clear = True
if not sc.world:
    sc.world = bpy.data.worlds.new('W')
sc.world.light_settings.distance = P['ao']
bpy.ops.object.select_all(action='DESELECT')
ob.select_set(True)
bpy.context.view_layer.objects.active = ob


def bake(name, kind, value=None, size=S, samples=2, colorspace='sRGB'):
    img = bpy.data.images.new(name, size, size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = colorspace
    tn = node('ShaderNodeTexImage', image=img)
    for n in N:
        n.select = False
    tn.select = True
    N.active = tn
    for l in list(out.inputs['Surface'].links):
        Lk.remove(l)
    if kind == 'EMIT':
        if hasattr(value, 'type') and value.type == 'VALUE':
            Lk.new(value, emit.inputs['Color'])
        else:
            Lk.new(value, emit.inputs['Color'])
        Lk.new(emit.outputs[0], out.inputs['Surface'])
    else:
        Lk.new(bsdf.outputs[0], out.inputs['Surface'])
    sc.cycles.samples = samples
    bpy.ops.object.bake(type=kind, margin=24, use_clear=True)
    path = os.path.join(OUTDIR, name + '.png')
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()
    N.remove(tn)
    print('baked', name, kind)
    return path


p_col = bake('_col_noao', 'EMIT', col, samples=3)
p_ao = bake('_ao', 'AO', size=S // 2, samples=24, colorspace='Non-Color')
p_n = bake(P['name'] + '_Normal', 'NORMAL', size=S, samples=2, colorspace='Non-Color')
p_r = bake(P['name'] + '_Roughness', 'EMIT', rough, size=S // 2, samples=2, colorspace='Non-Color')
p_m = bake(P['name'] + '_Metallic', 'EMIT', metal, size=S // 2, samples=2, colorspace='Non-Color')
if who == 'player':
    p_e = bake(P['name'] + '_Emission', 'EMIT', emis, size=S // 2, samples=2)

# combine colour with soft AO (low frequency, so the half-res bake is enough)
c = cv2.imread(p_col).astype(np.float32) / 255
ao = cv2.imread(p_ao, cv2.IMREAD_GRAYSCALE).astype(np.float32) / 255
ao = cv2.resize(ao, (S, S), interpolation=cv2.INTER_CUBIC)
ao = cv2.GaussianBlur(ao, (0, 0), 1.2)
aof = 0.58 + 0.42 * np.clip(ao, 0, 1) ** 0.8
final = np.clip(c * aof[..., None], 0, 1)
p_bc = os.path.join(OUTDIR, P['name'] + '_BaseColor.png')
cv2.imwrite(p_bc, (final * 255).astype(np.uint8))
os.remove(p_col)
os.remove(p_ao)

# ------------------------------------------------------------------ final game material
fm = bpy.data.materials.new('M_' + P['name'])
fm.use_nodes = True
fn = fm.node_tree
pb = fn.nodes['Principled BSDF']


def timg(path, cs='sRGB', loc=(0, 0)):
    im = bpy.data.images.load(path)
    im.colorspace_settings.name = cs
    t = fn.nodes.new('ShaderNodeTexImage'); t.image = im; t.location = loc
    return t


tb = timg(p_bc, 'sRGB', (-600, 300)); fn.links.new(tb.outputs['Color'], pb.inputs['Base Color'])
tr = timg(p_r, 'Non-Color', (-600, 0)); fn.links.new(tr.outputs['Color'], pb.inputs['Roughness'])
tm = timg(p_m, 'Non-Color', (-600, -250)); fn.links.new(tm.outputs['Color'], pb.inputs['Metallic'])
tnrm = timg(p_n, 'Non-Color', (-900, -500)); nm = fn.nodes.new('ShaderNodeNormalMap'); nm.location = (-400, -500)
fn.links.new(tnrm.outputs['Color'], nm.inputs['Color']); fn.links.new(nm.outputs['Normal'], pb.inputs['Normal'])
if who == 'player':
    te = timg(p_e, 'sRGB', (-600, -800)); fn.links.new(te.outputs['Color'], pb.inputs['Emission Color'])
    pb.inputs['Emission Strength'].default_value = 3.0
ob.data.materials.clear()
ob.data.materials.append(fm)
ob.data.uv_layers.remove(ob.data.uv_layers['UVorig'])
bpy.data.materials.remove(mat)
used = {n.image.name for n in fn.nodes if n.type == 'TEX_IMAGE' and n.image}
for im in list(bpy.data.images):
    if im.name not in used:
        bpy.data.images.remove(im)
for m in list(bpy.data.materials):
    if m.users == 0:
        bpy.data.materials.remove(m)
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=dst)
print('saved', dst, 'faces', len(ob.data.polygons), 'verts', len(ob.data.vertices))
