"""Builds the forest-canal palace environment. Run: python3 scene.py out.blend"""
import sys, os, math, time, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import bpy
from meshlib import *
from archlib import *
from buildings import *
import buildings
from blendutil import *

OUT = sys.argv[-1] if sys.argv[-1].endswith('.blend') else 'scene_raw.blend'
t0 = time.time()
random.seed(3)
rng = np.random.default_rng(3)

# ----------------------------------------------------------------------------- frames
def F_left(Xf, Y0, Z=0.0):   # facade faces +X, local x runs +Y
    return trans(Xf, Y0, Z) @ rotz(PI / 2)


def F_right(Xf, Y1, Z=0.0):  # facade faces -X, local x runs -Y
    return trans(Xf, Y1, Z) @ rotz(-PI / 2)


def F_back(X0, Yf, Z=0.0):   # facade faces -Y, local x runs +X
    return trans(X0, Yf, Z)


def F_front(X1, Yf, Z=0.0):  # facade faces +Y, local x runs -X
    return trans(X1, Yf, Z) @ rotz(PI)


QL = 1.2     # left promenade level
QR = 2.2     # right ledge level
HALF = 32.0  # world is 64 x 64 m

R = {k: MB(k) for k in ['ARCH_Canal', 'ARCH_Left', 'ARCH_Right', 'ARCH_Back', 'ARCH_Front', 'ARCH_Bridges']}
ROCKS = MB('ROCKS')
WATER_MB = MB('WATER')


def podium(mb, x0, x1, y0, y1, z0, z1):
    mb.box(x0, y0, z0, x1, y1, z1, RUSTIC, skip=('-z',))


# ============================================================================= CANAL
mb = R['ARCH_Canal']
WATER_MB.poly([(-6.2, -31, 0), (6.2, -31, 0), (6.2, 26, 0), (-6.2, 26, 0)], 10, toward=(0, 0, 10))
# left embankment + promenade
mb.push(F_left(-6, -27))
wall(mb, 0, 48, -1.5, QL, RUSTIC)
mb.box(-0.1, -0.35, QL - 0.18, 48.1, 0.3, QL + 0.05, STONE, skip=('+y',))
mb.pop()
mb.poly([(-6, -27, QL + 0.05), (-6, 21, QL + 0.05), (-24, 21, QL + 0.05), (-24, -27, QL + 0.05)], PAVING, toward=(-10, 0, 10))
LEFT_RAIL = [(-26.6, 0.0), (4.0, 20.6)]
for (ya, yb) in LEFT_RAIL:
    balustrade(mb, -6.35, ya, -6.35, yb, QL, 1.0, urns=True)
    buildings.ANCHORS.append(dict(kind='rail', p0=np.array([-7.0, ya, QL]), p1=np.array([-7.0, yb, QL]), out=np.array([1.0, 0, 0]), size=1.0))
# right retaining wall + narrow ledge
mb.push(F_right(6, 21))
wall(mb, 0, 48, -1.5, QR, RUSTIC)
mb.box(-0.1, -0.3, QR - 0.25, 48.1, 0.3, QR, STONE, skip=('+y',))
for x in np.arange(2.0, 48, 4.0):
    mb.box(x - 0.4, -0.35, -1.5, x + 0.4, 0, QR - 0.25, RUSTIC, skip=('+y', '+z'))
mb.pop()
mb.poly([(6, -27, QR), (16, -27, QR), (16, 21, QR), (6, 21, QR)], PAVING, toward=(10, 0, 10))
RIGHT_RAIL = [(-26.6, 0.0), (4.0, 11.6), (13.4, 20.6)]
for (ya, yb) in RIGHT_RAIL:
    balustrade(mb, 6.35, yb, 6.35, ya, QR, 1.0, urns=True)
    buildings.ANCHORS.append(dict(kind='rail', p0=np.array([7.0, yb, QR]), p1=np.array([7.0, ya, QR]), out=np.array([-1.0, 0, 0]), size=1.0))
# water stair on the right (in the canal, against the wall)
mb.push(trans(5.0, 8.0, 0) @ rotz(PI / 2))
stairs(mb, 0, 0, -0.3, QR, 1.8, 0, rail=False, cheek=True)
mb.pop()

# ============================================================================= FRONT (behind the start point)
mb = R['ARCH_Front']
mb.push(F_front(HALF, -27))
arch_hole_wall(mb, 0, 64, -1.5, 9.0, 32, 12.0, -1.5, 9.0, RUSTIC, depth=7.0, reveal=RUSTIC)
mb.box(-0.1, -0.4, 8.6, 64.1, 0.2, 9.0, STONE, skip=('+y',))
balustrade(mb, 0.4, -0.2, 22.6, -0.2, 9.0, 1.0, urns=True)
balustrade(mb, 41.4, -0.2, 63.6, -0.2, 9.0, 1.0, urns=True)
anchor(mb, 'rail', (0.8, 0.6, 9.0), (22.4, 0.6, 9.0), size=1.0)
anchor(mb, 'rail', (41.6, 0.6, 9.0), (63.2, 0.6, 9.0), size=1.0)
anchor(mb, 'ledge', (0.0, -0.2, 9.0), (64, -0.2, 9.0), size=0.6)
mb.pop()
building(mb, F_front(9, -27, 9.0), 18, 6, [dict(h=4.6, kind='loggia', open=(1, 2, 3)), dict(h=4.3, kind='rect', hood='tri'),
         dict(h=4.2, kind='rect', hood='seg'), dict(h=4.2, kind='rect'), dict(h=3.2, kind='small')], nb=5, mat=PLASTER, roof='gable',
         sides=('L', 'R'), side_depth=1.6, rustic_ground=False, belfry_top=True, corbel_balcony=(0.0, 2.0, 16.0))
for X1, sd in ((HALF, ('R',)), (-9, ('L',))):
    building(mb, F_front(X1, -28.6, 9.0), 23, 3.4, [dict(h=4.3, kind='rect', hood='alt', bal='center'), dict(h=4.2, kind='rect'),
             dict(h=4.2, kind='rect', hood='seg'), dict(h=4.2, kind='rect'), dict(h=3.0, kind='small')], nb=6, mat=STONE, roof='chateau',
             sides=sd, side_depth=1.6, rustic_ground=False)

# ============================================================================= LEFT BANK, front row (facades face +X)
mb = R['ARCH_Left']
# LA: palace with corbelled balcony at the base, chateau roof
building(mb, F_left(-11.0, -27, QL), 8.5, 10, [dict(h=5.5, kind='arch_win'), dict(h=4.2, kind='rect', hood='tri', bal='center'),
         dict(h=4.0, kind='rect', hood='seg'), dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='chateau',
         sides=('R',), side_depth=5, corbel_balcony=(5.5, 0.6, 7.9))
# LB: orangery with tall arched windows + mansard block set back above it
building(mb, F_left(-10.5, -18.5, QL), 8.5, 4.0, [dict(h=7.0, kind='arch_win')], nb=3, mat=PLASTER, roof='flat', sides=('R',),
         rustic_ground=False)
mb.push(F_left(-10.5, -18.5, QL))
hood(mb, 4.25, 7.0 - 0.6, 3.0, 'seg', STONE, depth=0.5)
mb.pop()
building(mb, F_left(-14.5, -18.5, QL + 7.0), 8.5, 7, [dict(h=4.2, kind='rect', hood='tri', bal='center'), dict(h=4.0, kind='rect'),
         dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='mansard', sides=('R',), side_depth=4, rustic_ground=False)
# LC: arcade house with gable + obelisks
building(mb, F_left(-11.5, -10.0, QL), 7.5, 10, [dict(h=5.0, kind='arcade'), dict(h=4.2, kind='rect', hood='alt', bal='center'),
         dict(h=4.2, kind='rect'), dict(h=4.0, kind='rect', hood='seg'), dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=2,
         mat=PLASTER, roof='gable', sides=('L', 'R'), side_depth=4)
# gazebo rotunda on the promenade
rotunda(mb, -8.6, -5.6, QL, 1.5, 3.8, ncol=8, dome_mat=STONE, n=16)
# LD: lower palace carrying a dome on a drum
building(mb, F_left(-12.0, -2.5, QL), 8.5, 10, [dict(h=5.0, kind='arch_win'), dict(h=4.2, kind='rect', hood='tri', bal='center'),
         dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='flat', sides=('L', 'R'), side_depth=4,
         dome_top=(4.25, 4.2, 2.6))
# LE: narrow tall tower-house with belfry
building(mb, F_left(-11.0, 6.0, QL), 6.5, 10, [dict(h=5.0, kind='arch_win'), dict(h=4.0, kind='rect', hood='seg'), dict(h=4.0, kind='rect'),
         dict(h=4.0, kind='rect', hood='tri'), dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=2, mat=PLASTER, roof='hip',
         sides=('L', 'R'), side_depth=4, belfry_top=True)
# LF: chateau with corner turret
building(mb, F_left(-12.5, 12.5, QL), 8.5, 9, [dict(h=5.0, kind='arch_win'), dict(h=4.2, kind='rect', hood='alt', bal='center'),
         dict(h=4.0, kind='rect'), dict(h=4.0, kind='rect', hood='seg'), dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='chateau',
         sides=('L',), side_depth=4, turrets=[(8.5, 2.1, 24.0, 'cone')])
# left elevated terrace ("2nd floor ground") + stairs from the promenade
terrace(mb, F_left(-7.0, 14.2, QL), 6.8, 5.5, 5.5, front='arcade', sides=('L',), rail_front=True, nb=2)
mb.push(trans(-7.8, 4.2, QL) @ rotz(PI / 2))
stairs(mb, 0, 0, 0, 5.5, 1.5, 0)
mb.pop()

# ============================================================================= LEFT BANK, second row (taller, behind)
podium(mb, -29.0, -22.5, -26.0, -14.0, QL, 17.5)
building(mb, F_left(-23.0, -26.0, 17.5), 12, 6, [dict(h=4.2, kind='arch_win'), dict(h=4.0, kind='rect', hood='tri'), dict(h=4.0, kind='rect'),
         dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='chateau', sides=('L', 'R'), rustic_ground=False,
         turrets=[(0.0, 2.0, 16.0, 'cone'), (12.0, 2.0, 16.0, 'cone')])
podium(mb, -29.5, -23.0, -8.0, 6.0, QL, 15.0)
building(mb, F_left(-23.5, -8.0, 15.0), 14, 6, [dict(h=4.5, kind='arch_win'), dict(h=4.2, kind='rect', hood='tri'), dict(h=3.4, kind='small')],
         nb=4, mat=PLASTER, roof='flat', sides=('L', 'R'), rustic_ground=False, dome_top=(7.0, 3.0, 4.0))
podium(mb, -28.5, -22.0, 9.0, 21.0, QL, 17.0)
building(mb, F_left(-22.5, 9.0, 17.0), 12, 6, [dict(h=4.2, kind='rect'), dict(h=4.0, kind='rect', hood='seg'), dict(h=4.0, kind='rect'),
         dict(h=3.2, kind='small')], nb=3, mat=PLASTER, roof='gable', sides=('L', 'R'), rustic_ground=False, belfry_top=True)
# back-left corner keep
turret(mb, -24.5, 25.5, QL, 3.6, 34.0, roof='cone', n=20, roof_mat=SLATE, crenel=False)

# ============================================================================= RIGHT BANK: stepped towers (facades face -X)
mb = R['ARCH_Right']
# RA: three tiers, each setting back above a deep cornice on giant corbels
building(mb, F_right(8.6, -14.0, QR), 13, 14, [dict(h=5.5, kind='arch_win'), dict(h=4.2, kind='rect', hood='tri', bal='center'),
         dict(h=4.0, kind='rect', hood='seg'), dict(h=4.0, kind='rect')], nb=4, mat=STONE, roof='flat', sides=('L',), side_depth=6, heavy=True)
RA1 = QR + 17.7 + 0.85
building(mb, F_right(11.0, -14.0, RA1), 13, 11.5, [dict(h=4.2, kind='rect', hood='alt', bal='all'), dict(h=4.0, kind='rect'),
         dict(h=4.0, kind='rect', hood='seg'), dict(h=3.2, kind='small')], nb=4, mat=PLASTER, roof='flat', sides=('L',), side_depth=5,
         heavy=True, rustic_ground=False)
RA2 = RA1 + 15.4 + 0.85
building(mb, F_right(13.5, -15.5, RA2), 10, 8, [dict(h=4.2, kind='arch_win'), dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='hip',
         sides=('L', 'R'), rustic_ground=False, turrets=[(0.0, 1.8, 9.0, 'cone')])
# RB: tall arcade tower with corbelled balcony, set-back crown with cupola
building(mb, F_right(8.6, -2.0, QR), 12, 14, [dict(h=5.0, kind='arcade'), dict(h=4.0, kind='rect'), dict(h=4.0, kind='rect', hood='seg'),
         dict(h=4.0, kind='rect'), dict(h=4.0, kind='rect', hood='tri', bal='all'), dict(h=4.0, kind='rect')], nb=4, mat=PLASTER,
         roof='flat', sides=('L', 'R'), side_depth=5, heavy=True, corbel_balcony=(9.0, 1.0, 11.0))
RB1 = QR + 25.0 + 0.85
building(mb, F_right(11.2, -3.5, RB1), 9, 9, [dict(h=4.2, kind='rect'), dict(h=4.0, kind='rect', hood='seg'), dict(h=3.2, kind='small')],
         nb=3, mat=STONE, roof='flat', sides=('L', 'R'), rustic_ground=False, cupolas=[(4.5, 3.5, 1.6)])
# RC: low pavilion with cupolas at the water (its roof is the patio of the tall tower behind)
building(mb, F_right(8.6, 9.0, QR), 11, 6, [dict(h=5.0, kind='arch_win'), dict(h=4.0, kind='rect', hood='seg'), dict(h=3.4, kind='small')],
         nb=3, mat=STONE, roof='flat', sides=('L', 'R'), cupolas=[(2.2, 3.0, 1.15), (8.8, 3.0, 1.15)])
RC_ROOF = QR + 12.4 + 0.32
building(mb, F_right(14.6, 9.0, QR), 11, 15, [dict(h=5.0, kind='arch_win')] + [dict(h=4.0, kind='rect', hood=hk) for hk in ('flat', 'seg', 'tri', 'flat')],
         nb=3, mat=PLASTER, roof='flat', sides=('L', 'R'), side_depth=8, heavy=True)
RC1 = QR + 21.0 + 0.85
building(mb, F_right(16.8, 9.0, RC1), 11, 12.5, [dict(h=4.0, kind='rect', hood=hk, bal=('all' if hk == 'tri' else None)) for hk in ('tri', 'seg', 'flat')]
         + [dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='flat', sides=('L', 'R'), side_depth=6, heavy=True, rustic_ground=False)
RC2 = RC1 + 15.2 + 0.85
building(mb, F_right(19.5, 7.0, RC2), 7, 6, [dict(h=4.0, kind='arch_win')], nb=2, mat=STONE, roof='hip', sides=('L', 'R'),
         rustic_ground=False, turrets=[(7.0, 1.4, 6.0, 'dome')])
# RD: great arch gateway (double-height loggia) + mansard, corner turret
building(mb, F_right(8.6, 21.0, QR), 12, 14, [dict(h=11.5, kind='loggia', open=(1,), aw=6.0), dict(h=4.2, kind='rect', hood='tri', bal='center'),
         dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=3, mat=STONE, roof='mansard', sides=('R',), side_depth=6,
         turrets=[(0.0, 1.8, 30.0, 'dome')])
# outer right towers (skyline behind)
podium(mb, 22.5, 30.0, -26.0, -14.0, QR, 30.0)
building(mb, F_right(22.5, -16.0, 30.0), 9, 7, [dict(h=4.2, kind='arch_win'), dict(h=4.0, kind='rect'), dict(h=3.2, kind='small')], nb=3, mat=STONE,
         roof='chateau', sides=('L', 'R'), rustic_ground=False)

# ============================================================================= BACK (facades face -Y)
mb = R['ARCH_Back']
BT = 8.0
mb.push(F_back(-HALF, 21.0))
arch_hole_wall(mb, 0, 64, -1.5, BT, 32, 10.0, -1.5, 8.0, RUSTIC, depth=7.0, reveal=RUSTIC)
mb.box(-0.1, -0.45, BT - 0.4, 64.1, 0.25, BT, STONE, skip=('+y',))
for x in (24.0, 40.0):
    mb.box(x - 0.6, -0.5, -1.5, x + 0.6, 0, BT - 0.4, RUSTIC, skip=('+y',))
balustrade(mb, 13.0, -0.25, 25.0, -0.25, BT, 1.0, urns=True)
balustrade(mb, 39.5, -0.25, 51.0, -0.25, BT, 1.0, urns=True)
anchor(mb, 'rail', (13.5, 0.6, BT), (24.6, 0.6, BT), size=1.0)
anchor(mb, 'rail', (39.8, 0.6, BT), (50.6, 0.6, BT), size=1.0)
anchor(mb, 'ledge', (8.0, -0.2, BT), (56, -0.2, BT), size=0.7)
mb.pop()
mb.poly([(-19, 21, BT), (19, 21, BT), (19, 32, BT), (-19, 32, BT)], PAVING, toward=(0, 25, 20))
buildings.ANCHORS.append(dict(kind='terrace', p0=np.array([-12.5, 21.8, BT]), p1=np.array([-5.0, 26.0, BT]), out=np.array([0, -1, 0.]), size=1.0))
# rotunda on a rock outcrop
ROT = (1.0, 25.0, 13.2)
rotunda(mb, ROT[0], ROT[1], ROT[2], 2.2, 4.2, ncol=10, cella=True, drum_h=1.6, dome_mat=COPPER, dome_r=2.0, n=18)
building(mb, F_back(-18.0, 27.0, BT), 15, 5, [dict(h=5.0, kind='arcade'), dict(h=4.2, kind='rect', hood='tri'), dict(h=4.0, kind='rect'),
         dict(h=4.0, kind='rect', hood='seg'), dict(h=3.2, kind='small')], nb=4, mat=PLASTER, roof='chateau', sides=('L', 'R'), side_depth=3)
podium(mb, -3.0, 2.5, 29.5, 32.0, BT, 28.7)
building(mb, F_back(-8.0, 29.5, 28.7), 10, 2.5, [dict(h=4.0, kind='arch_win'), dict(h=3.4, kind='rect')], nb=3, mat=STONE, roof='gable',
         sides=('L', 'R'), rustic_ground=False)
# tall back tower
building(mb, F_back(7.0, 26.0, BT), 8, 6, [dict(h=5.0, kind='arch_win')] + [dict(h=4.0, kind='rect', hood=hk) for hk in ('seg', 'flat', 'tri', 'flat', 'seg', 'flat')]
         + [dict(h=3.2, kind='small')], nb=2, mat=STONE, roof='flat', sides=('L', 'R'), side_depth=6, heavy=True, belfry_top=True)
building(mb, F_back(15.0, 23.0, BT), 17, 9, [dict(h=5.0, kind='rect'), dict(h=4.2, kind='rect', hood='alt', bal='center'), dict(h=4.0, kind='rect'),
         dict(h=4.0, kind='rect', hood='seg'), dict(h=3.2, kind='small')], nb=5, mat=STONE, roof='hip', sides=('L',), side_depth=4,
         dome_top=(11.0, 4.0, 2.4))

# ============================================================================= BRIDGES
mb = R['ARCH_Bridges']
# mid-canal stone footbridge (solid parapets), as in the reference
mb.push(trans(0, 2.0, 0))
bridge(mb, 12.4, 2.8, 0.4, 1.8, QR, ext=3.0, parapet='solid')
mb.pop()
mb.push(trans(-11.1, 2.0, QL))
stairs(mb, 0, 0, 0, QR - QL + 0.05, 3.0, 0, rail=False, cheek=True)
mb.pop()
# high arch bridge at the back, linking the two banks at floor 3 (like the reference)
mb.push(trans(-1.95, 19.4, 0))
bridge(mb, 17.0, 3.0, 5.0, 7.5, 15.5, ext=2.6, parapet='balustrade')
mb.pop()

# ============================================================================= ROCKS: outer left cliff, back outcrop, corners
rid = 0
ROCK_LIST = []
for y in np.arange(-28.0, 31.0, 9.0):
    ROCK_LIST += [(-31.5, y, 6.0, 5.5, 5.5, 9.0, 3), (-31.0, y + 4.0, 20.0, 5.0, 5.5, 9.5, 3), (-31.5, y - 2.0, 33.0, 4.6, 5.2, 8.5, 3)]
ROCK_LIST += [(1.0, 23.8, 9.6, 4.6, 3.2, 3.6, 3), (-3.2, 24.8, 10.4, 3.0, 2.6, 3.0, 2), (4.8, 25.2, 10.8, 3.2, 2.8, 3.4, 2),
              (1.5, 22.2, 7.0, 3.4, 1.8, 3.0, 2), (-6.4, 21.6, 5.2, 1.8, 1.4, 2.4, 2), (6.4, 21.6, 4.8, 1.8, 1.4, 2.4, 2),
              (-13.5, 21.8, 9.5, 2.6, 1.8, 2.2, 2), (14.0, 21.6, 9.0, 3.0, 2.0, 2.4, 2), (-20.0, 24.0, 4.0, 4.0, 3.0, 5.0, 2),
              (-20.5, 30.0, 26.0, 4.5, 3.0, 5.0, 2), (30.5, -28.0, 30.0, 3.0, 3.5, 4.0, 2), (30.5, 10.0, 34.0, 3.0, 4.0, 4.0, 2),
              (-6.6, 18.0, 0.2, 1.3, 1.0, 0.9, 1), (6.6, -6.0, 0.2, 1.1, 0.8, 0.7, 1), (-6.7, -22.0, 0.1, 1.0, 0.8, 0.6, 1)]
for (cx, cy, cz, sx, sy, sz, sd) in ROCK_LIST:
    rock(ROCKS, cx, cy, cz, sx, sy, sz, rid, subdiv=sd)
    buildings.ANCHORS.append(dict(kind='rock', p0=np.array([cx, cy, cz + sz * 0.8]), p1=np.array([cx, cy, cz + sz * 0.8]),
                                  out=np.array([0, -1, 0.]), size=min(4.0, max(sx, sy))))
    rid += 1

print('architecture built %.1fs' % (time.time() - t0))

# ============================================================================= VEGETATION
CANOPY = MB('FOL_Canopy', custom_normals=True)
HANG = MB('FOL_Hanging', custom_normals=True)
BUSH = MB('FOL_Bushes', custom_normals=True)
CORE_MB = MB('FOL_LeafCore')
BARK_MB = MB('TREE_Bark')

UV_BROAD = (0.0, 0.5, 0.5, 1.0)
UV_FERN = (0.5, 0.5, 1.0, 1.0)
UV_FLOWER = (0.0, 0.0, 0.5, 0.5)
UV_IVY = (0.5, 0.0, 1.0, 0.5)


def rand_unit():
    v = rng.normal(0, 1, 3)
    return v / np.linalg.norm(v)


def card_basis(normal):
    n = normal / np.linalg.norm(normal)
    ref = np.array([0, 0, 1.0]) if abs(n[2]) < 0.95 else np.array([1.0, 0, 0])
    x = np.cross(ref, n)
    x /= np.linalg.norm(x)
    y = np.cross(n, x)
    a = rng.uniform(0, 2 * PI)
    xr = x * math.cos(a) + y * math.sin(a)
    yr = np.cross(n, xr)
    return xr, yr


def leaf_cluster(mb, c, radius, ncards, size, uv=UV_BROAD, flat_bias=0.3, core=True, fern=0, down_bias=0.0):
    c = np.asarray(c, float)
    for i in range(ncards):
        d = rand_unit()
        d[2] *= 0.6
        p = c + d * radius * (rng.uniform(0.35, 1.0))
        nrm = rand_unit()
        if rng.random() < flat_bias:
            nrm = np.array([rng.normal(0, 0.3), rng.normal(0, 0.3), 1.0])
        xd, yd = card_basis(nrm)
        s = size * rng.uniform(0.7, 1.25)
        mb.card(p, xd, yd, s, s, FOLIAGE, uv, normal_center=c, bend=0.12)
    for i in range(fern):
        d = rand_unit()
        d[2] = abs(d[2]) * 0.3 - (down_bias if rng.random() < 0.5 else 0)
        d /= np.linalg.norm(d)
        p = c + d * radius * 0.6
        side = np.cross(d, [0, 0, 1.0])
        if np.linalg.norm(side) < 1e-3:
            side = np.array([1.0, 0, 0])
        side /= np.linalg.norm(side)
        mb.card(p, side, d, size * 1.2, size * 1.4, FOLIAGE, UV_FERN, normal_center=c, anchor='bottom')
    if core and radius > 0.5:
        CORE_MB.push(trans(*c) @ scale(radius * 0.38, radius * 0.38, radius * 0.3))
        V, F = ICO1
        b = CORE_MB.add_verts(V * (1 + rng.uniform(-0.15, 0.15, (len(V), 1))))
        for f in F:
            CORE_MB.face([b + i for i in f], 9, None, True)
        CORE_MB.pop()


def bush(c, r, flowers=False, mb=None):
    mb = mb or BUSH
    n = max(6, int(12 * r + 3))
    uv = UV_FLOWER if flowers else UV_BROAD
    c = np.asarray(c, float)
    for i in range(n):
        d = rand_unit()
        d[2] = abs(d[2]) * 0.8 + 0.1
        p = c + d * r * rng.uniform(0.2, 0.75)
        nrm = d * 0.6 + rand_unit() * 0.4
        xd, yd = card_basis(nrm)
        s = r * rng.uniform(0.8, 1.2)
        mb.card(p, xd, yd, s, s, FOLIAGE, uv if rng.random() < 0.8 else UV_BROAD, normal_center=c - np.array([0, 0, r * 0.4]), bend=0.1)
    CORE_MB.push(trans(*(c + np.array([0, 0, -r * 0.05]))) @ scale(r * 0.6, r * 0.6, r * 0.5))
    V, F = ICO1
    b = CORE_MB.add_verts(V)
    for f in F:
        CORE_MB.face([b + i for i in f], 9, None, True)
    CORE_MB.pop()


def hang(p, length, width, mb=None, out=None, cross=True):
    mb = mb or HANG
    p = np.asarray(p, float)
    if out is None:
        a = rng.uniform(0, 2 * PI)
        xd = np.array([math.cos(a), math.sin(a), 0])
    else:
        o = np.asarray(out, float)
        xd = np.cross([0, 0, 1.0], o)
        xd /= np.linalg.norm(xd) + 1e-9
    yd = np.array([0, 0, 1.0])
    nc = p - np.array([0, 0, length * 0.5]) - (np.asarray(out) if out is not None else 0) * 1.0
    mb.card(p, xd, yd, width, length, FOLIAGE, UV_IVY, normal_center=nc, anchor='top')
    if cross:
        xd2 = np.cross(yd, xd)
        mb.card(p, xd2, yd, width * 0.8, length * 0.9, FOLIAGE, UV_IVY, normal_center=nc, anchor='top')


def fern_clump(c, s, n=5):
    c = np.asarray(c, float)
    for i in range(n):
        a = 2 * PI * i / n + rng.uniform(-0.3, 0.3)
        d = np.array([math.cos(a) * 0.6, math.sin(a) * 0.6, 0.8])
        d /= np.linalg.norm(d)
        side = np.array([-math.sin(a), math.cos(a), 0])
        BUSH.card(c, side, d, s * 0.9, s * 1.2, FOLIAGE, UV_FERN, normal_center=c - np.array([0, 0, 1.0]), anchor='bottom')


def mimosa_cluster(mb, c, radius, n, size, droop=0.5, core=True, broad=0.15):
    """Feathery mimosa/albizia foliage: flat layered sprays + sprays fanning outward/down from the branch."""
    c = np.asarray(c, float)
    for i in range(n):
        d = rand_unit()
        d[2] *= 0.35
        p = c + d * radius * rng.uniform(0.2, 1.0)
        if rng.random() < broad:
            nrm = rand_unit()
            xd, yd = card_basis(nrm)
            s = size * rng.uniform(0.6, 1.0)
            mb.card(p, xd, yd, s, s, FOLIAGE, UV_BROAD, normal_center=c, bend=0.1)
            continue
        if rng.random() < 0.55:
            # flat layered spray (seen from below as a feathery ceiling)
            nrm = np.array([rng.normal(0, 0.25), rng.normal(0, 0.25), 1.0])
            xd, yd = card_basis(nrm)
            s = size * rng.uniform(0.8, 1.3)
            mb.card(p, xd, yd, s, s * 1.15, FOLIAGE, UV_FERN, normal_center=c - np.array([0, 0, radius]), bend=0.18)
        else:
            # spray fanning outward and drooping
            o = p - c
            o[2] = 0
            if np.linalg.norm(o) < 1e-3:
                o = rand_unit() * np.array([1, 1, 0])
            o /= np.linalg.norm(o) + 1e-9
            yd = o * 0.75 + np.array([0, 0, -droop * rng.uniform(0.3, 1.0)])
            yd /= np.linalg.norm(yd)
            xd = np.cross(yd, [0, 0, 1.0])
            if np.linalg.norm(xd) < 1e-3:
                xd = np.array([1.0, 0, 0])
            xd /= np.linalg.norm(xd)
            tw = rng.uniform(-0.5, 0.5)
            xd = xd * math.cos(tw) + np.cross(yd, xd) * math.sin(tw)
            s = size * rng.uniform(0.8, 1.2)
            mb.card(p, xd, yd, s, s * 1.3, FOLIAGE, UV_FERN, normal_center=c - np.array([0, 0, radius]), anchor='bottom', bend=0.15)
    if core and radius > 1.0:
        CORE_MB.push(trans(*c) @ scale(radius * 0.22, radius * 0.22, radius * 0.12))
        V, F = ICO1
        b = CORE_MB.add_verts(V * (1 + rng.uniform(-0.15, 0.15, (len(V), 1))))
        for f in F:
            CORE_MB.face([b + i for i in f], 9, None, True)
        CORE_MB.pop()


# ----------------------------------------------------------------------------- giant mimosa trees (mostly on the left cliff)
SKY = np.array([5.0, 9.0])
SKY_R = 6.0
GIANTS = [(-30.0, -22.0, 40.0, 24.0), (-30.5, -9.0, 41.0, 23.0), (-30.0, 4.0, 41.0, 24.0), (-29.5, 17.0, 39.0, 25.0),
          (-21.0, 30.5, 30.0, 32.0), (-7.0, 31.2, 30.0, 30.0), (22.0, 31.0, 36.0, 24.0),
          (30.8, -20.0, 30.0, 30.0), (30.8, 1.0, 34.0, 26.0), (30.8, 19.0, 34.0, 26.0),
          (-15.0, -31.2, 9.0, 48.0), (15.0, -31.2, 9.0, 48.0)]
targets = []
for gx in np.arange(-30, 31, 4.0):
    for gy in np.arange(-30, 31, 4.0):
        x = gx + rng.uniform(-1.4, 1.4)
        y = gy + rng.uniform(-1.4, 1.4)
        d = math.hypot(x - SKY[0], y - SKY[1])
        edge = SKY_R + 1.8 * math.sin(math.atan2(y - SKY[1], x - SKY[0]) * 3 + 1.0)
        if d < edge:
            continue
        rr = math.hypot(x, y) / 45.0
        z = 55.0 + 8.0 * (1 - rr) + rng.uniform(-2.5, 2.5)
        if d < edge + 5:
            z -= rng.uniform(1.0, 4.0)
        targets.append(np.array([x, y, z]))
# foliage from the left cliff trees hanging low over the left bank and into the canyon (reference: left canopy)
for y in np.arange(-26, 22, 3.2):
    for x in (-24.0, -18.0, -12.5):
        targets.append(np.array([x + rng.uniform(-1.5, 1.5), y + rng.uniform(-1.2, 1.2), rng.uniform(36, 46) + (x + 24) * -0.3]))
for y in np.arange(-24, 22, 4.5):
    targets.append(np.array([rng.uniform(-9.0, -5.0), y + rng.uniform(-1, 1), rng.uniform(34, 44)]))
# crowns hanging into the canyon over the canal (keep a corridor free for the sun shafts)
for y in np.arange(-22, 18, 4.0):
    for x in (-4.0, 1.5):
        if x > -1 and -14 < y < 8:
            continue
        targets.append(np.array([x + rng.uniform(-1.5, 1.5), y + rng.uniform(-1.2, 1.2), rng.uniform(32, 42)]))
# foliage wall behind / above the back buildings (closes the far horizon)
for x in np.arange(-26, 27, 3.5):
    for z in (34.0, 41.0):
        targets.append(np.array([x + rng.uniform(-1, 1), rng.uniform(28, 31.5), z + rng.uniform(-2, 2)]))
# right side: crowns in front of the upper tiers
for y in np.arange(-25, 21, 4.0):
    targets.append(np.array([rng.uniform(10, 15), y + rng.uniform(-1, 1), rng.uniform(40, 48)]))
# right side: a lighter fringe above the tall towers
for y in np.arange(-26, 22, 4.2):
    targets.append(np.array([rng.uniform(22, 30), y + rng.uniform(-1, 1), rng.uniform(52, 57)]))
# back / front fringe
for x in np.arange(-24, 25, 4.0):
    targets.append(np.array([x + rng.uniform(-1, 1), rng.uniform(26, 31), rng.uniform(46, 54)]))
    targets.append(np.array([x + rng.uniform(-1, 1), rng.uniform(-31, -27), rng.uniform(38, 46)]))
targets = np.array(targets)
G = np.array([[g[0], g[1]] for g in GIANTS])
owner = np.argmin(((targets[:, None, :2] - G[None]) ** 2).sum(-1), axis=1)


def bezier(p0, p1, p2, n):
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t * t * p2


for gi, (gx, gy, gz, H) in enumerate(GIANTS):
    r0 = rng.uniform(1.5, 2.0)
    inward = -np.array([gx, gy, 0.0])
    inward /= np.linalg.norm(inward) + 1e-9
    m = 14
    P = []
    Rr = []
    for i in range(m):
        t = i / (m - 1)
        lean = inward * (t ** 1.4) * 7.0
        wob = np.array([math.sin(t * 7 + gi), math.cos(t * 5 + gi * 2), 0]) * 0.7 * t
        P.append(np.array([gx, gy, gz - 1.0]) + lean + wob + np.array([0, 0, H * t]))
        Rr.append(r0 * (1 - 0.7 * t) * (1 + 0.6 * max(0, 0.12 - t) / 0.12))
    BARK_MB.tube(P, Rr, 14, BARK, uv_len=4.0)
    for k in range(6):
        a = 2 * PI * k / 6 + gi
        d = np.array([math.cos(a), math.sin(a), 0])
        rp = [np.array([gx, gy, gz + 2.5]) + d * r0 * 0.5, np.array([gx, gy, gz + 0.6]) + d * (r0 + 1.4),
              np.array([gx, gy, gz - 1.2]) + d * (r0 + 3.4)]
        BARK_MB.tube(rp, [r0 * 0.5, r0 * 0.35, r0 * 0.12], 7, BARK)
    mine = targets[owner == gi]
    if len(mine) == 0:
        continue
    ang = np.arctan2(mine[:, 1] - gy, mine[:, 0] - gx)
    nl = max(2, min(7, len(mine) // 3))
    order = np.argsort(ang)
    groups = np.array_split(order, nl)
    for grp in groups:
        pts = mine[grp]
        cen = pts.mean(0)
        hs = H * rng.uniform(0.5, 0.8)
        ti = int(hs / H * (m - 1))
        start = P[ti]
        mid = start + (cen - start) * 0.45 + np.array([0, 0, rng.uniform(4, 8)])
        limb = bezier(start, mid, cen, 12)
        BARK_MB.tube(limb, np.linspace(Rr[ti] * 0.55, 0.2, 12), 9, BARK, uv_len=4.0)
        for k in (5, 7, 9):
            mimosa_cluster(CANOPY, limb[k] + rng.normal(0, 0.8, 3), 3.4, 12, 3.4)
        for p in pts:
            j = rng.integers(6, 10)
            tw = bezier(limb[j], (limb[j] + p) / 2 + np.array([0, 0, 1.5]), p, 5)
            BARK_MB.tube(tw, np.linspace(0.2, 0.06, 5), 5, BARK, cap=True)
            mimosa_cluster(CANOPY, p, 4.0, 18, 4.2, droop=0.7)
            inner = -14 < p[0] < 14
            if rng.random() < (0.7 if inner else 0.4):
                for hcount in range(rng.integers(1, 4)):
                    hp = p + np.array([rng.uniform(-2.5, 2.5), rng.uniform(-2.5, 2.5), -1.2])
                    hang(hp, rng.uniform(5, 14) if inner else rng.uniform(3, 8), rng.uniform(2.0, 3.0))

print('trees/canopy %.1fs' % (time.time() - t0))


# ----------------------------------------------------------------------------- smaller trees
def med_tree(base, h, crown, mimosa=True):
    base = np.asarray(base, float)
    P = [base + np.array([math.sin(i * 0.7) * 0.3, math.cos(i * 0.5) * 0.3, h * i / 6]) for i in range(7)]
    BARK_MB.tube(P, np.linspace(max(0.15, 0.32 * h / 8), 0.08, 7), 8, BARK)
    top = P[-1]
    for k in range(int(3 + crown * 1.3)):
        c = top + np.array([rng.uniform(-crown, crown), rng.uniform(-crown, crown), rng.uniform(-crown * 0.5, crown * 0.3)])
        BARK_MB.tube([P[4], (P[4] + c) / 2 + np.array([0, 0, 0.5]), c], [0.16, 0.1, 0.05], 5, BARK)
        if mimosa:
            mimosa_cluster(CANOPY, c, crown * 0.7, 9, crown * 0.9, droop=0.6)
        else:
            leaf_cluster(CANOPY, c, crown * 0.7, 9, crown * 0.95, flat_bias=0.3, fern=1)


def topiary(base, th, r):
    """Small promenade tree: straight trunk + dense round crown (reference: tree row along the canal)."""
    base = np.asarray(base, float)
    BARK_MB.tube([base, base + np.array([0, 0, th * 0.5]), base + np.array([0, 0, th + r * 0.5])], [0.14, 0.11, 0.07], 6, BARK)
    c = base + np.array([0, 0, th + r * 0.9])
    leaf_cluster(BUSH, c, r * 0.85, int(22 + r * 12), r * 1.05, flat_bias=0.25, core=False)
    leaf_cluster(BUSH, c, r * 0.45, 8, r * 0.9, flat_bias=0.2, core=False)
    CORE_MB.push(trans(*c) @ scale(r * 0.42, r * 0.42, r * 0.45))
    V, F = ICO1
    b = CORE_MB.add_verts(V)
    for f in F:
        CORE_MB.face([b + i for i in f], 9, None, True)
    CORE_MB.pop()


for (x, y, z, h, c) in [(9.4, -15.5, RA1, 6, 2.8), (9.4, -21.0, RA1, 7, 3.0), (9.4, -26.0, RA1, 5, 2.4), (9.0, -5.0, RB1, 6, 2.6),
                        (9.0, -9.5, RB1, 5, 2.4), (9.0, -13.2, RB1, 6, 2.6), (13.6, 1.0, RC1, 6, 2.6), (13.6, 6.5, RC1, 5, 2.4),
                        (10.2, 7.6, RC_ROOF, 6, 2.6), (9.6, -18.0, RA1, 6, 2.4), (9.6, -23.5, RA1, 5, 2.0), (9.9, -8.0, RB1, 5, 2.2), (11.4, 3.5, RC_ROOF, 7, 2.6),
                        (11.4, -0.8, RC_ROOF, 5, 2.0), (-12.2, -14.5, QL + 7.3, 4.5, 1.9), (-13.3, -1.0, QL + 16.7, 5, 2.0),
                        (-13.3, 5.2, QL + 16.7, 4.5, 1.8), (-12.0, 23.5, BT, 8, 3.0), (11.5, 23.4, BT, 9, 3.0), (-10.5, 16.8, QL + 5.5, 6, 2.4),
                        (-24.5, -11.0, 15.3, 6, 2.4), (-24.5, 7.0, 15.3, 5, 2.2), (25.0, -10.0, 28.0, 6, 2.6), (18.5, 3.5, RC1, 5, 2.2),
                        (-15.0, 24.5, BT, 7, 2.8), (17.0, -24.5, RA2, 4, 1.8)]:
    med_tree((x, y, z), h, c)

# trees on the right ledge in front of the stepped towers
for (x, y, h, c) in [(7.6, -21.5, 10, 3.2), (7.6, -6.0, 11, 3.2), (7.6, 17.5, 9, 3.0)]:
    med_tree((x, y, QR), h, c)
# trees standing between the left-bank blocks (tall, crowns overlapping the facades)
for (x, y, h, c) in [(-9.7, -18.7, 13, 3.6), (-10.1, -2.7, 15, 4.0), (-10.0, 12.4, 13, 3.6), (-9.6, -26.0, 11, 3.2)]:
    med_tree((x, y, QL), h, c)
# promenade tree row
for y in np.arange(-25.5, 21.0, 4.5):
    if -9.0 < y < -2.4 or -0.4 < y < 4.4:
        continue
    x = -7.5 if not (3.4 < y < 14.6) else -9.9
    topiary((x, y, QL), rng.uniform(2.2, 2.8), rng.uniform(1.0, 1.3))
for (x, y) in [(7.5, -0.8), (7.5, 4.8), (7.5, -9.0), (7.5, -17.5), (7.5, -24.5), (7.5, 15.0)]:
    topiary((x, y, QR), rng.uniform(2.0, 2.6), rng.uniform(0.9, 1.2))

def canal_tree(base, h, crown, lean=(0, 0)):
    base = np.asarray(base, float)
    m = 9
    P = [base + np.array([lean[0] * (i / (m - 1)) ** 1.5 + math.sin(i * 0.9) * 0.35, lean[1] * (i / (m - 1)) ** 1.5 + math.cos(i * 0.7) * 0.35, h * i / (m - 1)]) for i in range(m)]
    rr = [0.55 * h / 14 * (1 - 0.6 * i / (m - 1)) * (1.5 if i == 0 else 1.0) for i in range(m)]
    BARK_MB.tube(P, rr, 10, BARK, uv_len=3.0)
    for k in range(int(6 + crown * 1.6)):
        j = rng.integers(4, m - 1)
        a = rng.uniform(0, 2 * PI)
        reach = rng.uniform(0.5, 1.0) * crown
        c = P[j] + np.array([math.cos(a) * reach, math.sin(a) * reach, rng.uniform(-0.5, 2.5)])
        BARK_MB.tube([P[j], (P[j] + c) / 2 + np.array([0, 0, 0.8]), c], [rr[j] * 0.5, rr[j] * 0.3, 0.06], 6, BARK)
        leaf_cluster(CANOPY, c, crown * 0.55, 12, crown * 0.7, flat_bias=0.35, fern=2, down_bias=0.4)
        if rng.random() < 0.5:
            hang(c + np.array([0, 0, -0.8]), rng.uniform(2.5, 6.0), 1.8)
    leaf_cluster(CANOPY, P[-1] + np.array([0, 0, 1.0]), crown * 0.7, 16, crown * 0.8, flat_bias=0.4, fern=3)


# ----------------------------------------------------------------------------- anchor-driven foliage
for A in buildings.ANCHORS:
    p0, p1, out, size = A['p0'], A['p1'], A['out'], A.get('size', 1.0)
    L = np.linalg.norm(p1 - p0)
    k = A['kind']
    if k == 'rail':
        n = max(1, int(L / 0.95))
        for i in range(n):
            if rng.random() < 0.06:
                continue
            p = p0 + (p1 - p0) * (i + rng.uniform(0.3, 0.7)) / n
            r = rng.uniform(0.75, 1.05)
            bush(p + out * 0.3 + np.array([0, 0, r * 0.9]), r, flowers=rng.random() < 0.45)
            if rng.random() < 0.35:
                hang(p - out * 0.9 + np.array([0, 0, 0.9]), rng.uniform(1.5, 3.5), 1.3, out=out, cross=False)
    elif k == 'roof_edge':
        n = max(1, int(L / 1.6))
        for i in range(n):
            p = p0 + (p1 - p0) * (i + rng.uniform(0.2, 0.8)) / n
            if rng.random() < 0.85:
                hang(p + out * 0.25 + np.array([0, 0, 0.6]), rng.uniform(2.5, 10.0), rng.uniform(1.6, 2.8), out=out, cross=False)
            if rng.random() < 0.85:
                bush(p - out * 1.2 + np.array([0, 0, 0.9]), rng.uniform(0.8, 1.3), flowers=rng.random() < 0.25)
    elif k == 'ledge':
        n = max(1, int(L / 2.5))
        for i in range(n):
            if rng.random() < 0.35:
                continue
            p = p0 + (p1 - p0) * rng.uniform(0, 1)
            hang(p + out * 0.15, rng.uniform(1.5, 5.5), rng.uniform(1.2, 2.2), out=out, cross=False)
    elif k == 'balcony':
        n = max(1, int(L / 0.9))
        for i in range(n):
            p = p0 + (p1 - p0) * (i + 0.5) / n
            bush(p + np.array([0, 0, 0.5]), rng.uniform(0.4, 0.6), flowers=rng.random() < 0.6)
        for i in range(2):
            hang(p0 + (p1 - p0) * rng.uniform(0, 1) + out * 0.3, rng.uniform(1.5, 3.5), 1.2, out=out, cross=False)
    elif k in ('roof_garden', 'terrace'):
        lo = np.minimum(p0, p1)
        hi = np.maximum(p0, p1)
        area = (hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1)
        for i in range(int(area / 6)):
            p = np.array([rng.uniform(lo[0], hi[0]), rng.uniform(lo[1], hi[1]), p0[2]])
            r = rng.uniform(0.6, 1.3)
            bush(p + np.array([0, 0, r * 0.8]), r, flowers=rng.random() < 0.3)
    elif k == 'facade':
        # ivy curtains hanging from random heights + climbing patches from the ground
        width = np.linalg.norm((p1 - p0) * np.array([1, 1, 0]))
        Hh = p1[2] - p0[2]
        hor = (p1 - p0) * np.array([1, 1, 0])
        hor = hor / (np.linalg.norm(hor) + 1e-9)
        n = int(width * Hh / 8)
        for i in range(n):
            u = rng.uniform(0, width)
            ztop = p0[2] + rng.uniform(0.35, 1.0) * Hh
            ln = rng.uniform(2.5, max(2.6, min(10.0, ztop - p0[2] + 0.5)))
            hang(p0 + hor * u + np.array([0, 0, ztop - p0[2]]) + out * rng.uniform(0.08, 0.25), ln, rng.uniform(1.6, 2.8), out=out, cross=False)
        for i in range(int(width / 6)):
            u = rng.uniform(0, width)
            ln = rng.uniform(3.0, max(3.1, min(9.0, Hh)))
            hang(p0 + hor * u + np.array([0, 0, ln]) + out * 0.12, ln, rng.uniform(2.0, 3.2), out=out, cross=False)
        # dense climbing leaf patches hugging the wall (broad leaves), mostly low on the facade
        for i in range(int(width * Hh / 6)):
            u = rng.uniform(0, width)
            zz = p0[2] + Hh * rng.uniform(0.0, 0.95) ** 1.2
            s_ = rng.uniform(1.4, 3.0)
            pc = p0 + hor * u + np.array([0, 0, zz - p0[2] + s_ * 0.4]) + out * rng.uniform(0.06, 0.18)
            yd = np.array([0, 0, 1.0])
            rot = rng.uniform(-0.6, 0.6)
            xd = hor * math.cos(rot) + yd * math.sin(rot)
            yd2 = np.cross(out, xd)
            BUSH.card(pc, xd, -yd2 if yd2[2] < 0 else yd2, s_, s_, FOLIAGE, UV_BROAD if rng.random() < 0.8 else UV_FLOWER,
                      normal_center=pc - out * 1.5, bend=0.05)
    elif k == 'rock':
        for i in range(int(3 + size * 2)):
            p = p0 + np.array([rng.uniform(-size, size) * 0.7, rng.uniform(-size, size) * 0.5, rng.uniform(-0.3, 0.4)])
            if rng.random() < 0.5:
                fern_clump(p, rng.uniform(1.0, 1.8))
            else:
                bush(p, rng.uniform(0.6, 1.1))
        hang(p0 + np.array([0, -size * 0.6, 0]), rng.uniform(3, 6), 2.0, out=np.array([0, -1, 0.]), cross=False)


# ----------------------------------------------------------------------------- canal edges
for y in np.arange(-26.5, 20.5, 1.05):
    if rng.random() < 0.6:
        fern_clump((-6.05, y + rng.uniform(-0.4, 0.4), 0.15), rng.uniform(0.9, 1.5), n=4)
    if rng.random() < 0.6:
        fern_clump((6.05, y + rng.uniform(-0.4, 0.4), 0.15), rng.uniform(0.9, 1.5), n=4)
    if rng.random() < 0.8:
        hang((5.95 - rng.uniform(0, 0.1), y + rng.uniform(-0.3, 0.3), QR + 0.05), rng.uniform(1.4, 2.6), rng.uniform(1.4, 2.0), out=np.array([-1.0, 0, 0]), cross=False)
    if rng.random() < 0.9:
        hang((-5.95 + rng.uniform(0, 0.1), y + rng.uniform(-0.3, 0.3), QL + 0.15), rng.uniform(1.0, 1.9), rng.uniform(1.3, 2.0), out=np.array([1.0, 0, 0]), cross=False)
    if rng.random() < 0.45:
        s_ = rng.uniform(1.0, 1.8)
        BUSH.card(np.array([5.9, y, s_ * 0.45]), np.array([0, 1.0, 0]), np.array([0, 0, 1.0]), s_, s_, FOLIAGE, UV_BROAD,
                  normal_center=np.array([7.5, y, 0.5]), bend=0.05)
# extra-dense overgrowth on both canal walls near the start (fills the foreground like the reference)
for y in np.arange(-27.0, -10.0, 0.7):
    hang((5.95, y + rng.uniform(-0.2, 0.2), QR + 0.1), rng.uniform(1.8, 2.9), rng.uniform(1.6, 2.2), out=np.array([-1.0, 0, 0]), cross=False)
    hang((-5.95, y + rng.uniform(-0.2, 0.2), QL + 0.2), rng.uniform(1.3, 2.4), rng.uniform(1.5, 2.2), out=np.array([1.0, 0, 0]), cross=False)
    for (xw, cx_) in ((5.88, 7.5), (-5.88, -7.5)):
        if rng.random() < 0.8:
            s_ = rng.uniform(1.2, 2.0)
            BUSH.card(np.array([xw, y, rng.uniform(0.2, 1.0) + s_ * 0.4]), np.array([0, 1.0, 0]), np.array([0, 0, 1.0]), s_, s_, FOLIAGE,
                      UV_BROAD if rng.random() < 0.8 else UV_FLOWER, normal_center=np.array([cx_, y, 0.5]), bend=0.05)
# floating leaves / water plants
for y in np.arange(-26.5, 20.5, 0.75):
    for side in (-1, 1):
        if rng.random() < 0.5:
            s_ = rng.uniform(0.8, 1.7)
            x = side * (6.0 - rng.uniform(0.3, 1.3))
            a = rng.uniform(0, 2 * PI)
            BUSH.card(np.array([x, y, 0.03 + rng.uniform(0, 0.02)]), np.array([math.cos(a), math.sin(a), 0]),
                      np.array([-math.sin(a), math.cos(a), 0]), s_, s_, FOLIAGE, UV_BROAD if rng.random() < 0.85 else UV_FLOWER,
                      normal_center=np.array([x, y, -2.0]))
# shrubs against the building bases
for (x, y0, y1) in [(-10.4, -26.5, -18.8), (-9.9, -18.2, -10.4), (-10.9, -2.2, -0.3), (-11.4, 3.5, 5.8), (-10.4, 6.2, 12.2), (-11.9, 12.8, 14.0)]:
    for y in np.arange(y0, y1, 1.3):
        r = rng.uniform(0.6, 1.0)
        bush((x + rng.uniform(-0.2, 0.2), y, QL + r * 0.7), r, flowers=rng.random() < 0.55)
for y in np.arange(-26.5, 20.5, 1.4):
    if 11.4 < y < 13.6 or -0.2 < y < 4.2:
        continue
    if rng.random() < 0.75:
        r = rng.uniform(0.55, 0.95)
        bush((8.05 + rng.uniform(-0.15, 0.1), y, QR + r * 0.7), r, flowers=rng.random() < 0.5)
for i in range(60):
    x, y = rng.uniform(-10.5, -6.7), rng.uniform(-26.5, 20.5)
    fern_clump((x, y, QL + 0.05), rng.uniform(0.6, 1.1), n=4)
# podium walls (front / back): ivy curtains + climbing leaves
for x in np.arange(-31.0, 31.0, 1.6):
    if abs(x) < 6.5:
        continue
    for (yy, o, zt) in ((20.85, -1.0, BT), (-26.85, 1.0, 9.0)):
        if rng.random() < 0.95:
            hang((x + rng.uniform(-0.5, 0.5), yy, zt), rng.uniform(3.5, zt - 0.3), rng.uniform(1.8, 2.8), out=np.array([0, o, 0]), cross=False)
        if rng.random() < 0.5:
            s_ = rng.uniform(1.4, 2.6)
            BUSH.card(np.array([x, yy, rng.uniform(0.5, zt - 3.0)]), np.array([1.0, 0, 0]), np.array([0, 0, 1.0]), s_, s_, FOLIAGE, UV_BROAD,
                      normal_center=np.array([x, yy - o * 1.5, 2.0]), bend=0.05)
# bridges overgrown
for (bx, by, bw, bz, L) in ((0.0, 2.0, 2.8, QR, 9.2), (-1.95, 19.4, 3.0, 15.5, 11.1)):
    for side in (-1, 1):
        yy = by + side * bw / 2
        for x in np.arange(-L + 0.6, L - 0.4, 1.3):
            if rng.random() < 0.5:
                r = rng.uniform(0.45, 0.75)
                bush((bx + x, yy - side * 0.3, bz + 1.15 + r * 0.6), r, flowers=rng.random() < 0.5)
            if rng.random() < 0.65:
                hang((bx + x + rng.uniform(-0.4, 0.4), yy + side * 0.12, bz + 1.1), rng.uniform(1.2, 3.6 if bz > 10 else 2.4), rng.uniform(1.2, 1.9),
                     out=np.array([0, side * 1.0, 0]), cross=False)

# overgrown window sills: planters + trailing ivy
import archlib
for (p, out, w) in archlib.SILLS:
    if p[2] < 3.0 or rng.random() > 0.38:
        continue
    for k in range(max(1, int(w / 0.6))):
        q = p + np.cross([0, 0, 1.0], out) * (k - (int(w / 0.6) - 1) / 2) * 0.55 + out * 0.05
        bush(q + np.array([0, 0, 0.28]), rng.uniform(0.3, 0.45), flowers=rng.random() < 0.6)
    if rng.random() < 0.6:
        hang(p + out * 0.2, rng.uniform(1.0, 3.0), rng.uniform(0.9, 1.4), out=out, cross=False)
print('foliage %.1fs' % (time.time() - t0))

# ============================================================================= create Blender scene
bpy.ops.wm.read_factory_settings(use_empty=True)
mats = make_materials()
root = bpy.context.scene.collection
C_ARCH = get_coll('Architecture')
C_NAT = get_coll('Nature')
C_VEG = get_coll('Vegetation')
C_FX = get_coll('Lighting_FX')

stats = {}
for k, b in R.items():
    flat, rnd = split_by_smooth(b)
    for bb in (flat, rnd):
        ob = make_object(bb, bb.name, C_ARCH, mats)
        if ob:
            stats[ob.name] = len(ob.data.vertices)
for b, c in ((ROCKS, C_NAT), (WATER_MB, C_NAT), (BARK_MB, C_NAT), (CORE_MB, C_VEG)):
    ob = make_object(b, b.name, c, mats)
    stats[ob.name] = len(ob.data.vertices)
for b in (CANOPY, HANG, BUSH):
    b.fsmooth = [True] * len(b.faces)
    ob = make_object(b, b.name, C_VEG, mats, merge=False)
    stats[ob.name] = len(ob.data.vertices)

for ob in bpy.data.objects:
    if ob.type == 'MESH':
        # drop unused material slots
        used = set()
        mi = np.empty(len(ob.data.polygons), np.int32)
        ob.data.polygons.foreach_get('material_index', mi)
        used = set(mi.tolist())
        bpy.context.view_layer.objects.active = ob
        for i in reversed(range(len(ob.material_slots))):
            if i not in used:
                ob.active_material_index = i
                with bpy.context.temp_override(object=ob):
                    bpy.ops.object.material_slot_remove()

# ----------------------------------------------------------------------------- light + world + cameras
sun = bpy.data.lights.new('Sun_ThroughCanopy', 'SUN')
sun.energy = 7.0
sun.angle = math.radians(1.5)
sun.color = (1.0, 0.96, 0.88)
so = bpy.data.objects.new('Sun_ThroughCanopy', sun)
so.rotation_euler = (math.radians(22), math.radians(-6), math.radians(170))
C_FX.objects.link(so)
w = bpy.data.worlds.new('Sky')
w.use_nodes = True
bg = w.node_tree.nodes['Background']
bg.inputs['Color'].default_value = (0.78, 0.86, 0.95, 1)
bg.inputs['Strength'].default_value = 1.6
bpy.context.scene.world = w


def add_cam(name, loc, rot_deg, lens):
    cd = bpy.data.cameras.new(name)
    cd.lens = lens
    cd.sensor_width = 36
    cd.clip_end = 300
    co = bpy.data.objects.new(name, cd)
    co.location = loc
    co.rotation_euler = [math.radians(a) for a in rot_deg]
    C_FX.objects.link(co)
    return co


cam1 = add_cam('CAM_Canal_View', (0.6, -24.0, 1.4), (106, 0, -2), 12)
cam2 = add_cam('CAM_Rooftop_View', (0.0, -26.0, 10.9), (100, 0, 0), 12)
cam3 = add_cam('CAM_Canal_Back', (0.0, 15.0, 2.0), (98, 0, 180), 14)
bpy.context.scene.camera = cam1

sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
os.makedirs(os.path.dirname(OUT), exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=OUT)
tot = sum(stats.values())
for k, v in sorted(stats.items()):
    print('%-22s %8d verts' % (k, v))
print('TOTAL verts', tot, ' time %.1fs' % (time.time() - t0))
