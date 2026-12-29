#!/usr/bin/env python3
"""Упаковщик ассетов BODYCAM ULTRA.

Извлекает из ChestCam.html (three.js-версия) модели, скелеты, анимации,
PBR-текстуры и звуки, сжимает текстуры в BC1/BC3/BC5, генерирует
процедурные материалы (albedo + normal + AO/rough/metal/height) с mip-цепочками,
растеризует шрифт и складывает всё в один assets.pak.

Запуск: python3 pack.py <ChestCam.html> <out_dir>
"""
import sys, os, io, json, re, base64, struct, subprocess, time
import warnings
warnings.filterwarnings('ignore', category=RuntimeWarning)
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import scipy.ndimage as ndi

T0 = time.time()
def log(*a):
    print('[%5.1fs]' % (time.time() - T0), *a, flush=True)

# ---------------------------------------------------------------- контейнер
ENTRIES = []   # (name, bytes)
def add(name, data: bytes):
    ENTRIES.append((name, data))

def u32(*v): return struct.pack('<%dI' % len(v), *[max(0, min(0xffffffff, int(x))) for x in v])
def f32(*v): return struct.pack('<%df' % len(v), *v)

# ---------------------------------------------------------------- BC-сжатие
def expand565(c):
    r = (c >> 11) & 31; g = (c >> 5) & 63; b = c & 31
    return np.stack([r * 8 + r // 4, g * 4 + g // 16, b * 8 + b // 4], -1).astype(np.float32)

def pack565(c):
    c = np.clip(c, 0, 255)
    r = np.round(c[..., 0] * 31 / 255); g = np.round(c[..., 1] * 63 / 255); b = np.round(c[..., 2] * 31 / 255)
    return (r.astype(np.uint32) << 11) | (g.astype(np.uint32) << 5) | b.astype(np.uint32)

def bc1_block(col):  # col: (nb,16,3) float 0..255 -> bytes (nb,8)
    nb = col.shape[0]
    lum = col @ np.array([0.3, 0.59, 0.11], np.float32)
    best_err = np.full(nb, 1e30, np.float32); best = np.zeros((nb, 16), np.uint8); best_a = np.zeros((nb, 3)); best_b = np.zeros((nb, 3))
    cands = []
    # кандидат 1: мин/макс по яркости
    lo = col[np.arange(nb), lum.argmin(1)]; hi = col[np.arange(nb), lum.argmax(1)]
    cands.append((lo, hi))
    # кандидат 2: PCA вдоль главной оси
    mean = col.mean(1, keepdims=True); d = col - mean
    cov = np.einsum('nki,nkj->nij', d, d) / 16
    w, v = np.linalg.eigh(cov); ax = v[:, :, -1]
    proj = np.einsum('nki,ni->nk', d, ax)
    lo2 = col[np.arange(nb), proj.argmin(1)]; hi2 = col[np.arange(nb), proj.argmax(1)]
    cands.append((lo2, hi2))
    # кандидат 3/4: сжатие диапазона (уменьшает выбросы)
    for s in (0.85, 0.7):
        cands.append((mean[:, 0] + (lo - mean[:, 0]) * s, mean[:, 0] + (hi - mean[:, 0]) * s))
    ar = np.arange(nb)
    for lo_, hi_ in cands:
        for swap in (0, 1):
            a = hi_ if swap else lo_; b = lo_ if swap else hi_
            a = np.clip(a, 0, 255); b = np.clip(b, 0, 255)
            ca = expand565(pack565(a)); cb = expand565(pack565(b))
            pal = np.stack([ca, cb, (2 * ca + cb) / 3, (ca + 2 * cb) / 3], 1)   # (nb,4,3)
            dist = ((col[:, None, :, :] - pal[:, :, None, :]) ** 2).sum(-1)       # (nb,4,16)
            idx = dist.argmin(1); err = dist.min(1).sum(1)
            imp = err < best_err
            if not imp.any(): continue
            best_err = np.where(imp, err, best_err)
            best[imp] = idx[imp]; best_a[imp] = ca[imp]; best_b[imp] = cb[imp]
    # порядок c0>=c1 и индексы 0/1/2/3 соответствуют (c0,c1,(2c0+c1)/3,(c0+2c1)/3)
    c0 = pack565(best_a); c1 = pack565(best_b)
    out = np.empty((nb, 8), np.uint8)
    out[:, 0] = c0 & 0xFF; out[:, 1] = c0 >> 8
    out[:, 2] = c1 & 0xFF; out[:, 3] = c1 >> 8
    bits = np.zeros(nb, np.uint32)
    for i in range(16):
        bits |= best[:, i].astype(np.uint32) << (2 * i)
    out[:, 4:] = bits.view(np.uint8).reshape(nb, 4)
    return out.tobytes()

def bc4_block(v):  # v: (nb,16) float 0..255
    lo = v.min(1); hi = v.max(1)
    for _ in range(2):   # уточнение концов
        pal = np.stack([lo * (7 - i) / 7 + hi * i / 7 for i in range(8)], 1)
        idx = np.abs(v[:, None, :] - pal[:, :, None]).argmin(1)
        for i in range(8):
            m = idx == i
            if m.any():
                sel = np.where(m, v, np.nan)
                lo = np.where(m.any(1), np.nanmin(sel, 1), lo); hi = np.where(m.any(1), np.nanmax(sel, 1), hi)
    lo = np.clip(np.round(lo), 0, 255).astype(np.uint8); hi = np.clip(np.round(hi), 0, 255).astype(np.uint8)
    pal = np.stack([lo * (7 - i) / 7 + hi * i / 7 for i in range(8)], 1)
    idx = np.abs(v[:, None, :] - pal[:, :, None]).argmin(1)
    nb = v.shape[0]; out = np.empty((nb, 8), np.uint8); out[:, 0] = hi; out[:, 1] = lo
    bits = np.zeros(nb, np.uint32)
    for i in range(16):
        bits |= idx[:, i].astype(np.uint32) << (3 * i)
    out[:, 2] = bits & 0xFF; out[:, 3] = (bits >> 8) & 0xFF; out[:, 4] = (bits >> 16) & 0xFF; out[:, 5] = (bits >> 24) & 0xFF
    out[:, 6] = (bits >> 32) & 0xFF; out[:, 7] = (bits >> 40) & 0xFF
    return out.tobytes()

def blocks(a, bw, bh):
    if a.shape[0] < 4 or a.shape[1] < 4:   # крайние mip-уровни 1..3 px: дополняем краевыми пикселями
        a = np.pad(a, ((0, max(0, 4 - a.shape[0])), (0, max(0, 4 - a.shape[1]))) + ((0, 0),) * (a.ndim - 2), mode='edge')
    nbh, nbw = a.shape[0] // 4, a.shape[1] // 4
    return a.reshape(nbh, 4, nbw, 4, -1).transpose(0, 2, 1, 3, 4).reshape(nbh * nbw, 16, -1)

def encode_bc(img, fmt):
    """img: float32 HxWxC (0..255). fmt: 'bc1','bc3','bc5'. Возвращает байты всех блоков."""
    h, w = img.shape[:2]
    if fmt == 'bc1':
        return bc1_block(blocks(img[..., :3], 4, 4))
    if fmt == 'bc5':
        r = bc4_block(blocks(img[..., 0:1], 4, 4)[..., 0]); g = bc4_block(blocks(img[..., 1:2], 4, 4)[..., 0])
        ra = np.frombuffer(r, np.uint8).reshape(-1, 8); ga = np.frombuffer(g, np.uint8).reshape(-1, 8)
        return np.concatenate([ra[:, :2], ga[:, :2], ra[:, 2:], ga[:, 2:]], 1).tobytes()
    if fmt == 'bc3':
        a = np.frombuffer(bc4_block(blocks(img[..., 3:4], 4, 4)[..., 0]), np.uint8).reshape(-1, 8)
        c = np.frombuffer(bc1_block(blocks(img[..., :3], 4, 4)), np.uint8).reshape(-1, 8)
        return np.concatenate([a, c], 1).tobytes()
    raise ValueError(fmt)

FMT_ID = {'bc1': 0, 'bc3': 1, 'bc5': 2, 'rgba8': 3}

def mip_down(img):
    h, w = img.shape[:2]
    if h <= 1 and w <= 1: return None
    nh, nw = max(1, h // 2), max(1, w // 2)
    c = img.shape[2]
    out = np.zeros((nh, nw, c), np.float32)
    for dy in (0, 1):
        for dx in (0, 1):
            ys = np.minimum(np.arange(nh) * 2 + dy, h - 1); xs = np.minimum(np.arange(nw) * 2 + dx, w - 1)
            out += img[ys][:, xs]
    return out / 4

def to_pow2(img):
    h, w = img.shape[:2]
    nh, nw = 1 << (h - 1).bit_length(), 1 << (w - 1).bit_length()
    if (nh, nw) != (h, w):
        c = img.shape[2]
        ch = img.shape[2]
        img = np.stack([ndi.zoom(img[..., k], (nh / h, nw / w), order=3)[:nh, :nw] for k in range(ch)], -1).astype(np.float32)
        if c != img.shape[2]:
            img = np.concatenate([img, np.zeros((nh, nw, c - img.shape[2]), np.float32)], 2)
    return img

def bake_texture(name, img, fmt, srgb=False, max_size=1024, min_mips_to_strip=0):
    img = to_pow2(np.ascontiguousarray(img.astype(np.float32)))
    while img.shape[0] > max_size or img.shape[1] > max_size:
        img = mip_down(img)
    for _ in range(min_mips_to_strip):
        img = mip_down(img)
    mips = []; mip = img
    while mip is not None:
        mips.append(mip); mip = mip_down(mip)
    # блоки 4×4: последние уровни не могут быть уже 4 текселей
    while mips and (mips[-1].shape[0] < 4 or mips[-1].shape[1] < 4) and len(mips) > 1:
        mips.pop()
    mips[-1] = np.ascontiguousarray(mips[-1][:max(4, mips[-1].shape[0]), :max(4, mips[-1].shape[1])])
    hdr = u32(mips[0].shape[1], mips[0].shape[0], FMT_ID[fmt], 1 if srgb else 0, len(mips))
    off = 20 + 12 * len(mips); parts = [hdr]; offs = b''
    for m in mips:
        offs += u32(off, m.shape[1], m.shape[0])
        d = m.astype(np.uint8).tobytes() if fmt == 'rgba8' else encode_bc(m, fmt)
        parts.append(d); off += len(d)
    return hdr + offs + b''.join(parts[1:])

# ---------------------------------------------------------------- шум
def value_noise(size, cells, seed, octaves=1, persistence=0.5, aniso=(1, 1)):
    rng = np.random.default_rng(seed); out = np.zeros((size, size), np.float32); amp = 1; norm = 0; c = cells
    for o in range(octaves):
        ch, cw = max(2, int(c * aniso[0])), max(2, int(c * aniso[1]))
        g = rng.random((ch + 1, cw + 1)).astype(np.float32)
        g[-1] = g[0]; g[:, -1] = g[:, 0]
        big = ndi.zoom(g, (size / ch, size / cw), order=3)[:size, :size]
        out += big * amp; norm += amp; amp *= persistence; c *= 2
    out /= norm
    return np.clip(out, 0, 1)

def worley(size, cells, seed, kind='f1'):
    rng = np.random.default_rng(seed)
    pts = rng.random((cells, cells, 2))
    ys, xs = np.mgrid[0:size, 0:size].astype(np.float32)
    fx = xs * cells / size; fy = ys * cells / size
    cx = np.floor(fx).astype(int); cy = np.floor(fy).astype(int)
    best = np.full((size, size), 9.0, np.float32); best2 = np.full((size, size), 9.0, np.float32)
    ids = np.full((size, size), -1, np.int32)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            nx = cx + dx; ny = cy + dy
            p = pts[ny % cells, nx % cells]
            d = np.hypot(fx - (nx + p[..., 0]), fy - (ny + p[..., 1]))
            upd = d < best
            best2 = np.where(upd, best, np.minimum(best2, d))
            ids = np.where(upd, (ny % cells) * cells + (nx % cells), ids)
            best = np.where(upd, d, best)
    if kind == 'f2f1': return np.clip(best2 - best, 0, 1), ids
    return np.clip(best, 0, 1), ids

def normal_from_height(h, strength=2.0):
    gx = ndi.sobel(h, axis=1) / 8 * strength; gy = ndi.sobel(h, axis=0) / 8 * strength
    n = np.stack([-gx, gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return (n * 0.5 + 0.5) * 255

def srgb_lin(a): return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)

def height_to_normal(h, strength):
    """Карта высоты -> карта нормалей и AO (по локальной кривизне)."""
    n = normal_from_height(h, strength)
    ao = np.clip(1 - np.maximum(0, (ndi.gaussian_filter(h, 3) - h)) * 6, 0.25, 1)
    return n, ao

def make_material(name, alb, height, rough, metal, ao=None, normal_strength=2.5, size=1024):
    """alb,height,rough,metal: HxW или HxWx3 float 0..1. Собирает три текстуры."""
    if alb.ndim == 2: alb = np.stack([alb] * 3, -1)
    n, ao_ = height_to_normal(height, normal_strength)
    if ao is None: ao = ao_
    rmah = np.stack([ao, rough, metal, np.clip(height, 0, 1)], -1) * 255
    add('tex/%s_c.bct' % name, bake_texture(name + '_c', alb * 255, 'bc1', srgb=True, max_size=size))
    add('tex/%s_n.bct' % name, bake_texture(name + '_n', n, 'bc5', max_size=size // 2))
    add('tex/%s_r.bct' % name, bake_texture(name + '_r', rmah, 'bc3', max_size=size))
    log('материал', name)

def gen_procedural_textures(size=1024):
    s = size
    # --- АСФАЛЬТ ---
    base = 0.10 + value_noise(s, 8, 11, 5) * 0.07 + value_noise(s, 90, 12, 2) * 0.05
    agg, ids = worley(s, 150, 13); edge, _ = worley(s, 150, 13, 'f2f1')
    tint = np.random.default_rng(14).random(ids.max() + 1)[ids]
    stone = np.clip(1 - agg * 2.2, 0, 1) * (edge > 0.08)
    alb = base[..., None] * np.ones(3) + stone[..., None] * (0.05 + 0.20 * tint[..., None]) * np.array([1.0, 0.97, 0.93])
    crack = np.clip(1 - np.abs(value_noise(s, 5, 15, 3) * 2 - 1) * 9, 0, 1) * (value_noise(s, 3, 16, 2) > 0.45)
    alb *= (1 - crack[..., None] * 0.7)
    h = 0.35 + stone * 0.5 + value_noise(s, 200, 17, 2) * 0.15 - crack * 0.5
    rough = np.clip(0.78 + (value_noise(s, 20, 18, 3) - 0.5) * 0.25 + tint * 0.1 - stone * 0.08, 0.4, 1)
    make_material('asphalt', alb, h, rough, np.zeros_like(h), normal_strength=3.0)
    # --- КИРПИЧ (старый, с потёртостями) ---
    bw, bh = s // 4, s // 12
    ys, xs = np.mgrid[0:s, 0:s]
    row = ys // bh; xoff = (row % 2) * (bw // 2); col = (xs + xoff) // bw
    rng = np.random.default_rng(21); bid = (row * 97 + col) % 1000
    br = rng.random(1000)[bid]
    mx = (xs + xoff) % bw; my = ys % bh; mortar = 5
    mm = (mx < mortar) | (my < mortar) | (mx >= bw - mortar) | (my >= bh - mortar)
    brickcol = np.array([0.46, 0.20, 0.13]) * (0.6 + 0.8 * br[..., None]) + (value_noise(s, 60, 22, 3)[..., None] - 0.5) * 0.12
    soot = value_noise(s, 6, 23, 4)[..., None]
    brickcol = brickcol * (0.75 + 0.5 * soot) + np.array([0.08, 0.06, 0.05]) * (soot > 0.68) * (soot - 0.68) * 2
    mortarcol = np.array([0.52, 0.50, 0.46]) * (0.8 + 0.4 * value_noise(s, 120, 24, 2)[..., None])
    alb = np.where(mm[..., None], mortarcol, brickcol)
    dist_edge = np.minimum.reduce([mx, my, bw - 1 - mx, bh - 1 - my]).astype(np.float32) / mortar
    hb = np.clip(dist_edge, 0, 1) * 0.55 + value_noise(s, 80, 25, 2) * 0.08
    h = np.where(mm, 0.05 + value_noise(s, 100, 26, 2) * 0.05, 0.4 + hb)
    rough = np.where(mm, 0.92, 0.72 + (value_noise(s, 40, 27, 2) - 0.5) * 0.3)
    make_material('brick', alb, h, rough, np.zeros_like(h), normal_strength=2.5)
    # --- РЖАВЫЙ МЕТАЛЛ ---
    streak = value_noise(s, 7, 31, 5, aniso=(0.12, 1))
    fine = value_noise(s, 60, 32, 3)
    rust = np.clip((streak * 0.7 + fine * 0.3 - 0.42) * 4, 0, 1)
    steel = np.stack([0.36, 0.37, 0.38], -1) * (0.85 + 0.3 * value_noise(s, 30, 33, 2)[..., None])
    rustcol = np.array([0.36, 0.15, 0.06]) * (0.5 + 1.2 * fine[..., None]) + np.array([0.10, 0.03, 0.0]) * (value_noise(s, 200, 34, 2)[..., None])
    alb = steel * (1 - rust[..., None]) + rustcol * rust[..., None]
    h = 0.5 + rust * (value_noise(s, 90, 35, 3) - 0.5) * 0.6 + (value_noise(s, 300, 36, 1) - 0.5) * 0.08
    rough = 0.32 + rust * 0.6 + (fine - 0.5) * 0.1
    metal = 0.95 - rust * 0.75
    make_material('rustmetal', alb, h, rough, metal, normal_strength=2.2)
    # --- ПЛАСТИК (панель, микроцарапины) ---
    scratch = np.clip(1 - np.abs(value_noise(s, 9, 41, 1, aniso=(0.03, 1)) * 2 - 1) * 40, 0, 1) + np.clip(1 - np.abs(value_noise(s, 11, 42, 1, aniso=(1, 0.03)) * 2 - 1) * 40, 0, 1)
    scratch = np.clip(scratch * (value_noise(s, 4, 43, 1) > 0.55), 0, 1)
    grain = value_noise(s, 400, 44, 1)
    col = np.array([0.20, 0.22, 0.24])
    alb = col * (0.9 + 0.2 * value_noise(s, 12, 45, 2)[..., None]) + scratch[..., None] * 0.18 + (grain[..., None] - 0.5) * 0.03
    h = 0.5 + (grain - 0.5) * 0.05 - scratch * 0.25
    rough = 0.38 + (grain - 0.5) * 0.1 - scratch * 0.15 + value_noise(s, 8, 46, 2) * 0.12
    make_material('plastic', alb, h, rough, np.zeros_like(h), normal_strength=2.0)
    # --- ПЛИТКА (кафель, потёртый) ---
    tw = s // 4
    tx = xs // tw; ty = ys // tw; mx = xs % tw; my = ys % tw; g = 4
    grout = (mx < g) | (my < g) | (mx >= tw - g) | (my >= tw - g)
    tid = (tx * 31 + ty * 17) % 500; tr = np.random.default_rng(51).random(500)[tid]
    tilec = np.array([0.62, 0.63, 0.60]) * (0.9 + 0.2 * tr[..., None])
    dirt = np.clip((value_noise(s, 5, 52, 4) - 0.45) * 2.5, 0, 1) * 0.5
    alb = np.where(grout[..., None], np.array([0.30, 0.29, 0.27]) * (0.8 + 0.4 * value_noise(s, 100, 53, 2)[..., None]), tilec * (1 - dirt[..., None]) + np.array([0.18, 0.15, 0.11]) * dirt[..., None])
    de = np.minimum.reduce([mx, my, tw - 1 - mx, tw - 1 - my]).astype(np.float32) / g
    h = np.where(grout, 0.1, 0.5 + np.clip(de, 0, 1) * 0.25 - dirt * 0.05)
    rough = np.where(grout, 0.9, 0.12 + dirt * 0.5 + value_noise(s, 20, 54, 2) * 0.05)
    make_material('tile', alb, h, rough, np.zeros_like(h), normal_strength=3.0)
    # --- ГРУНТ / ЗЕМЛЯ ---
    n1 = value_noise(s, 6, 61, 6); n2 = value_noise(s, 50, 62, 3)
    alb = (np.array([0.25, 0.19, 0.13]) * (0.5 + n1[..., None] * 0.9) + (n2[..., None] - 0.5) * 0.10) * (1 + 0.4 * value_noise(s, 3, 63, 2)[..., None])
    pb, pids = worley(s, 120, 64); pe, _ = worley(s, 120, 64, 'f2f1')
    peb = np.clip(1 - pb * 2.5, 0, 1) * (pe > 0.06) * (value_noise(s, 3, 65, 1) > 0.55)
    alb = alb * (1 - peb[..., None]) + np.array([0.42, 0.40, 0.36])[None, None] * peb[..., None]
    h = 0.4 + n1 * 0.3 + (n2 - 0.5) * 0.15 + peb * 0.3
    rough = 0.85 + (n2 - 0.5) * 0.2
    make_material('dirt', alb, h, rough, np.zeros_like(h), normal_strength=3.0)
    # --- ИЗНОС: R=царапины, G=пыль, B=каверны ---
    scr = np.zeros((s, s), np.float32)
    rng = np.random.default_rng(71)
    img = Image.new('L', (s, s), 0); dr = ImageDraw.Draw(img)
    for i in range(260):
        x, y = rng.random(2) * s; ang = rng.random() * 6.28; ln = 30 + rng.random() * 260
        dr.line([(x, y), (x + np.cos(ang) * ln, y + np.sin(ang) * ln)], fill=int(120 + rng.random() * 135), width=1 if rng.random() < 0.8 else 2)
    for i in range(500):
        x, y = rng.random(2) * s; r = 2 + rng.random() * 9
        dr.ellipse([x - r, y - r * 0.6, x + r, y + r * 0.6], fill=int(rng.random() * 100))
    scr = ndi.gaussian_filter(np.asarray(img).astype(np.float32) / 255, 0.6)
    dust = np.clip(value_noise(s, 8, 72, 5) * 0.6 + value_noise(s, 70, 73, 2) * 0.4, 0, 1)
    pit, _ = worley(s, 180, 74); cav = np.clip(1 - pit * 3, 0, 1) * (value_noise(s, 4, 75, 1) > 0.6)
    wear = np.stack([scr, dust, cav, np.ones_like(scr)], -1) * 255
    add('tex/wear_r.bct', bake_texture('wear', wear, 'bc3', max_size=512))
    # --- детальная нормаль (шум, тайлится мелко) ---
    hn = value_noise(s, 48, 81, 4)
    n = normal_from_height(hn, 1.6)
    add('tex/detail_n.bct', bake_texture('detail', n, 'bc5', max_size=512))
    # --- капли дождя / шум линзы ---
    drop = np.zeros((s, s), np.float32)
    rng = np.random.default_rng(91); img = Image.new('L', (s, s), 0); dr = ImageDraw.Draw(img)
    for i in range(900):
        x, y = rng.random(2) * s; r = 1.5 + rng.random() ** 3 * 14
        dr.ellipse([x - r, y - r, x + r, y + r], fill=int(80 + rng.random() * 175))
    drop = ndi.gaussian_filter(np.asarray(img).astype(np.float32) / 255, 1.0)
    dn = normal_from_height(np.clip(drop, 0, 1), 4.0)
    add('tex/rain_n.bct', bake_texture('rain', dn, 'bc5', max_size=512))
    log('процедурные текстуры готовы')

# ---------------------------------------------------------------- ассеты из HTML
def b64img(s):
    return np.asarray(Image.open(io.BytesIO(base64.b64decode(s.split(',', 1)[1]))).convert('RGB')).astype(np.float32)

def decode_mesh(m, skinned):
    p = np.frombuffer(base64.b64decode(m['p']), np.uint16).reshape(-1, 3).astype(np.float32)
    lo = np.array(m['lo'], np.float32); hi = np.array(m['hi'], np.float32)
    pos = lo + p / 65535 * (hi - lo)
    nor = np.frombuffer(base64.b64decode(m['n']), np.int8).reshape(-1, 3).astype(np.float32) / 127
    u = np.frombuffer(base64.b64decode(m['u']), np.uint16).reshape(-1, 2).astype(np.float32)
    ulo = np.array(m['ulo'], np.float32); uhi = np.array(m['uhi'], np.float32)
    uv = ulo + u / 65535 * (uhi - ulo)
    idx = np.frombuffer(base64.b64decode(m['i']), np.uint16).astype(np.uint32)
    n = len(pos)
    out_v = pos.astype(np.float32).tobytes()
    # нормали: 4 × int8 (w = spare: маска тонировки / износ)
    ni8 = np.clip(np.round(nor * 127), -127, 127).astype(np.int8)
    spare = np.zeros((n, 1), np.int8)
    j = np.zeros((n, 4), np.uint8); w = np.zeros((n, 4), np.uint8)
    if skinned:
        j = np.frombuffer(base64.b64decode(m['j']), np.uint8).reshape(-1, 4)
        w = np.frombuffer(base64.b64decode(m['w']), np.uint8).reshape(-1, 4)
        if 'm' in m and m['m']:
            spare = np.frombuffer(base64.b64decode(m['m']), np.uint8).reshape(-1, 1)
    nrm = np.concatenate([ni8, spare], 1).tobytes()
    hdr = u32(n, len(idx), 1 if skinned else 0) + f32(*np.concatenate([lo, hi]))
    return hdr + out_v + nrm + uv.tobytes() + j.tobytes() + w.tobytes() + idx.astype(np.uint16 if n < 65536 else np.uint32).tobytes()

def decode_bones(defs):
    out = b''
    for b in defs:
        out += u32(b['p'] if b['p'] is not None else 0xFFFFFFFF) + f32(*b['t']) + f32(*b['q'])
    return u32(len(defs)) + out

def decode_clip(c, bone_index, trans_bone):
    frames = c['f']; names = list(c['q'].keys()); fps = (frames - 1) / c['d'] if c['d'] else 30
    data = np.zeros((frames, len(bone_index), 4), np.float32)
    for name, b64 in c['q'].items():
        if name not in bone_index: continue
        q = np.frombuffer(base64.b64decode(b64), np.int16).reshape(-1, 4).astype(np.float32) / 32767
        if len(q) == 1: q = np.repeat(q, frames, 0)
        data[:, bone_index[name]] = q[:frames]
    tr = np.array(c['p'], np.float32).reshape(-1, 3)[:frames]
    hdr = u32(frames, len(bone_index), bone_index[trans_bone]) + f32(fps) + f32(*tr.reshape(-1))
    return hdr + data.astype(np.float32).tobytes()

def decode_audio(b64):
    raw = base64.b64decode(b64)
    p = subprocess.run(['ffmpeg', '-v', 'error', '-i', 'pipe:0', '-f', 's16le', '-ac', '1', '-ar', '44100', '-'], input=raw, capture_output=True)
    if p.returncode != 0 or len(p.stdout) < 100: raise RuntimeError(p.stderr[:200])
    return u32(44100, len(p.stdout) // 2) + p.stdout

def bake_fonts():
    chars = [chr(c) for c in range(32, 127)] + [chr(c) for c in range(0x400, 0x450)] + list('—–…«»№')
    faces = {'ui': '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf',
             'mono': '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'}
    for key, path in faces.items():
        size = 40
        font = ImageFont.truetype(path, size)
        glyph = []
        W = 2048; x = 2; y = 2; rowh = 0
        img = Image.new('L', (W, 1024), 0); dr = ImageDraw.Draw(img)
        for ch in chars:
            bbox = font.getbbox(ch)
            w = max(1, bbox[2] - bbox[0]); h = max(1, bbox[3] - bbox[1])
            if x + w + 2 > W: x = 2; y += rowh + 2; rowh = 0
            dr.text((x - bbox[0], y - bbox[1]), ch, font=font, fill=255)
            glyph.append((ord(ch), x, y, w, h, bbox[0] - font.getbbox('H')[0] if ch != ' ' else 0, -bbox[1], font.getlength(ch)))
            x += w + 2; rowh = max(rowh, h)
        a = np.asarray(img)[:y + rowh + 2]
        hdr = u32(size, a.shape[1], a.shape[0], len(glyph))
        g = b''.join(u32(cp) + struct.pack('<HHHHhh', xx, yy, w, h, -ox, oy) + struct.pack('<f', adv) for cp, xx, yy, w, h, ox, oy, adv in glyph)
        add('font_%s.bft' % key, hdr + g + a.tobytes())

def main():
    src, out = sys.argv[1], sys.argv[2]
    html = open(src, encoding='utf-8').read()
    blocks = [m.group(1) for m in re.finditer(r'<script[^>]*>(.*?)</script>', html, re.S)]
    s3 = blocks[3]
    P, end = json.JSONDecoder().raw_decode(s3[s3.index('{'):])
    i = s3.index('const SOUNDS=') + len('const SOUNDS=')
    U, _ = json.JSONDecoder().raw_decode(s3[i:])
    r = s3[end:]; S, _ = json.JSONDecoder().raw_decode(r[r.index('{'):])
    log('пакет прочитан')

    # текстуры поверхностей
    SURF = ['concrete', 'wood', 'wood_planks', 'metal_smooth', 'corrugated', 'plaster', 'stone_block', 'stone_rubble', 'fabric', 'rock',
            'g_sand', 'g_grass', 'g_jungle', 'g_dirt', 'g_mud', 'g_field', 'g_concrete']
    ROUGH = {'concrete': .85, 'wood': .7, 'wood_planks': .62, 'metal_smooth': .35, 'corrugated': .55, 'plaster': .9, 'stone_block': .85, 'stone_rubble': .95,
             'fabric': 1.0, 'rock': .9, 'g_sand': .95, 'g_grass': 1.0, 'g_jungle': 1.0, 'g_dirt': .95, 'g_mud': .8, 'g_field': 1.0, 'g_concrete': .88}
    METAL = {'metal_smooth': .9, 'corrugated': .8}
    for n in SURF:
        m = P['maps'][n]
        c = b64img(m['c']); nn = b64img(m['n']); s = c.shape[0]
        h = (c.mean(-1) / 255) * 0.6 + (ndi.zoom(nn[..., 2] / 255, c.shape[0] / nn.shape[0]) - 0.6) * 1.2
        h = ndi.gaussian_filter(h, 1.0)
        ao = np.clip(1 - np.maximum(0, ndi.gaussian_filter(h, 5) - h) * 5, 0.3, 1)
        rng = np.random.default_rng(hash(n) % 1000)
        rough = np.clip(ROUGH[n] + (c.mean(-1) / 255 - 0.5) * 0.35, 0.2, 1)
        metal = np.full((s, s), METAL.get(n, 0.0), np.float32)
        add('tex/%s_c.bct' % n, bake_texture(n + '_c', c, 'bc1', srgb=True))
        add('tex/%s_n.bct' % n, bake_texture(n + '_n', nn, 'bc5'))
        rmah = np.stack([ao, rough, metal, h], -1) * 255
        add('tex/%s_r.bct' % n, bake_texture(n + '_r', rmah, 'bc3'))
    log('текстуры поверхностей')
    gen_procedural_textures()

    # персонажи и руки
    for n, c in P['chars'].items():
        add('mesh/%s.bcm' % n, decode_mesh(c['mesh'], True))
        add('skel/%s.bsk' % n, decode_bones(c['bones']))
        cc = b64img(c['c']); nn = b64img(c['nm'])
        add('tex/%s_c.bct' % n, bake_texture(n + '_c', cc, 'bc1', srgb=True))
        add('tex/%s_n.bct' % n, bake_texture(n + '_n', nn, 'bc5'))
        s_ = cc.shape[0]
        rough = np.full((s_, s_, 1), 0.82, np.float32); metal = np.zeros((s_, s_, 1)); ao = np.ones((s_, s_, 1))
        h = np.full((s_, s_, 1), 0.5, np.float32)
        add('tex/%s_r.bct' % n, bake_texture(n + '_r', np.concatenate([ao, rough, metal, h], -1) * 255, 'bc3'))
    A = P['arms']
    add('mesh/arms_hi.bcm', decode_mesh(A['mesh'], True))
    add('skel/arms.bsk', decode_bones(A['bones']))
    cc = b64img(A['c']); nn = b64img(A['nm'])
    add('tex/arms_c.bct', bake_texture('arms_c', cc, 'bc1', srgb=True))
    add('tex/arms_n.bct', bake_texture('arms_n', nn, 'bc5'))
    add('tex/arms_r.bct', bake_texture('arms_r', np.concatenate([np.ones(cc.shape[:2] + (1,)), np.full(cc.shape[:2] + (1,), .7), np.zeros(cc.shape[:2] + (1,)), np.full(cc.shape[:2] + (1,), .5)], -1) * 255, 'bc3'))
    log('персонажи')

    # оружие
    for g, parts in P['guns'].items():
        man = {'c': [], 'n': [], 'r': []}
        for mi, (mn, m) in enumerate(parts['mats'].items()):
            cc = b64img(m['c']); nn = b64img(m['nm']) if m['nm'] else None; mr = b64img(m['mr']) if m['mr'] else None
            f = m.get('f', [1, 1, 1]); rough = m.get('rough', 1); metal = m.get('metal', 1)
            name = 'gun_%s_%d' % (g, mi)
            add('tex/%s_c.bct' % name, bake_texture(name + '_c', cc, 'bc1', srgb=True))
            if nn is not None: add('tex/%s_n.bct' % name, bake_texture(name + '_n', nn, 'bc5'))
            if mr is not None:
                s_ = mr.shape[0]
                rmah = np.stack([np.ones((s_, s_)), np.clip(mr[..., 1] * rough, 0, 1), np.clip(mr[..., 2] * metal, 0, 1), mr[..., 0] * 0.5 + 0.25], -1) * 255
                add('tex/%s_r.bct' % name, bake_texture(name + '_r', rmah, 'bc3'))
            man['c'].append(name + '_c'); man['n'].append(name + '_n' if nn is not None else ''); man['r'].append(name + '_r' if mr is not None else '')
        body = b''; cnt = 0; mat_names = list(parts['mats'].keys())
        for pi, p in enumerate(parts['parts']):
            for lod in ('hi', 'lo'):
                d = decode_mesh(p[lod], False)
                body += u32(mat_names.index(p['mat']), 1 if p.get('mag') else 0, pi) + d
                cnt += 1
        idx = b''.join(struct.pack('<64s64s64s', a.encode(), b.encode(), c.encode()) for a, b, c in zip(man['c'], man['n'], man['r']))
        add('gun/%s.bgn' % g, u32(len(man['c']), cnt) + idx + body)
    log('оружие')

    # анимации (скелет общий для всех персонажей)
    bone_names = [b['n'] for b in P['chars']['cap']['bones']]
    bone_index = {n: i for i, n in enumerate(bone_names)}
    for name, c in P['anim'].items():
        add('anim/%s.bcl' % name, decode_clip(c, bone_index, 'pelvis'))
    log('анимации')

    # звук
    for key, lst in S.items():
        for i, b64 in enumerate(lst):
            add('snd/%s_%d.bwm' % (key, i), decode_audio(b64))
    for key, b64 in U.items():
        add('snd/%s.bwm' % key, decode_audio(b64))
    log('звук')
    bake_fonts()

    # итоговый контейнер
    toc = u32(0x4243414D, len(ENTRIES))
    off = 8 + len(ENTRIES) * 72
    body = b''
    for name, data in ENTRIES:
        toc += struct.pack('<64sII', name.encode(), off + len(body), len(data)); body += data
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'assets.pak'), 'wb') as f:
        f.write(toc + body)
    log('готово: %d файлов, %.1f МБ' % (len(ENTRIES), (len(toc) + len(body)) / 1e6))

if __name__ == '__main__':
    main()
