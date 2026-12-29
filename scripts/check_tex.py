"""Декодирует BC1-текстуры из assets.pak и складывает в контрольный лист (проверка компрессора)."""
import struct, numpy as np, sys
from PIL import Image
d = open(sys.argv[1], 'rb').read()
n = struct.unpack_from('<I', d, 4)[0]; ents = {}
for i in range(n):
    name, off, sz = struct.unpack_from('<64sII', d, 8 + i * 72); ents[name.rstrip(b'\0').decode()] = (off, sz)
def load(name):
    off, sz = ents[name]; w, h, fmt, srgb, nm = struct.unpack_from('<5I', d, off); p = off + 20; out = []
    for m in range(nm):
        mo, mw, mh = struct.unpack_from("<3I", d, p); p += 12
        out.append((fmt, mw, mh, d[off + mo:]))
    return out
def dec_bc1(b, w, h):
    nb = w * h // 16; a = np.frombuffer(b[:nb * 8], np.uint8).reshape(nb, 8)
    c0 = a[:, 0].astype(np.uint32) | (a[:, 1].astype(np.uint32) << 8); c1 = a[:, 2].astype(np.uint32) | (a[:, 3].astype(np.uint32) << 8)
    ex = lambda c: np.stack([((c >> 11) & 31) * 8.22, ((c >> 5) & 63) * 4.04, (c & 31) * 8.22], -1)
    C0 = ex(c0); C1 = ex(c1); pal = np.stack([C0, C1, (2 * C0 + C1) / 3, (C0 + 2 * C1) / 3], 1)
    bits = np.zeros(nb, np.uint64)
    for i in range(4): bits |= a[:, 4 + i].astype(np.uint64) << (8 * i)
    idx = np.stack([(bits >> (2 * i)) & 3 for i in range(16)], 1)
    return pal[np.arange(nb)[:, None], idx].reshape(h // 4, w // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3)
tiles = []
for name in sys.argv[2:]:
    m = load('tex/%s_c.bct' % name)[0]; print(name, m[1], m[2], len(m[3]))
    tiles.append(Image.fromarray(np.clip(dec_bc1(m[3], m[1], m[2]), 0, 255).astype(np.uint8)).resize((512, 512)))
sheet = Image.new('RGB', (1024, 1024))
for i, t in enumerate(tiles): sheet.paste(t, ((i % 2) * 512, (i // 2) * 512))
sheet.save('/tmp/render/texcheck.png'); print('ok')
