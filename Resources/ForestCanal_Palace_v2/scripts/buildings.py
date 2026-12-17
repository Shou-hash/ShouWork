"""Composite buildings: palaces with castle elements (turrets, belfries, domes), terraces, porticos."""
import math
import numpy as np
from meshlib import *
from archlib import *

ANCHORS = []   # foliage anchor segments in world space


def anchor(mb, kind, p0, p1, out=(0, -1, 0), **kw):
    ANCHORS.append(dict(kind=kind, p0=mb.world(p0), p1=mb.world(p1), out=mb.wdir(out), **kw))


def floor_windows(mb, W, z0, h, nb, kind, hoodk, mat, bal, floor_idx, open_bays=(), wall_mat=None, aw_ovr=None):
    """One floor strip of a facade (facade frame)."""
    wall_mat = wall_mat if wall_mat is not None else mat
    bw = W / nb
    ww = min(1.55, bw * 0.42)
    if kind in ('arcade', 'loggia'):
        for i in range(nb):
            x0, x1 = i * bw, (i + 1) * bw
            cx = (x0 + x1) / 2
            if kind == 'arcade' or i in open_bays:
                aw = aw_ovr if aw_ovr else min(bw * 0.66, 4.2)
                az = z0 if kind == 'arcade' else z0 + 0.25
                ah = h * (0.86 if kind == 'arcade' else 0.9)
                arch_hole_wall(mb, x0, x1, z0, z0 + h, cx, aw, az, ah, wall_mat, depth=2.2 if kind == 'arcade' else 2.8,
                               reveal=PLASTER)
                if kind == 'loggia':
                    balustrade(mb, cx - aw / 2, 0.35, cx + aw / 2, 0.35, az, 1.0, posts=False)
                    anchor(mb, 'rail', (cx - aw / 2, 0.2, az + 1.0), (cx + aw / 2, 0.2, az + 1.0), size=0.7)
            else:
                wall(mb, x0, x1, z0, z0 + h, wall_mat)
                window(mb, cx, z0 + h * 0.18, ww, h * 0.6, 'arch', mat=mat, keystone=True)
        return
    wall(mb, 0, W, z0, z0 + h, wall_mat)
    for i in range(nb):
        cx = (i + 0.5) * bw
        if kind == 'arch_win':
            window(mb, cx, z0 + h * 0.14, ww, h * 0.68, 'arch', mat=mat, keystone=True)
        elif kind == 'rect':
            hk = hoodk if hoodk != 'alt' else ('tri' if i % 2 == 0 else 'seg')
            b = bal == 'all' or (bal == 'center' and abs(i - (nb - 1) / 2) < 0.6) or (bal == 'ends' and i in (0, nb - 1))
            window(mb, cx, z0 + h * 0.2, ww, h * 0.56, 'rect', hk, mat=mat, balcony=b)
            if b:
                anchor(mb, 'balcony', (cx - ww / 2 - 0.5, -0.85, z0 + h * 0.2 - 0.08), (cx + ww / 2 + 0.5, -0.85, z0 + h * 0.2 - 0.08), size=0.55)
        elif kind == 'small':
            window(mb, cx, z0 + h * 0.25, ww * 0.85, h * 0.42, 'rect', 'none', mat=mat)
        elif kind == 'rustic_rect':
            window(mb, cx, z0 + h * 0.22, ww, h * 0.55, 'rect', 'none', mat=STONE, keystone=True)


def facade(mb, W, floors, nb, mat, pilasters=True, quoins=True, rustic_ground=True, string=True, open_bays=()):
    z = 0.0
    for fi, f in enumerate(floors):
        h = f['h']
        kind = f.get('kind', 'rect')
        wm = RUSTIC if (fi == 0 and rustic_ground) else mat
        floor_windows(mb, W, z, h, nb, kind, f.get('hood', 'flat'), STONE, f.get('bal', None), fi,
                      open_bays=f.get('open', open_bays), wall_mat=wm, aw_ovr=f.get('aw'))
        if pilasters and fi > 0 and kind not in ('loggia',):
            for i in range(nb + 1):
                x = i * W / nb
                x = min(max(x, 0.3), W - 0.3)
                mb.box(x - 0.28, -0.15, z, x + 0.28, 0, z + h, STONE, skip=('+y', '-z', '+z'))
        if string and fi < len(floors) - 1:
            mb.box(-0.12, -0.26, z + h - 0.1, W + 0.12, 0, z + h + 0.16, STONE, skip=('+y',))
            anchor(mb, 'ledge', (0, -0.1, z + h + 0.16), (W, -0.1, z + h + 0.16), size=0.35)
        z += h
    if quoins:
        zz = floors[0]['h']
        k = 0
        while zz < z - 0.5:
            w = 0.9 if k % 2 == 0 else 0.55
            for x in (0.0, W):
                if x == 0:
                    mb.box(-0.06, -0.08, zz, w, 0, zz + 0.62, STONE, skip=('+y',))
                else:
                    mb.box(W - w, -0.08, zz, W + 0.06, 0, zz + 0.62, STONE, skip=('+y',))
            zz += 0.7
            k += 1
    return z


def side_frame(mb, W, D, side):
    if side == 'R':
        return trans(W, 0, 0) @ rotz(PI / 2)
    return trans(0, D, 0) @ rotz(-PI / 2)


def mansard(mb, W, D, z, nb, mat=COPPER, dormers=True, h1=3.4, h2=1.6):
    a = [(-0.3, -0.3), (W + 0.3, -0.3), (W + 0.3, D), (-0.3, D)]
    b = [(1.1, 1.0), (W - 1.1, 1.0), (W - 1.1, D), (1.1, D)]
    c = [(2.6, 2.8), (W - 2.6, 2.8), (W - 2.6, D), (2.6, D)]
    for (p, q, zp, zq) in ((a, b, z, z + h1), (b, c, z + h1, z + h1 + h2)):
        # front
        mb.poly([(p[0][0], p[0][1], zp), (p[1][0], p[1][1], zp), (q[1][0], q[1][1], zq), (q[0][0], q[0][1], zq)], mat,
                toward=(W / 2, -10, zp + 5))
        mb.poly([(p[1][0], p[1][1], zp), (p[2][0], p[2][1], zp), (q[2][0], q[2][1], zq), (q[1][0], q[1][1], zq)], mat,
                toward=(W + 10, D / 2, zp + 5))
        mb.poly([(p[3][0], p[3][1], zp), (p[0][0], p[0][1], zp), (q[0][0], q[0][1], zq), (q[3][0], q[3][1], zq)], mat,
                toward=(-10, D / 2, zp + 5))
    mb.poly([(c[0][0], c[0][1], z + h1 + h2), (c[1][0], c[1][1], z + h1 + h2), (c[2][0], c[2][1], z + h1 + h2), (c[3][0], c[3][1], z + h1 + h2)], mat, toward=(W / 2, D / 2, z + 50))
    # ridge cresting
    mb.box(c[0][0] - 0.1, c[0][1] - 0.1, z + h1 + h2, c[1][0] + 0.1, c[0][1] + 0.1, z + h1 + h2 + 0.35, STONE)
    if dormers:
        bw = W / nb
        for i in range(nb):
            cx = (i + 0.5) * bw
            if cx < 1.8 or cx > W - 1.8:
                continue
            mb.box(cx - 0.75, -0.2, z + 0.5, cx + 0.75, 1.6, z + 2.4, STONE, skip=('+y', '-z'))
            mb.push(trans(0, -0.2, 0))
            glass_arch(mb, cx, z + 0.75, 0.9, 1.45)
            mb.pop()
            # small curved hood
            mb.push(trans(cx, 1.6, z + 2.4) @ rotx(PI / 2))
            mb.lathe([(0.9, 0), (0.9, 1.9), (0.0, 1.9)], 8, mat, a0=0, a1=PI, closed=False, sy=0.55)
            mb.pop()
    return z + h1 + h2


def hip_roof(mb, W, D, z, mat=SLATE, rise=None):
    rise = rise or min(W, D) * 0.32
    a = [(-0.5, -0.6), (W + 0.5, -0.6), (W + 0.5, D), (-0.5, D)]
    r = [(min(W / 2, D / 2), min(W / 2, D / 2)), (max(W / 2, W - D / 2), min(W / 2, D / 2))]
    zt = z + rise
    mb.poly([(a[0][0], a[0][1], z), (a[1][0], a[1][1], z), (r[1][0], r[1][1], zt), (r[0][0], r[0][1], zt)], mat, toward=(W / 2, -20, z + 10))
    mb.poly([(a[1][0], a[1][1], z), (a[2][0], a[2][1], z), (r[1][0], D, zt), (r[1][0], r[1][1], zt)], mat, toward=(W + 20, D / 2, z + 10))
    mb.poly([(a[3][0], a[3][1], z), (a[0][0], a[0][1], z), (r[0][0], r[0][1], zt), (r[0][0], D, zt)], mat, toward=(-20, D / 2, z + 10))
    mb.poly([(r[0][0], r[0][1], zt), (r[1][0], r[1][1], zt), (r[1][0], D, zt), (r[0][0], D, zt)], mat, toward=(W / 2, D / 2, zt + 10))
    # underside of eaves
    mb.poly([(-0.5, -0.6, z), (W + 0.5, -0.6, z), (W + 0.5, D, z), (-0.5, D, z)], STONE, toward=(W / 2, D / 2, z - 10))
    return zt


def chateau_roof(mb, W, D, z, nb, mat=SLATE):
    """Steep hipped roof with gabled dormers, chimneys and finials (French chateau style)."""
    rise = min(W, D) * 0.62
    rr = min(W / 2, D / 2) * 0.9
    zt = z + rise
    x0, x1, y0 = -0.5, W + 0.5, -0.6
    rx0, rx1, ry = rr, max(rr + 0.2, W - rr), rr
    mb.poly([(x0, y0, z), (x1, y0, z), (rx1, ry, zt), (rx0, ry, zt)], mat, toward=(W / 2, -20, z + 10))
    mb.poly([(x1, y0, z), (x1, D, z), (rx1, D, zt), (rx1, ry, zt)], mat, toward=(W + 20, D / 2, z + 10))
    mb.poly([(x0, D, z), (x0, y0, z), (rx0, ry, zt), (rx0, D, zt)], mat, toward=(-20, D / 2, z + 10))
    mb.poly([(rx0, ry, zt), (rx1, ry, zt), (rx1, D, zt), (rx0, D, zt)], mat, toward=(W / 2, D / 2, zt + 10))
    mb.poly([(x0, y0, z), (x1, y0, z), (x1, D, z), (x0, D, z)], STONE, toward=(W / 2, D / 2, z - 10))
    # ridge cresting + finials
    mb.box(rx0 - 0.1, ry - 0.1, zt, rx1 + 0.1, ry + 0.1, zt + 0.3, STONE)
    for fx in (rx0, rx1):
        mb.cyl(fx, ry, zt, zt + 2.2, 0.12, 0.02, 6, STONE)
        mb.lathe([(0, zt + 0.25), (0.22, zt + 0.45), (0, zt + 0.7)], 6, STONE, fx, ry, 0)
    # dormers on the front slope
    def slope_y(h):
        return y0 + (h - z) / rise * (ry - y0)
    bw = W / nb
    for i in range(nb):
        cx = (i + 0.5) * bw
        if cx < 1.4 or cx > W - 1.4:
            continue
        zb = z + 0.6
        yf = slope_y(zb) - 0.15
        mb.box(cx - 0.7, yf, zb, cx + 0.7, yf + 1.8, zb + 2.0, STONE, skip=('+y', '-z'))
        mb.push(trans(0, yf, 0))
        glass_arch(mb, cx, zb + 0.3, 0.85, 1.45)
        mb.pop()
        # dormer gable
        mb.poly([(cx - 0.85, yf - 0.05, zb + 2.0), (cx + 0.85, yf - 0.05, zb + 2.0), (cx, yf - 0.05, zb + 2.9)], STONE, toward=(cx, -20, zb))
        mb.poly([(cx - 0.85, yf - 0.05, zb + 2.0), (cx, yf - 0.05, zb + 2.9), (cx, yf + 1.8, zb + 2.9), (cx - 0.85, yf + 1.8, zb + 2.0)], mat, toward=(cx - 5, yf, zb + 8))
        mb.poly([(cx + 0.85, yf - 0.05, zb + 2.0), (cx + 0.85, yf + 1.8, zb + 2.0), (cx, yf + 1.8, zb + 2.9), (cx, yf - 0.05, zb + 2.9)], mat, toward=(cx + 5, yf, zb + 8))
        mb.cyl(cx, yf - 0.05, zb + 2.9, zb + 3.6, 0.06, 0.02, 5, STONE)
    # chimneys
    for fx in (W * 0.22, W * 0.78):
        mb.box(fx - 0.45, D * 0.55 - 0.35, z + rise * 0.4, fx + 0.45, D * 0.55 + 0.35, zt + 1.6, STONE)
        mb.box(fx - 0.6, D * 0.55 - 0.5, zt + 1.6, fx + 0.6, D * 0.55 + 0.5, zt + 1.85, STONE)
    return zt + 2.2


def heavy_cornice(mb, W, D, H, nb):
    """Deep projecting cornice slab carried on giant scroll corbels (reference: right bank towers)."""
    mb.box(-1.0, -2.45, H - 0.1, W + 1.0, D, H + 0.6, STONE, skip=('+y',))
    mb.box(-1.15, -2.6, H + 0.6, W + 1.15, D, H + 0.85, STONE, skip=('+y',))
    mb.poly([(-1.0, -2.45, H - 0.1), (W + 1.0, -2.45, H - 0.1), (W + 1.0, 0, H - 0.1), (-1.0, 0, H - 0.1)], PLASTER, toward=(W / 2, -1, H - 5))
    n = max(2, int(round(W / 2.6)))
    for i in range(n + 1):
        x = 0.4 + i * (W - 0.8) / n
        corbel(mb, x, H - 3.7, 2.6)
    return H + 0.85


def gable_roof(mb, W, D, z, mat=SLATE, wall_mat=PLASTER):
    rise = W * 0.24
    zt = pediment(mb, -0.1, W + 0.1, z, rise, STONE, wall_mat, depth=0.6)
    cx = W / 2
    mb.poly([(-0.5, -0.4, z), (cx, -0.4, zt), (cx, D, zt), (-0.5, D, z)], mat, toward=(-10, D / 2, zt + 10))
    mb.poly([(W + 0.5, -0.4, z), (W + 0.5, D, z), (cx, D, zt), (cx, -0.4, zt)], mat, toward=(W + 10, D / 2, zt + 10))
    return zt


def building(mb, M, W, D, floors, nb=None, mat=PLASTER, roof='flat', sides=('L', 'R'), side_depth=None,
             pilasters=True, rustic_ground=True, turrets=(), belfry_top=False, dome_top=None, portico=None,
             corbel_balcony=None, garden=True, name='', heavy=False, cupolas=()):
    nb = nb or max(2, int(round(W / 3.4)))
    mb.push(M)
    H = facade(mb, W, floors, nb, mat, pilasters=pilasters, rustic_ground=rustic_ground)
    sd = side_depth if side_depth else D
    for s in sides:
        mb.push(side_frame(mb, W, D, s))
        nbs = max(1, int(round(sd / 3.6)))
        sfl = [dict(f) for f in floors]
        for f in sfl:
            if f.get('kind') in ('arcade', 'loggia'):
                f['kind'] = 'arch_win'
            f['bal'] = None
        if s == 'R':
            # side facade x runs 0..D (front -> back)
            facade_side(mb, D, sd, sfl, nbs, mat, rustic_ground, front_at_zero=True)
        else:
            facade_side(mb, D, sd, sfl, nbs, mat, rustic_ground, front_at_zero=False)
        mb.pop()
    # main cornice
    if heavy:
        zr = heavy_cornice(mb, W, D, H, nb)
        edge_y = -2.3
    else:
        mb.box(-0.3, -0.36, H - 0.32, W + 0.3, D, H - 0.06, STONE, skip=('+y',))
        mb.box(-0.6, -0.66, H - 0.06, W + 0.6, D, H + 0.32, STONE, skip=('+y',))
        nd = int(W / 0.42)
        for i in range(nd):
            x = (i + 0.5) * W / nd
            mb.box(x - 0.09, -0.44, H - 0.5, x + 0.09, -0.3, H - 0.32, STONE, skip=('+y',))
        zr = H + 0.32
        edge_y = -0.35
    anchor(mb, 'roof_edge', (-0.3, edge_y - 0.05, zr), (W + 0.3, edge_y - 0.05, zr), size=1.0)
    anchor(mb, 'facade', (0, -0.1, 0), (W, -0.1, H), size=1.0)
    for s_ in sides:
        if s_ == 'R':
            anchor(mb, 'facade', (W + 0.1, 0, 0), (W + 0.1, min(D, sd), H), out=(1, 0, 0), size=1.0)
        else:
            anchor(mb, 'facade', (-0.1, min(D, sd), 0), (-0.1, 0, H), out=(-1, 0, 0), size=1.0)
    top = zr
    if roof == 'flat':
        ex = 0.7 if heavy else 0.3
        balustrade(mb, -ex, edge_y, W + ex, edge_y, zr, 1.05, urns=True)
        for s in sides:
            x = -ex if s == 'L' else W + ex
            balustrade(mb, x, edge_y, x, min(D, 8.0), zr, 1.05, urns=False)
        mb.poly([(-ex - 0.3, edge_y - 0.3, zr), (W + ex + 0.3, edge_y - 0.3, zr), (W + ex + 0.3, D, zr), (-ex - 0.3, D, zr)], PAVING, toward=(W / 2, D / 2, zr + 10))
        anchor(mb, 'roof_garden', (0.6, 0.6, zr), (W - 0.6, min(D, 9.0), zr), size=1.2)
        top = zr + 1.05
    elif roof == 'mansard':
        top = mansard(mb, W, D, zr, nb)
    elif roof == 'hip':
        top = hip_roof(mb, W, D, zr)
    elif roof == 'gable':
        top = gable_roof(mb, W, D, zr, wall_mat=mat)
        for fx in (-0.2, W + 0.2):
            mb.instance(T_OBELISK, trans(fx, -0.3, zr))
    elif roof == 'chateau':
        top = chateau_roof(mb, W, D, zr, nb)
    for (cx_, cy_, cr_) in cupolas:
        zt_ = drum(mb, cx_, cy_, zr, cr_, 1.6, n=12)
        top = max(top, dome(mb, cx_, cy_, zt_, cr_ + 0.1, COPPER, 12, ribs=False))
    if belfry_top:
        top = max(top, belfry(mb, W / 2, 3.2, (zr if roof != 'gable' else zr + W * 0.24 - 1.5), 4.2, 5.2, mat=mat))
    if dome_top:
        dx, dy, dr = dome_top
        zt = drum(mb, dx, dy, top - 0.5, dr, 2.6, n=20)
        top = dome(mb, dx, dy, zt, dr, COPPER, 20)
    for (tx, tr, th, troof) in turrets:
        top = max(top, turret(mb, tx, -tr * 0.35, 0, tr, th, roof=troof, roof_mat=COPPER if troof == 'cone' else COPPER))
    if portico:
        px, pw, ph, ncol = portico
        pd = 2.6
        for i in range(ncol):
            x = px - pw / 2 + 0.5 + i * (pw - 1.0) / (ncol - 1)
            column(mb, x, -pd + 0.5, 0.0, ph)
            if i in (0, ncol - 1):
                mb.box(x - 0.45, -0.5, 0, x + 0.45, 0, ph, STONE, skip=('+y',))
        mb.box(px - pw / 2 - 0.1, -pd, ph, px + pw / 2 + 0.1, 0, ph + 1.0, STONE, skip=('+y',))
        mb.poly([(px - pw / 2, -pd, ph), (px + pw / 2, -pd, ph), (px + pw / 2, 0, ph), (px - pw / 2, 0, ph)], PLASTER, toward=(px, -1, ph - 5))
        pediment(mb, px - pw / 2 - 0.1, px + pw / 2 + 0.1, ph + 1.3, pw * 0.22, STONE, mat, depth=pd + 0.1, y=0.0)
        mb.box(px - pw / 2 - 0.5, -pd - 0.8, -0.4, px + pw / 2 + 0.5, 0, 0.0, STONE, skip=('+y',))
    if corbel_balcony:
        fz, x0, x1 = corbel_balcony
        mb.box(x0, -1.6, fz - 0.35, x1, 0, fz, STONE, skip=('+y',))
        n = max(2, int((x1 - x0) / 1.4))
        for i in range(n + 1):
            corbel(mb, x0 + 0.3 + i * (x1 - x0 - 0.6) / n, fz - 2.2, 1.6)
        balustrade(mb, x0 + 0.2, -1.4, x1 - 0.2, -1.4, fz, 1.0, urns=False)
        balustrade(mb, x0 + 0.2, -1.4, x0 + 0.2, 0, fz, 1.0, posts=False)
        balustrade(mb, x1 - 0.2, -1.4, x1 - 0.2, 0, fz, 1.0, posts=False)
        anchor(mb, 'balcony', (x0 + 0.5, -1.2, fz), (x1 - 0.5, -1.2, fz), size=0.9)
    mb.pop()
    return dict(H=H, roof=zr, top=top)


def facade_side(mb, D, sd, floors, nbs, mat, rustic_ground, front_at_zero):
    """Side wall of length D. Windows only on the visible front part (length sd)."""
    z = 0.0
    for fi, f in enumerate(floors):
        h = f['h']
        wm = RUSTIC if (fi == 0 and rustic_ground) else mat
        wall(mb, 0, D, z, z + h, wm)
        bw = sd / nbs
        for i in range(nbs):
            cx = (i + 0.5) * bw if front_at_zero else D - (i + 0.5) * bw
            kind = f.get('kind', 'rect')
            ww = min(1.4, bw * 0.4)
            if kind == 'arch_win':
                window(mb, cx, z + h * 0.15, ww, h * 0.65, 'arch', mat=STONE, keystone=True)
            elif kind == 'small':
                window(mb, cx, z + h * 0.25, ww * 0.8, h * 0.42, 'rect', 'none')
            else:
                window(mb, cx, z + h * 0.2, ww, h * 0.56, 'rect', 'flat')
        if fi < len(floors) - 1:
            mb.box(0, -0.26, z + h - 0.1, D, 0, z + h + 0.16, STONE, skip=('+y', '-x', '+x'))
        z += h
    return z


def terrace(mb, M, W, D, zt, front='rustic', sides=('L', 'R'), rail_front=True, rail_sides=(), gaps=(), nb=None,
            arcade_depth=2.4):
    """Raised terrace in facade frame: front face at y=0, width W, depth D, top at zt (base at 0)."""
    mb.push(M)
    if front == 'arcade':
        nb = nb or max(1, int(round(W / 4.2)))
        bw = W / nb
        for i in range(nb):
            arch_hole_wall(mb, i * bw, (i + 1) * bw, 0, zt - 0.4, (i + 0.5) * bw, bw * 0.72, 0, (zt - 0.4) * 0.88,
                           RUSTIC, depth=arcade_depth, reveal=STONE)
        wall(mb, 0, W, zt - 0.4, zt, STONE)
        for i in range(nb + 1):
            x = min(max(i * bw, 0.35), W - 0.35)
            mb.box(x - 0.35, -0.25, 0, x + 0.35, 0, zt - 0.4, RUSTIC, skip=('+y', '+z'))
    else:
        wall(mb, 0, W, 0, zt, RUSTIC)
    mb.box(-0.15, -0.3, zt - 0.3, W + 0.15, D, zt, STONE, skip=('+y',))
    mb.poly([(-0.15, -0.3, zt), (W + 0.15, -0.3, zt), (W + 0.15, D, zt), (-0.15, D, zt)], PAVING, toward=(W / 2, D / 2, zt + 10))
    for s in sides:
        x = 0 if s == 'L' else W
        mb.poly([(x, 0, 0), (x, D, 0), (x, D, zt), (x, 0, zt)], RUSTIC, toward=(x + (-10 if s == 'L' else 10), D / 2, zt / 2))
    if rail_front:
        cuts = sorted(gaps)
        xs = [0.0]
        for g0, g1 in cuts:
            xs += [g0, g1]
        xs.append(W)
        for i in range(0, len(xs), 2):
            if xs[i + 1] - xs[i] > 0.5:
                balustrade(mb, xs[i] + 0.1, 0.05, xs[i + 1] - 0.1, 0.05, zt, 1.0, urns=(i == 0))
                anchor(mb, 'rail', (xs[i] + 0.2, 0.75, zt), (xs[i + 1] - 0.2, 0.75, zt), size=1.0)
    for s in rail_sides:
        x = 0.1 if s == 'L' else W - 0.1
        balustrade(mb, x, 0.05, x, D, zt, 1.0)
    anchor(mb, 'terrace', (0.8, 1.2, zt), (W - 0.8, D - 0.8, zt), size=1.0)
    mb.pop()
