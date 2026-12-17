"""Remap the flat painted UV textures to the concept-art palettes, upscale to 2K, bleed colours past island
borders, and write a label map (one grey level per material region) for the bake shader."""
import cv2, numpy as np, sys

CFG = {
    'player': dict(src='in/player.png', pal=[
        # original hex, new hex, label
        ('FCFCFC', None, 0),        # background
        ('F6E4CC', 'F4EADB', 2),    # cream cloth / petals
        ('FCF6F0', 'F4EADB', 2), ('FCF6EA', 'F4EADB', 2), ('F6EAD8', 'F4EADB', 2),
        ('EAD2AE', 'E8D3B3', 2),    # warm cream
        ('603C66', '5A3A8C', 1),    # purple cloak
        ('4E3660', '3D285E', 1),    # deep purple
        ('D8BA6C', 'EBC262', 3),    # gold ornaments
        ('C08A4E', 'DFA640', 3),    # crown / flower heart gold
        ('362448', '1F1430', 4), ('362A48', '231833', 4),   # shadow body
        ('609678', '4E9270', 5), ('788466', '5C7E46', 5),   # leaves / vine
        ('FCF6C0', 'EEF8A6', 6), ('D8DE8A', 'C8E27A', 6),   # eyes (emissive)
    ]),
    'boss': dict(src='in/boss.png', pal=[
        ('FCFCFC', None, 0),
        ('423036', '3A2A2D', 1), ('483636', '3A2A2D', 1), ('483036', '3A2A2D', 1),   # fur
        ('A2241E', 'A12B1D', 2), ('B42418', 'A12B1D', 2), ('A22A24', 'A12B1D', 2),   # red cloth
        ('F68A36', 'F39B3A', 3), ('F68A3C', 'F39B3A', 3), ('F08436', 'F39B3A', 3),   # orange stitches / cuffs
    ]),
}


def hx(h):
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], np.float32)


def run(name, size=2048):
    c = CFG[name]
    a = cv2.imread(c['src'])[..., ::-1].astype(np.float32)
    pal_o = np.stack([hx(p[0]) for p in c['pal']])
    d = ((a[:, :, None, :] - pal_o[None, None]) ** 2).sum(-1)
    idx = np.argmin(d, -1)
    lab = np.array([p[2] for p in c['pal']])[idx].astype(np.uint8)
    lab[np.sqrt(d.min(-1)) > 14] = 0          # anti-aliased blend pixels are not trusted
    lab = cv2.erode((lab > 0).astype(np.uint8), np.ones((3, 3), np.uint8)) * lab
    newc = np.stack([hx(p[1]) if p[1] else np.array([255, 255, 255.]) for p in c['pal']])
    col = newc[idx]
    # upscale (nearest) + mode filter to smooth the painted edges
    lab2 = cv2.resize(lab, (size, size), interpolation=cv2.INTER_NEAREST)
    lab2 = cv2.medianBlur(lab2, 5)
    col2 = cv2.resize(col.astype(np.uint8), (size, size), interpolation=cv2.INTER_NEAREST)
    # rebuild colour from smoothed labels where the label changed
    col2 = col2.astype(np.float32)
    # bleed: fill background (label 0) with nearest island colour/label
    fg = (lab2 > 0).astype(np.uint8)
    dist, near = cv2.distanceTransformWithLabels(1 - fg, cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL)
    ys, xs = np.nonzero(fg)
    lut_y = np.zeros(near.max() + 1, np.int32)
    lut_x = np.zeros(near.max() + 1, np.int32)
    lab_at = near[ys, xs]
    lut_y[lab_at] = ys
    lut_x[lab_at] = xs
    ny, nx = lut_y[near], lut_x[near]
    col2 = col2[ny, nx]
    lab2 = lab2[ny, nx]
    col2 = cv2.GaussianBlur(col2, (0, 0), 0.8)
    cv2.imwrite('tex/%s_remap.png' % name, col2[..., ::-1].astype(np.uint8))
    cv2.imwrite('tex/%s_label.png' % name, (lab2.astype(np.float32) * 16).astype(np.uint8))
    print(name, 'labels', np.unique(lab2))


import os
os.makedirs('tex', exist_ok=True)
for n in sys.argv[1:]:
    run(n)
