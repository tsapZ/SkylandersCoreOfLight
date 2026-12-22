"""ring.py (py -3.8) <border_top.png> <out.png>: morpheus284's stone edge (156x32, repeats) bent into a round frame, 384x384, so
round places have the same frame as the cards."""
import sys

import cv2
import numpy as np
from PIL import Image

strip = np.array(Image.open(sys.argv[1]).convert("RGBA")).astype(np.float32)
strip[..., :3] *= strip[..., 3:] / 255
h, w = strip.shape[:2]
N, SS, TIMES, THICK = 384, 3, 5, 0.20
S = N * SS
y, x = np.mgrid[0:S, 0:S].astype(np.float32)
c = (S - 1) / 2
r = np.hypot(x - c, y - c) / (S / 2) * 1.0
a = (np.arctan2(y - c, x - c) / (2 * np.pi)) % 1.0
v = (0.985 - r) / THICK * h - 0.5
u = (a * TIMES * w) % w
wide = np.concatenate([strip, strip[:, :2]], 1)
v2 = np.where((v < 0) | (v > h - 1), -10, v)
out = cv2.remap(wide, u.astype(np.float32), v2.astype(np.float32), cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT, borderValue=0)
out = out.reshape(N, SS, N, SS, 4).mean((1, 3))
out[..., :3] /= np.maximum(out[..., 3:], 1e-3) / 255
Image.fromarray(np.clip(out, 0, 255).round().astype(np.uint8), "RGBA").save(sys.argv[2], optimize=True)
back = Image.new("RGBA", (N, N), (30, 70, 150, 255))
back.alpha_composite(Image.open(sys.argv[2]))
back.save("ring_view.png")
