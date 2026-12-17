"""Architectural components. Facade frame convention:
   x = along the facade, y = depth INTO the building (facade plane y=0, outward = -y), z = up."""
import math
import numpy as np
from meshlib import *

PI = math.pi
SILLS = []   # world-space window sill anchors for planters / ivy

# ============================================================ templates
def _baluster(mb, h=0.72):
    prof = [(0.0, 0.0), (0.085, 0.0), (0.085, 0.05), (0.055, 0.1), (0.1, 0.3), (0.058, 0.52),
            (0.04, 0.6), (0.07, 0.66), (0.07, h), (0.0, h)]
    mb.lathe(prof, 6, STONE, smooth=True)


def _column(mb):
    # unit height column, radius 0.055 (classical proportions ~1:9)
    r = 0.055
    mb.box(-r * 1.45, -r * 1.45, 0, r * 1.45, r * 1.45, 0.035, STONE)
    mb.lathe([(r * 1.35, 0.035), (r * 1.38, 0.05), (r * 1.15, 0.07), (r * 1.05, 0.08)], 12, STONE)
    prof = [(r * 1.05, 0.08), (r * 1.0, 0.25), (r * 0.97, 0.5), (r * 0.88, 0.85), (r * 0.9, 0.86),
            (r * 1.1, 0.9), (r * 1.3, 0.94)]
    mb.lathe(prof, 12, STONE)
    mb.box(-r * 1.45, -r * 1.45, 0.94, r * 1.45, r * 1.45, 1.0, STONE)


def _corbel(mb):
    # scroll bracket, protrudes toward -y, width 0.35 along x; height 1.4
    prof = [(0, 0), (-0.12, 0.05), (-0.2, 0.2), (-0.25, 0.45), (-0.4, 0.75), (-0.62, 1.0), (-0.85, 1.22),
            (-0.9, 1.4), (0, 1.4)]
    w = 0.18
    P = []
    for (y, z) in prof:
        P.append((-w, y, z))
    for (y, z) in prof:
        P.append((w, y, z))
    b = mb.add_verts(P)
    n = len(prof)
    mb.face([b + i for i in range(n)][::-1], STONE)          # -x side
    mb.face([b + n + i for i in range(n)], STONE)            # +x side
    for i in range(n - 1):
        mb.face([b + i, b + i + 1, b + n + i + 1, b + n + i], STONE)


def _urn(mb):
    prof = [(0, 0), (0.16, 0), (0.16, 0.08), (0.08, 0.14), (0.08, 0.2), (0.2, 0.32), (0.24, 0.45), (0.16, 0.62),
            (0.1, 0.66), (0.12, 0.72), (0.04, 0.82), (0.05, 0.9), (0, 0.96)]
    mb.lathe(prof, 8, STONE)


def _obelisk(mb):
    mb.box(-0.2, -0.2, 0, 0.2, 0.2, 0.25, STONE)
    P = [(-0.13, -0.13, 0.25), (0.13, -0.13, 0.25), (0.13, 0.13, 0.25), (-0.13, 0.13, 0.25), (0, 0, 1.4)]
    b = mb.add_verts(P)
    for f in ([0, 1, 4], [1, 2, 4], [2, 3, 4], [3, 0, 4]):
        mb.face([b + i for i in f], STONE)


T_BAL = make_template(_baluster)
T_COL = make_template(_column)
T_CORBEL = make_template(_corbel)
T_URN = make_template(_urn)
T_OBELISK = make_template(_obelisk)


# ============================================================ generic pieces
def wall(mb, x0, x1, z0, z1, mat, y=0.0):
    mb.face([mb.add_verts([(x0, y, z0)]), mb.add_verts([(x1, y, z0)]), mb.add_verts([(x1, y, z1)]),
             mb.add_verts([(x0, y, z1)])], mat)


def arc_pts(cx, zs, r, n, a0=PI, a1=0.0):
    return [(cx + r * math.cos(a0 + (a1 - a0) * k / n), zs + r * math.sin(a0 + (a1 - a0) * k / n)) for k in range(n + 1)]


def arch_ring(mb, cx, zs, r_in, r_out, y0, y1, mat, n=10):
    """Archivolt ring (semicircle) between radii, from y0 (front, outward) to y1."""
    A = arc_pts(cx, zs, r_in, n)
    B = arc_pts(cx, zs, r_out, n)
    for k in range(n):
        # front face (normal -y)
        mb.poly([(A[k][0], y0, A[k][1]), (B[k][0], y0, B[k][1]), (B[k + 1][0], y0, B[k + 1][1]),
                 (A[k + 1][0], y0, A[k + 1][1])], mat, toward=(cx, y0 - 1, zs))
        # outer
        mb.poly([(B[k][0], y0, B[k][1]), (B[k + 1][0], y0, B[k + 1][1]), (B[k + 1][0], y1, B[k + 1][1]),
                 (B[k][0], y1, B[k][1])], mat, toward=(cx + (B[k][0] - cx) * 2, (y0 + y1) / 2, zs + (B[k][1] - zs) * 2))
        # inner
        mb.poly([(A[k][0], y0, A[k][1]), (A[k + 1][0], y0, A[k + 1][1]), (A[k + 1][0], y1, A[k + 1][1]),
                 (A[k][0], y1, A[k][1])], mat, toward=(cx, (y0 + y1) / 2, zs))


def glass_rect(mb, cx, z0, w, h, y=-0.02):
    mb.poly([(cx - w / 2, y, z0), (cx + w / 2, y, z0), (cx + w / 2, y, z0 + h), (cx - w / 2, y, z0 + h)], WINDOW,
            uv=[(0, 0), (1, 0), (1, 1), (0, 1)])


def glass_arch(mb, cx, z0, w, h, y=-0.02, n=8, mat=WINDOW):
    zs = z0 + h - w / 2
    pts = [(cx - w / 2, z0), (cx + w / 2, z0)] + arc_pts(cx, zs, w / 2, n, 0.0, PI)
    P = [(x, y, z) for x, z in pts]
    uv = [((x - (cx - w / 2)) / w, (z - z0) / h) for x, z in pts]
    mb.poly(P, mat, uv=uv, toward=(cx, y - 1, z0 + h / 2))


def hood(mb, cx, ztop, w, kind, mat=STONE, depth=0.34):
    if kind == 'none':
        return
    mb.box(cx - w / 2 - 0.3, -depth, ztop, cx + w / 2 + 0.3, 0, ztop + 0.2, mat, skip=('+y',))
    z = ztop + 0.2
    if kind == 'tri':
        x0, x1 = cx - w / 2 - 0.32, cx + w / 2 + 0.32
        zt = z + 0.18 + w * 0.22
        Pf = [(x0, -depth, z), (x1, -depth, z), (cx, -depth, zt)]
        mb.poly(Pf, mat, toward=(cx, -5, z))
        mb.poly([(x0, -depth, z), (cx, -depth, zt), (cx, 0, zt), (x0, 0, z)], mat, toward=(x0 - 1, -0.1, zt + 2))
        mb.poly([(x1, -depth, z), (x1, 0, z), (cx, 0, zt), (cx, -depth, zt)], mat, toward=(x1 + 1, -0.1, zt + 2))
    elif kind == 'seg':
        r = w / 2 + 0.35
        rise = 0.45
        R = (r * r + rise * rise) / (2 * rise)
        zc = z + rise - R
        a0 = math.asin(r / R)
        n = 8
        outer = []
        inner = []
        for k in range(n + 1):
            a = -a0 + 2 * a0 * k / n
            outer.append((cx + math.sin(a) * R, zc + math.cos(a) * R))
            inner.append((cx + math.sin(a) * (R - 0.22), zc + math.cos(a) * (R - 0.22)))
        for k in range(n):
            mb.poly([(inner[k][0], -depth, max(inner[k][1], z)), (inner[k + 1][0], -depth, max(inner[k + 1][1], z)),
                     (outer[k + 1][0], -depth, outer[k + 1][1]), (outer[k][0], -depth, outer[k][1])], mat,
                    toward=(cx, -5, z))
            mb.poly([(outer[k][0], -depth, outer[k][1]), (outer[k + 1][0], -depth, outer[k + 1][1]),
                     (outer[k + 1][0], 0, outer[k + 1][1]), (outer[k][0], 0, outer[k][1])], mat,
                    toward=(cx, -0.2, zc + R * 3))
        # tympanum infill
        pts = [(cx - r, z), (cx + r, z)] + [(p[0], max(p[1], z)) for p in inner[::-1]]
        mb.poly([(x, -depth * 0.5, zz) for x, zz in pts], mat, toward=(cx, -5, z))
    elif kind == 'flat':
        mb.box(cx - w / 2 - 0.4, -depth - 0.08, z, cx + w / 2 + 0.4, 0, z + 0.14, mat, skip=('+y',))


def window(mb, cx, z0, w, h, kind='rect', hoodk='flat', mat=STONE, frame=0.13, depth=0.15, sill=True,
           keystone=False, balcony=False, shutters=False):
    if kind == 'arch':
        zs = z0 + h - w / 2
        glass_arch(mb, cx, z0, w, h)
        mb.box(cx - w / 2 - frame, -depth, z0, cx - w / 2, 0, zs, mat, skip=('+y',))
        mb.box(cx + w / 2, -depth, z0, cx + w / 2 + frame, 0, zs, mat, skip=('+y',))
        arch_ring(mb, cx, zs, w / 2, w / 2 + frame, -depth, 0, mat, n=8)
        if keystone:
            mb.box(cx - 0.14, -depth - 0.06, zs + w / 2 - 0.05, cx + 0.14, 0, zs + w / 2 + frame + 0.16, mat, skip=('+y',))
        top = zs + w / 2 + frame
    else:
        glass_rect(mb, cx, z0, w, h)
        mb.box(cx - w / 2 - frame, -depth, z0, cx - w / 2, 0, z0 + h, mat, skip=('+y',))
        mb.box(cx + w / 2, -depth, z0, cx + w / 2 + frame, 0, z0 + h, mat, skip=('+y',))
        mb.box(cx - w / 2 - frame, -depth, z0 + h, cx + w / 2 + frame, 0, z0 + h + frame, mat, skip=('+y',))
        if keystone:
            mb.box(cx - 0.13, -depth - 0.05, z0 + h - 0.1, cx + 0.13, 0, z0 + h + frame + 0.08, mat, skip=('+y',))
        top = z0 + h + frame
        hood(mb, cx, top, w, hoodk, mat)
    if sill:
        mb.box(cx - w / 2 - 0.22, -0.26, z0 - 0.12, cx + w / 2 + 0.22, 0, z0, mat, skip=('+y',))
        SILLS.append((mb.world((cx, -0.2, z0)), mb.wdir((0, -1.0, 0)), w))
    if balcony:
        bw = w + 1.4
        mb.box(cx - bw / 2, -1.05, z0 - 0.28, cx + bw / 2, 0, z0 - 0.08, mat, skip=('+y',))
        for xx in (cx - bw / 2 + 0.3, cx + bw / 2 - 0.3):
            mb.instance(T_CORBEL, trans(xx, 0, z0 - 1.25) @ scale(0.8, 0.8, 0.8))
        balustrade(mb, cx - bw / 2 + 0.15, -0.9, cx + bw / 2 - 0.15, -0.9, z0 - 0.08, 0.9, posts=False)
        balustrade(mb, cx - bw / 2 + 0.15, -0.9, cx - bw / 2 + 0.15, 0, z0 - 0.08, 0.9, posts=False)
        balustrade(mb, cx + bw / 2 - 0.15, -0.9, cx + bw / 2 - 0.15, 0, z0 - 0.08, 0.9, posts=False)
    return top


def balustrade(mb, x0, y0, x1, y1, z, h=1.0, spacing=0.3, post_every=3.2, mat=STONE, posts=True, urns=False):
    L = math.hypot(x1 - x0, y1 - y0)
    if L < 0.3:
        return
    a = math.atan2(y1 - y0, x1 - x0)
    mb.push(trans(x0, y0, z) @ rotz(a))
    mb.box(0, -0.17, 0, L, 0.17, 0.16, mat)
    mb.box(-0.02, -0.19, h - 0.15, L + 0.02, 0.19, h, mat)
    npost = max(1, int(round(L / post_every))) if posts else 1
    pts = [L * i / npost for i in range(npost + 1)] if posts else []
    for p in pts:
        mb.box(p - 0.21, -0.21, 0.16, p + 0.21, 0.21, h - 0.15, mat, skip=('-z', '+z'))
        if urns:
            mb.instance(T_URN, trans(p, 0, h) @ scale(1.0, 1.0, 1.0))
    segs = [(0, L)] if not posts else [(pts[i] + 0.21, pts[i + 1] - 0.21) for i in range(npost)]
    bh = (h - 0.31) / 0.72
    for s0, s1 in segs:
        n = max(1, int((s1 - s0) / spacing))
        for i in range(n):
            xx = s0 + (i + 0.5) * (s1 - s0) / n
            mb.instance(T_BAL, trans(xx, 0, 0.16) @ scale(1, 1, bh))
    mb.pop()
    return L


def arch_hole_wall(mb, x0, x1, z0, z1, ax, aw, az, ah, mat, depth=1.5, back=DARK, reveal=None, n=10,
                   ring=True, keystone=True, ring_mat=STONE):
    """Wall rectangle x0..x1, z0..z1 at y=0 with a round-arched opening, reveals, and a dark back."""
    reveal = reveal if reveal is not None else mat
    o0, o1 = ax - aw / 2, ax + aw / 2
    zs = az + ah - aw / 2
    r = aw / 2
    if o0 > x0 + 1e-4:
        mb.poly([(x0, 0, z0), (o0, 0, z0), (o0, 0, z1), (x0, 0, z1)], mat)
    if x1 > o1 + 1e-4:
        mb.poly([(o1, 0, z0), (x1, 0, z0), (x1, 0, z1), (o1, 0, z1)], mat)
    if az > z0 + 1e-4:
        mb.poly([(o0, 0, z0), (o1, 0, z0), (o1, 0, az), (o0, 0, az)], mat)
    A = arc_pts(ax, zs, r, n)
    if z1 > zs + r - 1e-4:
        for k in range(n):
            mb.poly([(A[k][0], 0, A[k][1]), (A[k + 1][0], 0, A[k + 1][1]), (A[k + 1][0], 0, z1), (A[k][0], 0, z1)], mat,
                    toward=(ax, -5, z1))
    # reveals
    mb.poly([(o0, 0, az), (o0, depth, az), (o0, depth, zs), (o0, 0, zs)], reveal, toward=(ax, depth / 2, zs))
    mb.poly([(o1, 0, az), (o1, depth, az), (o1, depth, zs), (o1, 0, zs)], reveal, toward=(ax, depth / 2, zs))
    for k in range(n):
        mb.poly([(A[k][0], 0, A[k][1]), (A[k + 1][0], 0, A[k + 1][1]), (A[k + 1][0], depth, A[k + 1][1]),
                 (A[k][0], depth, A[k][1])], reveal, toward=(ax, depth / 2, zs))
    if az > z0 + 1e-4:
        mb.poly([(o0, 0, az), (o1, 0, az), (o1, depth, az), (o0, depth, az)], reveal, toward=(ax, depth / 2, az + 3))
    # back
    if back is not None:
        pts = [(o0, az), (o1, az)] + arc_pts(ax, zs, r, n, 0.0, PI)
        mb.poly([(x, depth, z) for x, z in pts], back, toward=(ax, 0, zs))
    if ring:
        arch_ring(mb, ax, zs, r, r + 0.28, -0.12, 0, ring_mat, n=n)
        mb.box(o0 - 0.3, -0.14, zs - 0.18, o0 + 0.02, 0, zs, ring_mat, skip=('+y',))
        mb.box(o1 - 0.02, -0.14, zs - 0.18, o1 + 0.3, 0, zs, ring_mat, skip=('+y',))
        if keystone:
            mb.box(ax - 0.2, -0.22, zs + r - 0.08, ax + 0.2, 0, zs + r + 0.52, ring_mat, skip=('+y',))


def column(mb, x, y, z, h, mat=STONE):
    mb.instance(T_COL, trans(x, y, z) @ scale(h, h, h))


def corbel(mb, x, z, s=1.0):
    mb.instance(T_CORBEL, trans(x, 0, z) @ scale(s, s, s))


def pediment(mb, x0, x1, z, rise, mat=STONE, tymp=PLASTER, depth=0.55, y=0.0):
    cx = (x0 + x1) / 2
    zt = z + rise
    mb.box(x0 - 0.2, y - depth, z - 0.3, x1 + 0.2, y + 0.2, z, mat, skip=('+y',))
    mb.poly([(x0 + 0.3, y - 0.05, z), (x1 - 0.3, y - 0.05, z), (cx, y - 0.05, zt - 0.3)], tymp, toward=(cx, -9, z))
    L = math.hypot(cx - x0, rise)
    a = math.atan2(rise, cx - x0)
    for side in (-1, 1):
        if side < 0:
            M = trans(x0 - 0.2, y, z - 0.02) @ roty(-a)
        else:
            M = trans(x1 + 0.2, y, z - 0.02) @ roty(PI + a) @ rotz(0)
        mb.push(M)
        if side < 0:
            mb.box(0, -depth, 0, L + 0.25, 0.2, 0.32, mat, skip=('+y',))
        else:
            mb.box(0, -depth, -0.32, L + 0.25, 0.2, 0, mat, skip=('+y',))
        mb.pop()
    # back slopes (roof)
    return zt


def dome(mb, cx, cy, z, r, mat=COPPER, n=16, ribs=True, lantern=True, prof='round', rib_mat=STONE, height=1.0):
    pr = []
    for k in range(10):
        t = k / 9 * PI / 2
        if prof == 'onion':
            rr = r * (math.cos(t) * (1 + 0.25 * math.sin(t * 2)))
        else:
            rr = r * math.cos(t)
        pr.append((rr if k < 9 else 0.0, r * math.sin(t) * 1.05 * height))
    mb.lathe([(r + 0.15, -0.05)] + pr, n, mat, cx, cy, z)
    if ribs:
        for i in range(n // 2):
            a = 2 * PI * i / (n // 2)
            P = [(cx + math.cos(a) * (pr[k][0] + 0.04), cy + math.sin(a) * (pr[k][0] + 0.04), z + pr[k][1]) for k in range(9)]
            mb.tube(P, [0.09 * r / 3] * 9, 4, rib_mat, cap=False)
    top = z + r * 1.05 * height
    if lantern:
        lr = r * 0.2
        mb.cyl(cx, cy, top - 0.1, top + lr * 1.6, lr, lr, 8, STONE, cap_top=False)
        for i in range(6):
            a = 2 * PI * i / 6
            mb.box(cx + math.cos(a) * lr * 1.05 - 0.05, cy + math.sin(a) * lr * 1.05 - 0.05, top,
                   cx + math.cos(a) * lr * 1.05 + 0.05, cy + math.sin(a) * lr * 1.05 + 0.05, top + lr * 1.6, STONE)
        mb.lathe([(lr * 1.25, 0), (lr * 1.25, 0.12), (lr * 1.1, 0.14)] + [(lr * 1.1 * math.cos(t * PI / 2), 0.14 + lr * math.sin(t * PI / 2)) for t in (0.33, 0.66)] + [(0, 0.14 + lr)],
                 8, mat, cx, cy, top + lr * 1.6)
        mb.cyl(cx, cy, top + lr * 2.7, top + lr * 2.7 + 1.0, 0.06, 0.01, 6, STONE)
        top += lr * 2.7 + 1.0
    return top


def drum(mb, cx, cy, z, r, h, n=16, windows=True, mat=STONE):
    mb.cyl(cx, cy, z, z + h, r, r, n, mat, cap_top=False, smooth=True)
    mb.lathe([(r, z + h), (r + 0.35, z + h + 0.05), (r + 0.35, z + h + 0.3), (r, z + h + 0.3)], n, mat, cx, cy, 0, smooth=False)
    mb.lathe([(r, z - 0.05), (r + 0.2, z), (r + 0.2, z + 0.2), (r, z + 0.25)], n, mat, cx, cy, 0, smooth=False)
    if windows:
        nw = max(4, int(2 * PI * r / 2.2))
        for i in range(nw):
            a = 2 * PI * (i + 0.5) / nw
            mb.push(trans(cx + math.cos(a) * r, cy + math.sin(a) * r, z) @ rotz(a + PI / 2))
            ww = min(0.9, r * 0.45)
            window(mb, 0, h * 0.25, ww, h * 0.55, kind='arch', mat=mat, sill=False, depth=0.12)
            mb.box(-ww / 2 - 0.55, -0.12, 0.2, -ww / 2 - 0.3, 0.05, h - 0.1, mat, skip=('+y',))
            mb.pop()
    return z + h + 0.3


def rotunda(mb, cx, cy, z, R, col_h, ncol=8, cella=False, drum_h=0.0, dome_mat=STONE, dome_r=None, n=20):
    # stepped plinth
    for i, (rr, hh) in enumerate([(R + 1.0, 0.2), (R + 0.7, 0.2), (R + 0.4, 0.2)]):
        mb.cyl(cx, cy, z + i * 0.2, z + (i + 1) * 0.2, rr, rr, n, STONE, cap_top=True, smooth=False)
    zf = z + 0.6
    for i in range(ncol):
        a = 2 * PI * (i + 0.5) / ncol
        column(mb, cx + math.cos(a) * R, cy + math.sin(a) * R, zf, col_h)
    if cella:
        mb.cyl(cx, cy, zf, zf + col_h, R - 1.1, R - 1.1, n, PLASTER, cap_top=False)
        for i in range(ncol):
            a = 2 * PI * i / ncol
            mb.push(trans(cx + math.cos(a) * (R - 1.1), cy + math.sin(a) * (R - 1.1), zf) @ rotz(a + PI / 2))
            window(mb, 0, col_h * 0.18, 0.8, col_h * 0.55, kind='arch', sill=True, depth=0.1)
            mb.pop()
    ze = zf + col_h
    # entablature ring (closed annulus profile, CCW)
    mb.lathe([(R - 0.45, ze), (R + 0.45, ze), (R + 0.45, ze + 0.45), (R + 0.65, ze + 0.6), (R + 0.65, ze + 0.85),
              (R - 0.45, ze + 0.85), (R - 0.45, ze)], n, STONE, cx, cy, 0, smooth=False)
    # ceiling disk seen from below
    mb.lathe([(0, ze + 0.0), (R - 0.45, ze + 0.0)], n, PLASTER, cx, cy, 0, smooth=False)
    zt = ze + 0.85
    dr = dome_r if dome_r else R + 0.1
    if drum_h > 0:
        zt = drum(mb, cx, cy, zt, dr, drum_h, n=n)
    # balustrade ring on entablature
    nb = int(2 * PI * (R + 0.3) / 0.32)
    for i in range(nb):
        a = 2 * PI * i / nb
        if drum_h > 0:
            mb.instance(T_BAL, trans(cx + math.cos(a) * (R + 0.35), cy + math.sin(a) * (R + 0.35), ze + 0.85) @ scale(1, 1, 0.8))
    return dome(mb, cx, cy, zt, dr, mat=dome_mat, n=n, rib_mat=STONE)


def stairs(mb, x, y, z0, z1, width, ang, mat=STONE, rail=True, cheek=True):
    """Straight flight going along +x of the rotated frame, centred on y."""
    rise = 0.18
    run = 0.32
    n = max(1, int(math.ceil((z1 - z0) / rise)))
    rise = (z1 - z0) / n
    L = n * run
    mb.push(trans(x, y, z0) @ rotz(ang))
    w2 = width / 2
    for i in range(n):
        xa = i * run
        za = i * rise
        mb.poly([(xa, -w2, za), (xa, w2, za), (xa, w2, za + rise), (xa, -w2, za + rise)], mat, toward=(xa - 1, 0, za))
        mb.poly([(xa, -w2, za + rise), (xa, w2, za + rise), (xa + run, w2, za + rise), (xa + run, -w2, za + rise)], PAVING if i % 1 == 0 else mat, toward=(xa, 0, za + 5))
    if cheek:
        for s in (-1, 1):
            yy = s * (w2 + 0.18)
            # cheek wall as sloped slab
            P = [(-0.3, yy - 0.18, -0.4), (L, yy - 0.18, -0.4), (L, yy - 0.18, z1 - z0 + 0.35), (-0.3, yy - 0.18, 0.35)]
            Q = [(p[0], p[1] + 0.36, p[2]) for p in P]
            for side in (P, Q):
                mb.poly(side, mat, toward=(L / 2, yy + (side[0][1] - yy) * 10, (z1 - z0) / 2))
            mb.poly([P[3], P[2], Q[2], Q[3]], mat, toward=(L / 2, yy, z1 + 5))
            # sloped balustrade
            if rail:
                nb = int(L / 0.34)
                for i in range(nb):
                    xx = (i + 0.5) * L / nb
                    zz = xx / L * (z1 - z0) + 0.35
                    mb.instance(T_BAL, trans(xx, yy, zz) @ scale(1, 1, 0.85))
                sl = math.atan2(z1 - z0, L)
                mb.push(trans(0, yy, 0.95) @ roty(-sl))
                mb.box(0, -0.2, 0, math.hypot(L, z1 - z0), 0.2, 0.14, mat)
                mb.pop()
            mb.box(-0.25, yy - 0.25, -0.4, 0.25, yy + 0.25, 1.2, mat)
            mb.instance(T_URN, trans(0, yy, 1.2))
    mb.pop()
    return L


def turret(mb, cx, cy, z0, r, h, roof='cone', n=16, mat=STONE, roof_mat=SLATE, windows=True, crenel=False):
    # battered base
    mb.cyl(cx, cy, z0, z0 + 2.0, r + 0.35, r, n, RUSTIC, cap_top=False)
    mb.cyl(cx, cy, z0 + 2.0, z0 + h, r, r, n, mat, cap_top=False)
    for zz in np.arange(z0 + 4.0, z0 + h - 1, 4.0):
        mb.lathe([(r, zz), (r + 0.18, zz + 0.04), (r + 0.18, zz + 0.22), (r, zz + 0.26)], n, mat, cx, cy, 0, smooth=False)
        if windows:
            for i in range(4):
                a = 2 * PI * (i + 0.5 * (int(zz) % 2)) / 4 + 0.4
                mb.push(trans(cx + math.cos(a) * r, cy + math.sin(a) * r, zz) @ rotz(a + PI / 2))
                window(mb, 0, 1.0, 0.7, 1.9, kind='arch', mat=mat, depth=0.12, keystone=True)
                mb.pop()
    zt = z0 + h
    # corbel ring + projecting parapet (castle element)
    nc = int(2 * PI * r / 0.9)
    for i in range(nc):
        a = 2 * PI * i / nc
        mb.push(trans(cx + math.cos(a) * r, cy + math.sin(a) * r, zt - 1.0) @ rotz(a + PI / 2))
        mb.instance(T_CORBEL, scale(0.6, 0.6, 0.7))
        mb.pop()
    mb.lathe([(r, zt - 0.05), (r + 0.6, zt), (r + 0.6, zt + 1.1), (r + 0.75, zt + 1.15), (r + 0.75, zt + 1.35),
              (r + 0.3, zt + 1.35), (r + 0.3, zt + 0.3), (r * 0.6, zt + 0.3)], n, mat, cx, cy, 0, smooth=False)
    zt += 1.35
    if crenel:
        nm = int(2 * PI * r / 1.1)
        for i in range(0, nm, 2):
            a = 2 * PI * i / nm
            mb.push(trans(cx + math.cos(a) * (r + 0.52), cy + math.sin(a) * (r + 0.52), zt) @ rotz(a + PI / 2))
            mb.box(-0.32, -0.22, 0, 0.32, 0.22, 0.7, mat)
            mb.pop()
    if roof == 'cone':
        mb.lathe([(r + 0.3, zt), (r + 0.95, zt + 0.1), (r + 0.8, zt + 0.4), (0, zt + r * 2.6)], n, roof_mat, cx, cy, 0)
        mb.cyl(cx, cy, zt + r * 2.6 - 0.2, zt + r * 2.6 + 1.6, 0.08, 0.02, 6, STONE)
        return zt + r * 2.6 + 1.6
    elif roof == 'dome':
        return dome(mb, cx, cy, zt - 0.2, r + 0.1, COPPER, n, ribs=True)
    return zt


def belfry(mb, cx, cy, z, w, h, mat=PLASTER, dome_mat=COPPER):
    """Square bell tower with arched openings on four sides, pediments and cupola."""
    for k in range(4):
        a = k * PI / 2
        mb.push(trans(cx, cy, z) @ rotz(a) @ trans(-w / 2, -w / 2, 0))
        arch_hole_wall(mb, 0, w, 0, h, w / 2, w * 0.45, h * 0.18, h * 0.62, mat, depth=0.5, back=None, reveal=mat)
        mb.box(-0.15, -0.15, 0, 0.35, 0.05, h, STONE, skip=('+y',))
        mb.box(w - 0.35, -0.15, 0, w + 0.15, 0.05, h, STONE, skip=('+y',))
        pediment(mb, 0, w, z * 0 + h + 0.3, w * 0.28, STONE, mat, depth=0.35)
        mb.pop()
    # dark interior core so the openings read deep
    mb.box(cx - w / 2 + 0.5, cy - w / 2 + 0.5, z, cx + w / 2 - 0.5, cy + w / 2 - 0.5, z + h, DARK, skip=('-z', '+z'))
    mb.box(cx - w / 2 - 0.25, cy - w / 2 - 0.25, z + h, cx + w / 2 + 0.25, cy + w / 2 + 0.25, z + h + 0.3, STONE)
    for sx in (-1, 1):
        for sy in (-1, 1):
            mb.instance(T_OBELISK, trans(cx + sx * (w / 2 + 0.05), cy + sy * (w / 2 + 0.05), z + h + 0.3) @ scale(1.2, 1.2, 1.4))
    return dome(mb, cx, cy, z + h + 0.3 + w * 0.28 - 0.4, w * 0.34, dome_mat, 12, ribs=False)


def bridge(mb, span, width, z_spring, rise, deck_z, ext=3.0, mat=STONE, parapet='solid', n=14):
    """Segmental arch bridge in local frame: spans along x centred at 0, width along y."""
    s = span / 2
    R = (s * s + rise * rise) / (2 * rise)
    zc = z_spring + rise - R
    a0 = math.asin(s / R)
    xs = []
    for k in range(n + 1):
        a = -a0 + 2 * a0 * k / n
        xs.append((math.sin(a) * R, zc + math.cos(a) * R))
    xs = xs[::-1][::-1]
    xs.sort()
    L = s + ext

    def deck(x):
        return deck_z + 0.35 * (1 - min(1, (x / L) ** 2))

    w2 = width / 2
    for side in (-1, 1):
        yy = side * w2
        tw = (0, yy * 3, 0)
        for k in range(n):
            (xa, za), (xb, zb) = xs[k], xs[k + 1]
            mb.poly([(xa, yy, za), (xb, yy, zb), (xb, yy, deck(xb)), (xa, yy, deck(xa))], mat, toward=tw)
        for (x0, x1) in ((-L, -s), (s, L)):
            mb.poly([(x0, yy, -1.5), (x1, yy, -1.5), (x1, yy, deck(x1)), (x0, yy, deck(x0))], RUSTIC, toward=tw)
    # intrados
    for k in range(n):
        (xa, za), (xb, zb) = xs[k], xs[k + 1]
        mb.poly([(xa, -w2, za), (xb, -w2, zb), (xb, w2, zb), (xa, w2, za)], mat, toward=(0, 0, zc))
    # piers below springing
    for xx in (-s, s):
        mb.poly([(xx, -w2, -1.5), (xx, w2, -1.5), (xx, w2, z_spring), (xx, -w2, z_spring)], RUSTIC, toward=(0, 0, 0))
    # archivolt voussoir band on both faces
    for side in (-1, 1):
        yy = side * w2
        for k in range(n):
            (xa, za), (xb, zb) = xs[k], xs[k + 1]
            ta = math.atan2(za - zc, xa)
            tb = math.atan2(zb - zc, xb)
            pa = (xa + math.cos(ta) * 0.6, za + math.sin(ta) * 0.6)
            pb = (xb + math.cos(tb) * 0.6, zb + math.sin(tb) * 0.6)
            yo = yy + side * 0.1
            mb.poly([(xa, yo, za), (xb, yo, zb), (pb[0], yo, pb[1]), (pa[0], yo, pa[1])], mat, toward=(0, yy * 5, 0))
            mb.poly([(pa[0], yy, pa[1]), (pb[0], yy, pb[1]), (pb[0], yo, pb[1]), (pa[0], yo, pa[1])], mat, toward=(0, yy, zc + R * 3))
            mb.poly([(xa, yy, za), (xb, yy, zb), (xb, yo, zb), (xa, yo, za)], mat, toward=(0, yy, zc))
        mb.box(-0.25, yy - 0.18 * (side < 0), z_spring + rise - 0.1, 0.25, yy + 0.18 * (side > 0), z_spring + rise + 0.9, mat)
    # deck
    m = 12
    for i in range(m):
        xa = -L + 2 * L * i / m
        xb = -L + 2 * L * (i + 1) / m
        mb.poly([(xa, -w2, deck(xa)), (xb, -w2, deck(xb)), (xb, w2, deck(xb)), (xa, w2, deck(xa))], PAVING, toward=(0, 0, 50))
    # parapets
    for side in (-1, 1):
        y0 = side * w2
        y1 = side * (w2 - 0.4)
        for i in range(m):
            xa = -L + 2 * L * i / m
            xb = -L + 2 * L * (i + 1) / m
            za, zb = deck(xa), deck(xb)
            if parapet == 'solid':
                mb.poly([(xa, y0, za), (xb, y0, zb), (xb, y0, zb + 1.05), (xa, y0, za + 1.05)], mat, toward=(0, y0 * 5, 0))
                mb.poly([(xa, y1, za), (xb, y1, zb), (xb, y1, zb + 1.05), (xa, y1, za + 1.05)], mat, toward=(0, 0, 0))
                yc0, yc1 = y0 + side * 0.08, y1 - side * 0.08
                mb.poly([(xa, yc0, za + 1.05), (xb, yc0, zb + 1.05), (xb, yc1, zb + 1.05), (xa, yc1, za + 1.05)], mat, toward=(0, 0, 50))
                mb.poly([(xa, yc0, za + 1.05), (xb, yc0, zb + 1.05), (xb, yc0, zb + 1.2), (xa, yc0, za + 1.2)], mat, toward=(0, y0 * 5, 0))
                mb.poly([(xa, yc1, za + 1.05), (xb, yc1, zb + 1.05), (xb, yc1, zb + 1.2), (xa, yc1, za + 1.2)], mat, toward=(0, 0, 0))
                mb.poly([(xa, yc0, za + 1.2), (xb, yc0, zb + 1.2), (xb, yc1, zb + 1.2), (xa, yc1, za + 1.2)], mat, toward=(0, 0, 50))
        if parapet == 'balustrade':
            balustrade(mb, -L, side * (w2 - 0.2), L, side * (w2 - 0.2), deck_z + 0.2, 1.0)
    # parapet end posts with urns
    for sx in (-1, 1):
        for sy in (-1, 1):
            mb.box(sx * L - 0.35, sy * w2 - 0.35, deck(sx * L), sx * L + 0.35, sy * w2 + 0.35, deck(sx * L) + 1.4, mat)
            mb.instance(T_URN, trans(sx * L, sy * w2, deck(sx * L) + 1.4) @ scale(1.2, 1.2, 1.2))
    return L


def icosphere(subdiv=1):
    t = (1 + 5 ** 0.5) / 2
    V = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    V = [np.array(v, float) / np.linalg.norm(v) for v in V]
    F = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
         (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10),
         (8, 6, 7), (9, 8, 1)]
    for _ in range(subdiv):
        cache = {}
        nf = []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                m = V[a] + V[b]
                V.append(m / np.linalg.norm(m))
                cache[k] = len(V) - 1
            return cache[k]

        for a, b, c in F:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        F = nf
    return np.array(V), F


ICO1 = icosphere(1)
ICO2 = icosphere(2)
ICO3 = icosphere(3)


def rock(mb, cx, cy, cz, sx, sy, sz, seed, mat=ROCK, subdiv=2):
    rng = np.random.default_rng(seed)
    V, F = {1: ICO1, 2: ICO2, 3: ICO3}[subdiv]
    # cheap 3D noise from random sinusoids
    d = np.zeros(len(V))
    for k in range(6):
        f = rng.normal(0, 1, 3) * (1.5 + k)
        ph = rng.uniform(0, 6.28)
        d += np.sin(V @ f + ph) * (0.22 / (1 + k * 0.7))
    P = V * (1 + d)[:, None]
    P[:, 2] = np.where(P[:, 2] < -0.3, -0.3 - (P[:, 2] + 0.3) * 0.2, P[:, 2])
    P = P * np.array([sx, sy, sz]) + np.array([cx, cy, cz])
    b = mb.add_verts(P)
    for f in F:
        mb.face([b + i for i in f], mat, None, True)
