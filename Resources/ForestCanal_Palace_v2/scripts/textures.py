"""Procedural texture generation for the forest-canal palace environment.
All tileable textures are periodic (FFT noise) so they repeat seamlessly in-game."""
import numpy as np, cv2, math, os, random, sys
import cairocffi as cairo

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'textures')
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(7)
random.seed(7)


def fnoise(n, beta=2.0, seed=0, aniso=(1.0, 1.0)):
    """Periodic fractal noise in [0,1]."""
    r = np.random.default_rng(seed)
    w = r.standard_normal((n, n))
    F = np.fft.fft2(w)
    fy = np.fft.fftfreq(n)[:, None] * aniso[1]
    fx = np.fft.fftfreq(n)[None, :] * aniso[0]
    f = np.sqrt(fx * fx + fy * fy)
    f[0, 0] = 1.0
    F = F / (f ** (beta / 2.0))
    F[0, 0] = 0
    a = np.real(np.fft.ifft2(F))
    a = (a - a.min()) / (a.max() - a.min())
    return a


def save(name, arr):
    arr = np.clip(arr, 0, 255).astype(np.uint8)
    if arr.ndim == 3 and arr.shape[2] == 4:
        cv2.imwrite(os.path.join(OUT, name), cv2.cvtColor(arr, cv2.COLOR_RGBA2BGRA))
    else:
        cv2.imwrite(os.path.join(OUT, name), cv2.cvtColor(arr, cv2.COLOR_RGB2BGR))
    print("saved", name)


def colorize(base_rgb, v, amount):
    base = np.array(base_rgb, dtype=np.float32)[None, None, :]
    return base * (1.0 + amount * (v[..., None] - 0.5))


def block_pattern(n, rows, seed, min_w=0.18, max_w=0.42, groove=3):
    """Returns (mortar_mask 0..1, block_id_tint) periodic block layout."""
    r = random.Random(seed)
    mortar = np.zeros((n, n), np.float32)
    tint = np.zeros((n, n), np.float32)
    rh = n // rows
    for ri in range(rows):
        y0 = ri * rh
        xs = [0.0]
        while xs[-1] < 1.0 - min_w:
            xs.append(xs[-1] + r.uniform(min_w, max_w))
        xs[-1] = 1.0
        off = r.uniform(0, 1)
        for i in range(len(xs) - 1):
            a = int(((xs[i] + off) % 1.0) * n)
            b = int(((xs[i + 1] + off) % 1.0) * n)
            t = r.uniform(-1, 1)
            if a < b:
                tint[y0:y0 + rh, a:b] = t
            else:
                tint[y0:y0 + rh, a:] = t
                tint[y0:y0 + rh, :b] = t
            mortar[y0:y0 + rh, a % n:(a % n) + groove] = 1.0
        mortar[y0:y0 + groove, :] = 1.0
    return mortar, tint


N = 1024
# ---------------------------------------------------------------- stone ashlar (cream limestone)
detail = fnoise(N, 1.2, 1)
mid = fnoise(N, 2.2, 2)
streak = fnoise(N, 2.0, 3, aniso=(1.0, 0.08))
mortar, tint = block_pattern(N, 8, 11)
mortar = cv2.GaussianBlur(mortar, (0, 0), 1.2)
col = colorize((214, 208, 194), detail, 0.12) * (1 + 0.05 * tint[..., None])
col *= (1 - 0.18 * (mid[..., None] - 0.3).clip(0, 1))
col *= (1 - 0.22 * (streak[..., None] - 0.55).clip(0, 1) * 2)
col = col * (1 - 0.45 * mortar[..., None]) + np.array([90, 88, 80]) * 0.0
save("T_Stone_Ashlar.png", col)

# ---------------------------------------------------------------- smooth plaster / stucco
detail = fnoise(N, 1.0, 21)
mid = fnoise(N, 2.4, 22)
streak = fnoise(N, 2.0, 23, aniso=(1.0, 0.06))
col = colorize((224, 220, 210), detail, 0.06)
col *= (1 - 0.12 * mid[..., None])
col *= (1 - 0.30 * ((streak[..., None] - 0.5).clip(0, 1) * 2) ** 1.5)
# faint stone joints
m2, t2 = block_pattern(N, 4, 29, 0.3, 0.5, 2)
col *= (1 - 0.12 * cv2.GaussianBlur(m2, (0, 0), 0.8)[..., None])
save("T_Plaster.png", col)

# ---------------------------------------------------------------- rusticated base stone (darker, mossy)
detail = fnoise(N, 1.3, 31)
moss = fnoise(N, 2.6, 32)
mortar, tint = block_pattern(N, 4, 33, 0.3, 0.55, 10)
groove = cv2.GaussianBlur(mortar, (0, 0), 4.0)
col = colorize((176, 172, 160), detail, 0.2) * (1 + 0.06 * tint[..., None])
col *= (1 - 0.6 * groove[..., None])
mm = ((moss - 0.55) * 4).clip(0, 1)[..., None]
col = col * (1 - mm * 0.6) + np.array([70, 88, 52]) * mm * 0.6
save("T_Stone_Rustic.png", col)

# ---------------------------------------------------------------- copper patina roof
detail = fnoise(N, 1.4, 41)
streak = fnoise(N, 2.0, 42, aniso=(1.0, 0.05))
col = colorize((96, 146, 128), detail, 0.25)
col = col * (1 - 0.35 * streak[..., None]) + np.array([60, 70, 60]) * 0.35 * streak[..., None]
seams = np.zeros((N, N), np.float32)
for i in range(8):
    x = i * N // 8
    seams[:, x:x + 5] = 1
seams = cv2.GaussianBlur(seams, (0, 0), 1.5)
col *= (1 + 0.25 * seams[..., None])
save("T_Copper.png", col)

# ---------------------------------------------------------------- slate roof tiles
detail = fnoise(N, 1.2, 51)
mortar, tint = block_pattern(N, 16, 52, 0.06, 0.1, 3)
col = colorize((92, 96, 104), detail, 0.25) * (1 + 0.12 * tint[..., None])
col *= (1 - 0.55 * cv2.GaussianBlur(mortar, (0, 0), 1.0)[..., None])
save("T_Slate.png", col)

# ---------------------------------------------------------------- paving with moss
detail = fnoise(N, 1.2, 61)
moss = fnoise(N, 2.4, 62)
mortar, tint = block_pattern(N, 6, 63, 0.25, 0.5, 6)
mortar = cv2.GaussianBlur(mortar, (0, 0), 2.0)
col = colorize((168, 164, 152), detail, 0.2) * (1 + 0.08 * tint[..., None])
mm = np.clip(mortar * 1.5 + (moss - 0.6) * 2.5, 0, 1)[..., None]
col = col * (1 - mm) + np.array([58, 78, 40]) * mm
save("T_Paving.png", col)

# ---------------------------------------------------------------- mossy rock
d1 = fnoise(N, 1.6, 71)
d2 = fnoise(N, 2.8, 72)
cr = fnoise(N, 1.0, 73)
col = colorize((120, 118, 110), d1, 0.5)
col *= (1 - 0.4 * (cr[..., None] > 0.62))
mm = ((d2 - 0.45) * 3).clip(0, 1)[..., None]
col = col * (1 - mm * 0.75) + np.array([62, 84, 44]) * mm * 0.75
save("T_Rock.png", col)

# ---------------------------------------------------------------- bark
fib = fnoise(N, 1.8, 81, aniso=(1.0, 0.12))
det = fnoise(N, 1.0, 82)
moss = fnoise(N, 2.6, 83)
col = colorize((92, 80, 68), fib, 0.9) * (0.85 + 0.3 * det[..., None])
mm = ((moss - 0.55) * 3).clip(0, 1)[..., None]
col = col * (1 - mm * 0.7) + np.array([66, 86, 46]) * mm * 0.7
save("T_Bark.png", col)

# ---------------------------------------------------------------- water normal map (tileable)
h = fnoise(N, 2.6, 91) * 0.7 + fnoise(N, 1.6, 92) * 0.3
gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 6
gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 6
nz = np.ones_like(gx)
l = np.sqrt(gx * gx + gy * gy + nz * nz)
nrm = np.stack([(-gx / l) * 0.5 + 0.5, (gy / l) * 0.5 + 0.5, (nz / l) * 0.5 + 0.5], -1) * 255
save("T_Water_N.png", nrm)

# ---------------------------------------------------------------- window (dark glass, white mullions) 512
W = 512
glass = fnoise(W, 2.0, 101)
col = np.zeros((W, W, 3), np.float32)
grad = np.linspace(1.0, 0.6, W)[:, None]
col[:] = np.array([38, 44, 50]) * (0.7 + 0.6 * glass[..., None]) * grad[..., None]
# reflections diagonal
yy, xx = np.mgrid[0:W, 0:W]
refl = (np.sin((xx + yy) * 0.02) * 0.5 + 0.5) ** 6
col += refl[..., None] * np.array([40, 45, 50])
fr = np.zeros((W, W), np.float32)
t = 14
fr[:t, :] = 1; fr[-t:, :] = 1; fr[:, :t] = 1; fr[:, -t:] = 1
for i in range(1, 3):
    x = i * W // 3
    fr[:, x - 4:x + 4] = 1
for i in range(1, 5):
    y = i * W // 5
    fr[y - 4:y + 4, :] = 1
col = col * (1 - fr[..., None]) + np.array([226, 224, 218]) * fr[..., None]
save("T_Window.png", col)


# ---------------------------------------------------------------- foliage atlas 2048 RGBA, four quadrants
Q = 1024
surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 2 * Q, 2 * Q)
ctx = cairo.Context(surf)


def leaf(ctx, x, y, ang, L, Wd, rgb, vein=True):
    ctx.save()
    ctx.translate(x, y)
    ctx.rotate(ang)
    ctx.move_to(0, 0)
    ctx.curve_to(L * 0.25, -Wd, L * 0.75, -Wd * 0.8, L, 0)
    ctx.curve_to(L * 0.75, Wd * 0.8, L * 0.25, Wd, 0, 0)
    ctx.close_path()
    g = cairo.LinearGradient(0, -Wd, 0, Wd)
    r, gg, b = rgb
    g.add_color_stop_rgba(0, min(1, r * 1.25), min(1, gg * 1.25), min(1, b * 1.25), 1)
    g.add_color_stop_rgba(1, r * 0.7, gg * 0.7, b * 0.7, 1)
    ctx.set_source(g)
    ctx.fill()
    if vein:
        ctx.move_to(0, 0)
        ctx.line_to(L * 0.92, 0)
        ctx.set_source_rgba(r * 0.55, gg * 0.6, b * 0.5, 0.8)
        ctx.set_line_width(max(1.0, Wd * 0.08))
        ctx.stroke()
    ctx.restore()


def green(dark=0.0):
    h = random.uniform(-0.04, 0.05)
    v = random.uniform(0.28, 0.62) * (1 - dark)
    return (v * (0.55 + h), v * (0.95 + h * 0.5), v * (0.35 + h))


# Q0 broadleaf cluster (top-left)
ox, oy = 0, 0
ctx.save(); ctx.rectangle(ox, oy, Q, Q); ctx.clip()
cx, cy = ox + Q / 2, oy + Q / 2
for layer in range(3):
    n = [380, 300, 200][layer]
    for i in range(n):
        a = random.uniform(0, 2 * math.pi)
        rr = Q * 0.43 * (random.random() ** 0.7) * (1.0 - 0.12 * layer)
        x = cx + math.cos(a) * rr
        y = cy + math.sin(a) * rr * 0.85
        ang = math.atan2(y - cy, x - cx) + random.uniform(-0.9, 0.9)
        L = random.uniform(55, 95)
        leaf(ctx, x, y, ang, L, L * random.uniform(0.28, 0.4), green(dark=0.45 - layer * 0.22))

ctx.restore()
# Q1 bipinnate mimosa / albizia spray (top-right): feathery foliage like the reference trees
ox, oy = Q, 0
ctx.save(); ctx.rectangle(ox, oy, Q, Q); ctx.clip()
def pinna(ctx, x, y, ang, length, leaflet, dark):
    n = int(length / (leaflet * 0.55))
    ctx.set_source_rgba(0.24, 0.30, 0.14, 1)
    ctx.set_line_width(1.6)
    ctx.move_to(x, y)
    ctx.line_to(x + math.cos(ang) * length, y + math.sin(ang) * length)
    ctx.stroke()
    for k in range(1, n):
        t = k / n
        px, py = x + math.cos(ang) * length * t, y + math.sin(ang) * length * t
        L = leaflet * (1 - 0.35 * t)
        for side in (-1, 1):
            leaf(ctx, px, py, ang + side * 1.25, L, L * 0.32, green(dark=dark), vein=False)
for f in range(4):
    bx, by = ox + Q * 0.5 + (f - 1.5) * 40, oy + Q * 0.97
    ang0 = -math.pi / 2 + (f - 1.5) * 0.22
    length = Q * random.uniform(0.75, 0.9)
    pts = []
    for s_ in range(50):
        t = s_ / 49
        a_ = ang0 + (f - 1.5) * 0.25 * t * t
        if s_ == 0:
            pts.append((bx, by, a_))
        else:
            px, py, _ = pts[-1]
            pts.append((px + math.cos(a_) * length / 49, py + math.sin(a_) * length / 49, a_))
    ctx.set_source_rgba(0.26, 0.28, 0.16, 1)
    ctx.set_line_width(4)
    ctx.move_to(pts[0][0], pts[0][1])
    for p in pts[1:]:
        ctx.line_to(p[0], p[1])
    ctx.stroke()
    for s_ in range(6, 50, 3):
        px, py, a_ = pts[s_]
        t = s_ / 49
        plen = Q * 0.2 * (1 - 0.55 * t) + 20
        for side in (-1, 1):
            pinna(ctx, px, py, a_ + side * 0.95, plen, 26 * (1 - 0.3 * t), dark=0.05 + 0.25 * random.random())
ctx.restore()
# Q2 flowering bush (bottom-left): leaves + orange / yellow flowers
ox, oy = 0, Q
ctx.save(); ctx.rectangle(ox, oy, Q, Q); ctx.clip()
cx, cy = ox + Q / 2, oy + Q / 2
for layer in range(3):
    for i in range([240, 200, 140][layer]):
        a = random.uniform(0, 2 * math.pi)
        rr = Q * 0.42 * math.sqrt(random.random())
        x = cx + math.cos(a) * rr
        y = cy + math.sin(a) * rr * 0.85
        L = random.uniform(45, 80)
        leaf(ctx, x, y, random.uniform(0, 6.28), L, L * 0.35, green(dark=0.4 - layer * 0.2))
for i in range(70):
    a = random.uniform(0, 2 * math.pi)
    rr = Q * 0.38 * math.sqrt(random.random())
    x = cx + math.cos(a) * rr
    y = cy + math.sin(a) * rr * 0.85
    R = random.uniform(16, 30)
    base = random.choice([(0.95, 0.55, 0.12), (0.98, 0.70, 0.18), (0.90, 0.42, 0.10)])
    for p in range(12):
        pa = p * math.pi / 6 + random.uniform(-0.1, 0.1)
        ctx.save()
        ctx.translate(x, y)
        ctx.rotate(pa)
        ctx.scale(R, R * 0.45)
        ctx.arc(0.6, 0, 0.6, 0, 2 * math.pi)
        ctx.restore()
        k = random.uniform(0.8, 1.0)
        ctx.set_source_rgba(base[0] * k, base[1] * k, base[2] * k, 1)
        ctx.fill()
    ctx.arc(x, y, R * 0.3, 0, 2 * math.pi)
    ctx.set_source_rgba(0.55, 0.25, 0.05, 1)
    ctx.fill()

ctx.restore()
# Q3 hanging ivy strands (bottom-right)
ox, oy = Q, Q
ctx.save(); ctx.rectangle(ox, oy, Q, Q); ctx.clip()
for s in range(14):
    x0 = ox + 40 + s * (Q - 80) / 13 + random.uniform(-20, 20)
    length = Q * random.uniform(0.55, 0.98)
    pts = []
    for k in range(80):
        t = k / 79
        pts.append((x0 + math.sin(t * 6 + s) * 14, oy + 4 + length * t))
    ctx.set_source_rgba(0.28, 0.30, 0.16, 1)
    ctx.set_line_width(3)
    ctx.move_to(*pts[0])
    for p in pts[1:]:
        ctx.line_to(*p)
    ctx.stroke()
    for k in range(0, 80, 3):
        px, py = pts[k]
        t = k / 79
        for side in (-1, 1):
            if random.random() < 0.85 - t * 0.3:
                L = random.uniform(22, 40) * (1 - 0.3 * t)
                leaf(ctx, px, py, math.pi / 2 + side * random.uniform(0.6, 1.3), L, L * 0.55, green(dark=0.15))
# thick top band so strands start from a mass
for i in range(160):
    x = ox + random.uniform(10, Q - 10)
    y = oy + random.uniform(0, 110)
    leaf(ctx, x, y, random.uniform(0, 6.28), random.uniform(30, 55), 16, green(dark=0.25))

ctx.restore()
surf.flush()
buf = np.frombuffer(surf.get_data(), np.uint8).reshape(2 * Q, 2 * Q, 4).copy()
# cairo is premultiplied BGRA -> straight RGBA
a = buf[..., 3:4].astype(np.float32) / 255.0
rgb = buf[..., :3].astype(np.float32)
rgb = np.where(a > 0, rgb / np.maximum(a, 1e-4), 0)
rgba = np.concatenate([rgb[..., ::-1], a * 255], -1)
# bleed colour into transparent pixels to avoid dark fringes with mipmaps
mask = (a[..., 0] > 0.02).astype(np.uint8)
col = rgba[..., :3].astype(np.float32)
dil = col.copy()
for _ in range(6):
    blurred = cv2.blur(dil * mask[..., None], (9, 9))
    wsum = cv2.blur(mask.astype(np.float32), (9, 9))
    fill = blurred / np.maximum(wsum[..., None], 1e-4)
    dil = np.where(mask[..., None] > 0, dil, fill)
    mask = np.maximum(mask, (wsum > 0).astype(np.uint8))
rgba[..., :3] = dil
save("T_Foliage_Atlas.png", rgba)
print("done")
