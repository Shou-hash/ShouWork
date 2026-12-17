"""Low-level mesh building helpers (numpy based, fast enough for ~1M verts)."""
import math
import numpy as np

# ---------------------------------------------------------------- material slots (shared by every object)
MATS = ['M_Stone', 'M_StoneRustic', 'M_Plaster', 'M_Copper', 'M_Slate', 'M_Window', 'M_Dark',
        'M_Bark', 'M_Foliage', 'M_LeafCore', 'M_Water', 'M_Rock', 'M_Paving']
(STONE, RUSTIC, PLASTER, COPPER, SLATE, WINDOW, DARK, BARK, FOLIAGE, CORE, WATER, ROCK, PAVING) = range(13)
UV_SCALE = {STONE: 3.0, RUSTIC: 3.0, PLASTER: 4.0, COPPER: 4.0, SLATE: 4.0, DARK: 4.0, CORE: 2.0,
            WATER: 8.0, ROCK: 5.0, PAVING: 4.0, BARK: 3.0, WINDOW: 1.0, FOLIAGE: 1.0}


def rotz(a):
    c, s = math.cos(a), math.sin(a)
    M = np.eye(4)
    M[0, 0], M[0, 1], M[1, 0], M[1, 1] = c, -s, s, c
    return M


def rotx(a):
    c, s = math.cos(a), math.sin(a)
    M = np.eye(4)
    M[1, 1], M[1, 2], M[2, 1], M[2, 2] = c, -s, s, c
    return M


def roty(a):
    c, s = math.cos(a), math.sin(a)
    M = np.eye(4)
    M[0, 0], M[0, 2], M[2, 0], M[2, 2] = c, s, -s, c
    return M


def trans(x, y, z):
    M = np.eye(4)
    M[:3, 3] = (x, y, z)
    return M


def scale(sx, sy, sz):
    return np.diag([sx, sy, sz, 1.0])


def newell(pts):
    n = np.zeros(3)
    for i in range(len(pts)):
        a = pts[i]
        b = pts[(i + 1) % len(pts)]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    return n


class Template:
    def __init__(self, V, F, mats, smooth):
        self.V = np.asarray(V, float)
        self.F = F
        self.mats = mats
        self.smooth = smooth


class MB:
    """Mesh builder. Geometry is added in the current local frame (self.M)."""

    def __init__(self, name, custom_normals=False):
        self.name = name
        self.vchunks = []
        self.nv = 0
        self.faces = []
        self.fmat = []
        self.fuv = []
        self.fsmooth = []
        self.M = np.eye(4)
        self.stack = []
        self.cn = [] if custom_normals else None

    # -------------------------------------------------- frames
    def push(self, M):
        self.stack.append(self.M)
        self.M = self.M @ M

    def pop(self):
        self.M = self.stack.pop()

    def world(self, p):
        return self.M[:3, :3] @ np.asarray(p, float) + self.M[:3, 3]

    def wdir(self, d):
        return self.M[:3, :3] @ np.asarray(d, float)

    # -------------------------------------------------- raw adds
    def add_verts(self, P, normals=None):
        P = np.asarray(P, float).reshape(-1, 3)
        Q = P @ self.M[:3, :3].T + self.M[:3, 3]
        base = self.nv
        self.vchunks.append(Q)
        self.nv += len(Q)
        if self.cn is not None:
            if normals is None:
                normals = np.tile([0, 0, 1.0], (len(Q), 1))
            Nn = np.asarray(normals, float).reshape(-1, 3) @ self.M[:3, :3].T
            Nn /= np.linalg.norm(Nn, axis=1, keepdims=True) + 1e-9
            self.cn.append(Nn)
        return base

    def face(self, idx, mat, uv=None, smooth=False):
        self.faces.append(list(idx))
        self.fmat.append(mat)
        self.fuv.append(uv)
        self.fsmooth.append(smooth)

    def poly(self, pts, mat, uv=None, toward=None, smooth=False):
        """Add a polygon given local points. If `toward` (local point) given, orient normal toward it."""
        pts = [np.asarray(p, float) for p in pts]
        if toward is not None:
            n = newell(pts)
            c = sum(pts) / len(pts)
            if np.dot(n, np.asarray(toward, float) - c) < 0:
                pts = pts[::-1]
                if uv is not None:
                    uv = uv[::-1]
        b = self.add_verts(pts)
        self.face(range(b, b + len(pts)), mat, uv, smooth)

    def instance(self, T, M=None):
        if M is not None:
            self.push(M)
        b = self.add_verts(T.V)
        for f, m, s in zip(T.F, T.mats, T.smooth):
            self.face([b + i for i in f], m, None, s)
        if M is not None:
            self.pop()

    # -------------------------------------------------- primitives
    def box(self, x0, y0, z0, x1, y1, z1, mat, skip=()):
        if x0 > x1: x0, x1 = x1, x0
        if y0 > y1: y0, y1 = y1, y0
        if z0 > z1: z0, z1 = z1, z0
        P = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
        b = self.add_verts(P)
        F = {'-z': (0, 2, 6, 4), '+z': (1, 5, 7, 3), '-y': (0, 4, 5, 1), '+y': (2, 3, 7, 6),
             '-x': (0, 1, 3, 2), '+x': (4, 6, 7, 5)}
        for k, f in F.items():
            if k in skip:
                continue
            self.face([b + i for i in f], mat)

    def obox(self, cx, cy, cz, sx, sy, sz, ang, mat, skip=()):
        """Box centred at (cx,cy,cz) (z = bottom) rotated by ang around z."""
        self.push(trans(cx, cy, cz) @ rotz(ang))
        self.box(-sx / 2, -sy / 2, 0, sx / 2, sy / 2, sz, mat, skip)
        self.pop()

    def lathe(self, prof, n, mat, cx=0, cy=0, z=0, smooth=True, a0=0.0, a1=2 * math.pi, closed=True, sx=1.0, sy=1.0):
        """Revolve a (r,z) profile (bottom->top) around the z axis."""
        rings = []
        segs = n if closed else n
        cnt = n if closed else n + 1
        for (r, pz) in prof:
            if r <= 1e-6:
                rings.append([self.add_verts([(cx, cy, z + pz)])])
            else:
                P = []
                for j in range(cnt):
                    a = a0 + (a1 - a0) * j / n
                    P.append((cx + math.cos(a) * r * sx, cy + math.sin(a) * r * sy, z + pz))
                b = self.add_verts(P)
                rings.append(list(range(b, b + cnt)))
        for i in range(len(rings) - 1):
            A, B = rings[i], rings[i + 1]
            for j in range(segs):
                j1 = (j + 1) % cnt
                if len(A) == 1 and len(B) == 1:
                    continue
                if len(A) == 1:
                    self._fan_bottom(A[0], B[j], B[j1], mat, smooth)
                elif len(B) == 1:
                    self._fan_top(A[j], A[j1], B[0], mat, smooth)
                else:
                    self.face([A[j], A[j1], B[j1], B[j]], mat, smooth=smooth)

    def _fan_bottom(self, c, bj, bj1, mat, smooth):
        # apex below the ring: winding (c, bj1, bj) gives outward/downward normal
        self.face([c, bj1, bj], mat, smooth=smooth)

    def _fan_top(self, aj, aj1, c, mat, smooth):
        self.face([aj, aj1, c], mat, smooth=smooth)

    def cyl(self, cx, cy, z0, z1, r0, r1, n, mat, cap_top=True, cap_bot=False, smooth=True):
        prof = []
        if cap_bot:
            prof.append((0, z0))
        prof += [(r0, z0), (r1, z1)]
        if cap_top:
            prof.append((0, z1))
        self.lathe(prof, n, mat, cx, cy, 0, smooth)

    def tube(self, P, R, k, mat, uv_len=3.0, cap=True, smooth=True):
        """Tube along polyline P (m,3) with radii R (m)."""
        P = np.asarray(P, float)
        m = len(P)
        T = np.zeros_like(P)
        T[1:-1] = P[2:] - P[:-2]
        T[0] = P[1] - P[0]
        T[-1] = P[-1] - P[-2]
        T /= np.linalg.norm(T, axis=1, keepdims=True) + 1e-9
        ref = np.array([0, 0, 1.0]) if abs(T[0][2]) < 0.9 else np.array([1.0, 0, 0])
        N = np.cross(T[0], ref)
        N /= np.linalg.norm(N)
        rings = []
        acc = 0.0
        vs = []
        for i in range(m):
            if i > 0:
                # parallel transport
                b = np.cross(T[i - 1], T[i])
                bl = np.linalg.norm(b)
                if bl > 1e-6:
                    b /= bl
                    ang = math.acos(max(-1, min(1, float(np.dot(T[i - 1], T[i])))))
                    N = N * math.cos(ang) + np.cross(b, N) * math.sin(ang) + b * np.dot(b, N) * (1 - math.cos(ang))
                acc += np.linalg.norm(P[i] - P[i - 1])
            B = np.cross(T[i], N)
            ring = [P[i] + R[i] * (math.cos(2 * math.pi * j / k) * N + math.sin(2 * math.pi * j / k) * B) for j in range(k + 1)]
            b0 = self.add_verts(ring)
            rings.append(b0)
            vs.append(acc / uv_len)
        circ = 2 * math.pi * max(R[0], 0.05) / uv_len
        for i in range(m - 1):
            a, b = rings[i], rings[i + 1]
            for j in range(k):
                u0 = j / k * max(1.0, round(circ * 2) / 2)
                u1 = (j + 1) / k * max(1.0, round(circ * 2) / 2)
                self.face([a + j, a + j + 1, b + j + 1, b + j], mat,
                          [(u0, vs[i]), (u1, vs[i]), (u1, vs[i + 1]), (u0, vs[i + 1])], smooth)
        if cap:
            c = self.add_verts([P[-1] + T[-1] * R[-1] * 0.3])
            b = rings[-1]
            for j in range(k):
                self.face([b + j, b + j + 1, c], mat, None, smooth)

    def card(self, center, xdir, ydir, w, h, mat, uvrect, normal_center=None, anchor='center', bend=0.0):
        """Alpha card. uvrect=(u0,v0,u1,v1). anchor 'center' or 'top' or 'bottom'."""
        c = np.asarray(center, float)
        xd = np.asarray(xdir, float)
        yd = np.asarray(ydir, float)
        if anchor == 'center':
            o = c - xd * w / 2 - yd * h / 2
        elif anchor == 'top':
            o = c - xd * w / 2 - yd * h
        else:
            o = c - xd * w / 2
        nrm = np.cross(xd, yd)
        if bend:
            mid = np.cross(xd, yd) * bend * w
            P = [o, o + xd * w / 2 + mid, o + xd * w, o + xd * w + yd * h, o + xd * w / 2 + yd * h + mid, o + yd * h]
            u0, v0, u1, v1 = uvrect
            um = (u0 + u1) / 2
            uv = [(u0, v0), (um, v0), (u1, v0), (u1, v1), (um, v1), (u0, v1)]
            fs = [[0, 1, 4, 5], [1, 2, 3, 4]]
        else:
            P = [o, o + xd * w, o + xd * w + yd * h, o + yd * h]
            u0, v0, u1, v1 = uvrect
            uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            fs = [[0, 1, 2, 3]]
        if normal_center is not None and self.cn is not None:
            Nn = []
            for p in P:
                d = p - np.asarray(normal_center, float)
                d = d / (np.linalg.norm(d) + 1e-9)
                d = d * 0.75 + np.array([0, 0, 0.25])
                Nn.append(d)
        else:
            Nn = [nrm] * len(P)
        b = self.add_verts(P, Nn)
        for f in fs:
            self.face([b + i for i in f], mat, [uv[i] for i in f])

    # -------------------------------------------------- export
    def arrays(self):
        V = np.concatenate(self.vchunks) if self.vchunks else np.zeros((0, 3))
        return V


def make_template(fn):
    mb = MB('tmp')
    fn(mb)
    V = mb.arrays()
    return Template(V, mb.faces, mb.fmat, mb.fsmooth)
