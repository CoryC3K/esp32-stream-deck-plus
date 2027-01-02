# Packs PNG files into ../easter.bin: a count, then for each picture width, height, 256 RGBA colours and one byte per pixel.
# Usage: python3 pack.py <folder with the PNG files>. Needs: pip install pillow numpy
import glob, os, struct, sys
import numpy as np
from PIL import Image

def palette(px):                     # k-means over colours weighted with their alpha, so that faint edges don't use up colours
    f = np.concatenate([px[:, :3] * px[:, 3:] / 255, px[:, 3:]], 1).astype(np.float32)
    u = np.unique(f, axis=0)
    c = u[np.linspace(0, len(u) - 1, min(256, len(u))).astype(int)].copy()
    near = lambda a: np.concatenate([((a[i:i + 2048, None] - c[None]) ** 2).sum(2).argmin(1) for i in range(0, len(a), 2048)])
    for _ in range(12):
        n = near(u)
        for k in range(len(c)):
            if (n == k).any(): c[k] = u[n == k].mean(0)
    i = near(f)
    a = c[:, 3:]
    rgb = np.where(a > 0, c[:, :3] * 255 / np.maximum(a, 1), 0)
    pal = np.zeros((256, 4), np.uint8)
    pal[:len(c)] = np.clip(np.round(np.concatenate([rgb, a], 1)), 0, 255)
    return pal, i.astype(np.uint8)

files = sorted(glob.glob(os.path.join(sys.argv[1], '*.png')))
out = struct.pack('<I', len(files))
for f in files:
    im = Image.open(f).convert('RGBA')
    pal, i = palette(np.asarray(im).reshape(-1, 4).astype(np.float32))
    out += struct.pack('<HH', *im.size) + pal.tobytes() + i.tobytes()
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../easter.bin'), 'wb').write(out)
print(len(files), 'pictures,', len(out), 'bytes')
