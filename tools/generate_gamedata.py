# -*- coding: utf-8 -*-
import os, sys, math, wave, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else "build_gamedata"
RES_DIR = sys.argv[2] if len(sys.argv) > 2 else "build_assets"

def makedirs(p):
    os.makedirs(p, exist_ok=True)

def write_text(rel, content):
    p = os.path.join(OUT, rel)
    makedirs(os.path.dirname(p))
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)

def write_tga(rel, arr, keep_alpha=False):
    p = os.path.join(OUT, rel)
    makedirs(os.path.dirname(p))
    arr = np.asarray(arr)
    if keep_alpha:
        if arr.shape[2] == 3:
            alpha = np.full((arr.shape[0], arr.shape[1], 1), 255, dtype=np.uint8)
            arr = np.concatenate([arr, alpha], axis=-1)
        h, w, _ = arr.shape
        bgra = arr[:, :, [2, 1, 0, 3]].astype(np.uint8)
        hdr = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
        with open(p, "wb") as f:
            f.write(hdr)
            f.write(bgra.tobytes())
    else:
        h, w, _ = arr.shape
        bgr = arr[:, :, [2, 1, 0]].astype(np.uint8)
        hdr = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 24, 0x20)
        with open(p, "wb") as f:
            f.write(hdr)
            f.write(bgr.tobytes())

def write_normal_tga(rel, height, strength=3.5, target_sz=512):
    h = np.asarray(height, dtype=np.float32)
    if h.shape[0] != target_sz:
        im = Image.fromarray(np.clip(h * 255.0, 0, 255).astype(np.uint8)).resize((target_sz, target_sz), Image.BILINEAR)
        h = np.asarray(im, dtype=np.float32) / 255.0
    gx = np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
    gy = np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
    nz = np.ones_like(h, dtype=np.float32) / strength
    n = np.stack([-gx, gy, nz], axis=-1)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    rgb = np.clip((n * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    write_tga(rel, rgb, keep_alpha=False)

def tileable_fbm(size, octaves=5, seed=1, base_freq=4):
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp, norm = 1.0, 0.0
    for o in range(octaves):
        freq = base_freq * (2 ** o)
        if freq >= size:
            break
        grid = rng.random((freq, freq), dtype=np.float32)
        pad = np.pad(grid, 1, mode='wrap')
        step = size / float(freq)
        up = int(round((freq + 2) * step))
        im = Image.fromarray((pad * 255.0).astype(np.uint8)).resize((up, up), Image.BICUBIC)
        arr = np.asarray(im, dtype=np.float32) / 255.0
        off = int(round(step))
        layer = arr[off:off+size, off:off+size]
        if layer.shape != (size, size):
            layer = np.asarray(
                Image.fromarray((layer * 255.0).astype(np.uint8)).resize((size, size), Image.BILINEAR),
                dtype=np.float32
            ) / 255.0
        acc += layer * amp
        norm += amp
        amp *= 0.5
    return np.clip(acc / max(norm, 1e-6), 0.0, 1.0)

def gen_textures():
    print("Generating HD 1024x1024 textures & 512x512 normal maps...")
    SZ = 1024
    MS = 512
    rng = np.random.default_rng(77)

    yy = np.linspace(0.0, 1.0, SZ, dtype=np.float32)[:, None]
    xx = np.linspace(0.0, 1.0, SZ, dtype=np.float32)[None, :]
    xx_i = np.arange(SZ, dtype=np.float32)[None, :]
    yy_i = np.arange(SZ, dtype=np.float32)[:, None]

    # 1. Autumn grass & dead leaves (1024x1024)
    n1, n2, n3 = tileable_fbm(SZ,5,11,4), tileable_fbm(SZ,5,12,14), tileable_fbm(SZ,4,13,40)
    micro = rng.random((SZ, SZ), dtype=np.float32)
    brown = np.array([0.28, 0.19, 0.11], np.float32)
    olive = np.array([0.20, 0.23, 0.11], np.float32)
    img = brown * (1.0 - n1[...,None]) + olive * n1[...,None]
    leaf = np.clip((n2 - 0.60) * 4.2, 0.0, 1.0)
    img = img * (1.0 - leaf[...,None]*0.65) + np.array([0.44, 0.24, 0.10], np.float32) * (leaf[...,None]*0.65)
    img *= (0.68 + 0.45 * n3[...,None] + 0.16 * micro[...,None])
    write_tga("gamedata/textures/terrain/terrain_autumn_grass.tga", np.clip(img*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/terrain/terrain_autumn_grass_nrm.tga", n2*0.45+n3*0.4+micro*0.15, 3.6, 512)

    # 2. Muddy dirt road with ruts & fine gravel (1024x1024)
    n1, n2, n3 = tileable_fbm(SZ,5,21,4), tileable_fbm(SZ,5,22,18), rng.random((SZ,SZ), dtype=np.float32)
    img = np.stack([0.39+n1*0.17, 0.28+n1*0.12, 0.20+n1*0.09], axis=-1)
    gravel = (n3 > 0.96).astype(np.float32) * 0.24 - (n3 < 0.05).astype(np.float32) * 0.16
    rut = np.sin(yy * 2.0 * np.pi * 2.0) * 0.06
    img += gravel[...,None] - rut[...,None]
    img *= (0.76 + 0.40 * n2[...,None])
    write_tga("gamedata/textures/terrain/terrain_dirt_road.tga", np.clip(img*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/terrain/terrain_dirt_road_nrm.tga", n2*0.6 + gravel*0.8 - rut*2.0, 4.0, 512)

    # 3. Old weathered brick (1024x1024)
    n1, n2 = tileable_fbm(SZ,5,31,4), tileable_fbm(SZ,5,32,16)
    br = np.zeros((SZ, SZ, 3), dtype=np.float32)
    bh = np.full((SZ, SZ), 0.10, dtype=np.float32) + n2*0.14
    br[:] = np.array([0.35, 0.32, 0.28], np.float32) * (0.75 + 0.45*n2[...,None])
    rows, cols = 20, 10
    rh, cw = SZ//rows, SZ//cols
    rb = np.random.default_rng(33)
    for r in range(rows):
        y0, y1 = r*rh+4, (r+1)*rh-4
        xo = (cw//2) if (r%2) else 0
        for c in range(cols+1):
            x0, x1 = c*cw-xo+4, (c+1)*cw-xo-4
            s = float(rb.uniform(0.62, 1.25))
            t = float(rb.uniform(-0.06, 0.07))
            col = np.array([0.46+t, 0.25+t*0.45, 0.18], np.float32) * s
            for dx in (0, SZ, -SZ):
                a, b = max(0, x0+dx), min(SZ, x1+dx)
                if a < b:
                    pn = n1[y0:y1, a:b]
                    br[y0:y1, a:b] = col * (0.72 + 0.48*pn[...,None])
                    bh[y0:y1, a:b] = 0.72 + 0.26*pn
    moss = np.clip((n1 - 0.62)*3.2, 0.0, 1.0)
    br = br*(1.0-moss[...,None]*0.42) + np.array([0.16,0.19,0.11], np.float32)*moss[...,None]*0.42
    write_tga("gamedata/textures/wall/wall_brick_old.tga", np.clip(br*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wall/wall_brick_old_nrm.tga", bh, 5.2, 512)

    # 4. Peeling pink plaster (House S2 - 1024x1024)
    n1, n2, n3 = tileable_fbm(SZ,5,41,4), tileable_fbm(SZ,5,42,10), tileable_fbm(SZ,4,43,6)
    plaster = np.stack([0.67+n1*0.16, 0.37+n1*0.11, 0.31+n1*0.09], axis=-1)
    under = np.stack([0.42+n2*0.12, 0.37+n2*0.10, 0.32+n2*0.09], axis=-1)
    pmask = np.clip((n1*0.72+n2*0.28-0.37)*11.0, 0.0, 1.0)
    img = plaster*pmask[...,None] + under*(1.0-pmask[...,None])
    damp = np.clip((1.0-yy)*0.55 + (yy**2)*0.88, 0.0, 1.0) * (0.35+0.65*n3)
    img *= (1.0 - 0.40*damp[...,None]) * (0.90 + 0.14*micro[...,None])
    write_tga("gamedata/textures/wall/wall_plaster_pink.tga", np.clip(img*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wall/wall_plaster_pink_nrm.tga", pmask*0.65 + n2*0.35, 4.4, 512)

    # 5. Peeling cream plaster (House N2 side - 1024x1024)
    plaster_c = np.stack([0.69+n1*0.14, 0.60+n1*0.13, 0.49+n1*0.11], axis=-1)
    under_c = np.stack([0.42+n2*0.12, 0.36+n2*0.10, 0.30+n2*0.08], axis=-1)
    cmask = np.clip((n2*0.6+n1*0.4-0.39)*10.0, 0.0, 1.0)
    img_c = plaster_c*cmask[...,None] + under_c*(1.0-cmask[...,None])
    img_c *= (1.0 - 0.40*damp[...,None]) * (0.90 + 0.14*micro[...,None])
    write_tga("gamedata/textures/wall/wall_plaster_cream.tga", np.clip(img_c*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wall/wall_plaster_cream_nrm.tga", cmask*0.65 + n2*0.35, 4.4, 512)

    # 6. Greenish-blue painted wood siding (House N3 - 1024x1024)
    n1, n2 = tileable_fbm(SZ,5,51,6), tileable_fbm(SZ,4,52,20)
    plank = np.mod(yy_i, 64.0)
    seam = (plank < 4.0).astype(np.float32)
    grad = 0.84 + 0.16 * (plank / 64.0)
    img = np.stack([0.23+n1*0.10, 0.39+n1*0.12, 0.35+n1*0.11], axis=-1) * grad[...,None]
    img *= (1.0 - 0.68*seam[...,None]) * (0.78 + 0.38*n2[...,None])
    write_tga("gamedata/textures/wall/wall_wood_green.tga", np.clip(img*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wall/wall_wood_green_nrm.tga", (1.0-seam)*grad*0.65+n2*0.25, 4.0, 512)

    # 7. Concrete foundation & bunker walls (1024x1024)
    n1, n2 = tileable_fbm(SZ,5,61,4), tileable_fbm(SZ,5,62,18)
    img = np.stack([0.46+n1*0.14, 0.45+n1*0.13, 0.42+n1*0.12], axis=-1) * (0.74 + 0.42*n2[...,None])
    moss = np.clip((n1-0.64)*3.2, 0.0, 1.0) * np.clip(yy*1.4, 0.0, 1.0)
    img = img*(1.0-moss[...,None]*0.48) + np.array([0.17,0.20,0.11], np.float32)*moss[...,None]*0.48
    write_tga("gamedata/textures/crete/concrete_base.tga", np.clip(img*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/crete/concrete_base_nrm.tga", n1*0.4+n2*0.6, 3.8, 512)

    # 8. Corrugated asbestos slate roof (shifer - 1024x1024)
    n1, n2 = tileable_fbm(SZ,5,71,4), tileable_fbm(SZ,4,72,14)
    wave_s = 0.5 + 0.5*np.sin(xx * 2.0 * np.pi * 24.0)
    sh = np.stack([0.36+wave_s*0.19, 0.37+wave_s*0.19, 0.40+wave_s*0.20], axis=-1)
    sh_h = wave_s * 0.78 + n2 * 0.22
    for r in range(4):
        ry = r*(SZ//4)
        sh[ry:ry+8] *= 0.38
        sh[ry+8:ry+18] *= 0.80
        sh_h[ry:ry+8] *= 0.15
    moss = np.clip((n1-0.55)*2.9, 0.0, 1.0)
    sh = sh*(1.0-moss[...,None]*0.52) + np.array([0.22,0.23,0.13], np.float32)*moss[...,None]*0.52
    sh *= (0.76 + 0.40*n2[...,None])
    write_tga("gamedata/textures/roof/roof_slate_shifer.tga", np.clip(sh*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/roof/roof_slate_shifer_nrm.tga", sh_h, 5.5, 512)

    # 9. Grey weathered wooden fence planks (1024x1024)
    n1, n2 = tileable_fbm(SZ,5,81,4), tileable_fbm(SZ,4,82,24)
    p_gap = (np.mod(xx_i, 64.0) < 5.0).astype(np.float32)
    grain = np.sin(xx_i * 0.18 + n1 * 20.0) * 0.5 + 0.5
    wf = np.stack([0.33+grain*0.09, 0.32+grain*0.09, 0.29+grain*0.08], axis=-1)
    wf *= (1.0 - 0.80*p_gap[...,None]) * (0.74 + 0.46*n2[...,None])
    write_tga("gamedata/textures/wood/wood_fence_grey.tga", np.clip(wf*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wood/wood_fence_grey_nrm.tga", (1.0-p_gap)*0.7+grain*0.3, 4.5, 512)

    # 10. Dark rotting timber (1024x1024)
    wt = np.stack([0.27+grain*0.10, 0.21+grain*0.08, 0.16+grain*0.06], axis=-1) * (0.72 + 0.48*n2[...,None])
    write_tga("gamedata/textures/wood/wood_planks_dark.tga", np.clip(wt*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wood/wood_planks_dark_nrm.tga", grain*0.6+n2*0.4, 4.0, 512)

    # 11. Poplar tree bark (512x512)
    bn1, bn2 = tileable_fbm(MS,5,88,6), tileable_fbm(MS,5,89,24)
    bxi = np.arange(MS, dtype=np.float32)[None, :]
    furrow = np.sin(bxi * 0.22 + bn1 * 24.0) * 0.5 + 0.5
    bk = np.stack([0.24+furrow*0.14, 0.22+furrow*0.12, 0.19+furrow*0.10], axis=-1) * (0.68+0.55*bn2[...,None])
    write_tga("gamedata/textures/wood/wood_bark_poplar.tga", np.clip(bk*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/wood/wood_bark_poplar_nrm.tga", furrow*0.7+bn2*0.3, 4.5, 256)

    # 12. Autumn leafy foliage cutout (512x512 RGBA)
    fol = Image.new("RGBA", (MS, MS), (0, 0, 0, 0))
    fd = ImageDraw.Draw(fol)
    rf = np.random.default_rng(101)
    for _ in range(1100):
        cx, cy = int(rf.integers(24, MS-24)), int(rf.integers(24, MS-24))
        if (cx-MS/2)**2 + (cy-MS/2)**2 > (MS*0.45)**2:
            continue
        rx, ry = int(rf.integers(7, 22)), int(rf.integers(5, 16))
        pick = float(rf.random())
        if pick < 0.52:
            c = (int(rf.integers(45,84)), int(rf.integers(62,102)), int(rf.integers(28,48)), 255)
        elif pick < 0.82:
            c = (int(rf.integers(80,122)), int(rf.integers(68,98)), int(rf.integers(26,44)), 255)
        else:
            c = (int(rf.integers(98,136)), int(rf.integers(58,84)), int(rf.integers(24,38)), 255)
        fd.ellipse([cx-rx, cy-ry, cx+rx, cy+ry], fill=c)
    write_tga("gamedata/textures/wood/foliage_autumn.tga", np.asarray(fol), keep_alpha=True)

    # 13. Bus side & rear 5982 XMO (1024x1024)
    n1 = tileable_fbm(SZ,5,91,4)
    fine = rng.random((SZ,SZ), dtype=np.float32)
    band = (((yy > 0.08) & (yy < 0.16)) | (yy > 0.58))[..., None]
    bus = np.where(band, np.array([0.23,0.43,0.60], np.float32), np.array([0.68,0.70,0.71], np.float32))
    rust = np.clip((n1-0.54)*3.2 + (yy>0.65).astype(np.float32)*0.30, 0.0, 1.0) * (0.5+0.5*fine)
    bus = bus*(1.0-rust[...,None]*0.74) + np.array([0.33,0.15,0.08], np.float32)*rust[...,None]*0.74
    bus *= (0.82 + 0.25*n1[...,None])
    bus_u8 = np.clip(bus*255.0,0,255).astype(np.uint8)
    pil_s = Image.fromarray(bus_u8).copy()
    ds = ImageDraw.Draw(pil_s)
    for x0 in range(56, 920, 176):
        ds.rounded_rectangle([x0, 192, x0+144, 464], radius=20, fill=(28,34,38), outline=(22,20,19), width=12)
    ds.rectangle([0, 896, SZ, SZ], fill=(38,34,32))
    write_tga("gamedata/textures/veh/veh_bus_side.tga", np.asarray(pil_s))
    write_normal_tga("gamedata/textures/veh/veh_bus_side_nrm.tga", n1*0.4+rust*0.35, 3.0, 256)

    pil_r = Image.fromarray(bus_u8).copy()
    dr = ImageDraw.Draw(pil_r)
    for x0, x1 in [(72,300),(348,676),(724,952)]:
        dr.rounded_rectangle([x0, 190, x1, 480], radius=32, outline=(34,30,28), width=16)
        dr.rounded_rectangle([x0+16, 206, x1-16, 464], radius=20, outline=(128,125,120), width=6)
    for lx in (136, 824):
        dr.rectangle([lx, 550, lx+68, 756], fill=(34,29,27), outline=(18,16,15), width=6)
        dr.ellipse([lx+12, 568, lx+56, 612], fill=(165,52,25))
        dr.ellipse([lx+12, 630, lx+56, 674], fill=(175,24,20))
        dr.ellipse([lx+12, 692, lx+56, 736], fill=(190,185,168))
    dr.rectangle([408, 628, 616, 784], fill=(178,168,148), outline=(52,42,34), width=8)
    try:
        fnt = ImageFont.load_default(size=56)
    except TypeError:
        fnt = ImageFont.load_default()
    dr.text((442, 640), "5982", fill=(28,24,20), font=fnt)
    dr.text((452, 706), "XMO", fill=(28,24,20), font=fnt)
    dr.rectangle([0, 896, SZ, SZ], fill=(38,34,32))
    write_tga("gamedata/textures/veh/veh_bus_rear.tga", np.asarray(pil_r))

    # 14. Rusty metal & white car paint (512x512)
    rn1, rn2 = tileable_fbm(MS,5,111,4), tileable_fbm(MS,5,112,14)
    rm = np.array([0.34,0.17,0.11], np.float32)*rn1[...,None] + np.array([0.22,0.20,0.18], np.float32)*(1.0-rn1[...,None])
    rm *= (0.72 + 0.45*rn2[...,None])
    write_tga("gamedata/textures/veh/veh_rust_metal.tga", np.clip(rm*255.0,0,255).astype(np.uint8))
    write_normal_tga("gamedata/textures/veh/veh_rust_metal_nrm.tga", rn1*0.5+rn2*0.5, 3.4, 256)

    wc = np.array([0.66,0.66,0.63], np.float32)*(0.82+0.25*rn1[...,None])
    wc_r = np.clip((rn2-0.66)*3.5, 0.0, 1.0)
    wc = wc*(1.0-wc_r[...,None]*0.65) + np.array([0.33,0.17,0.10], np.float32)*wc_r[...,None]*0.65
    write_tga("gamedata/textures/veh/veh_white_car.tga", np.clip(wc*255.0,0,255).astype(np.uint8))

    # 15. Wooden crate & barrel staves (512x512)
    cn2 = tileable_fbm(MS,4,121,16)
    cgr = np.sin(bxi * 0.35 + bn1 * 18.0) * 0.5 + 0.5
    cr = np.stack([0.36+cgr*0.10, 0.29+cgr*0.08, 0.20+cgr*0.06], axis=-1) * (0.75+0.42*cn2[...,None])
    pc = Image.fromarray(np.clip(cr*255.0,0,255).astype(np.uint8)).copy()
    dc = ImageDraw.Draw(pc)
    dc.rectangle([0,0,MS-1,MS-1], outline=(50,38,26), width=36)
    dc.line([0,0,MS,MS], fill=(58,44,30), width=26)
    for y in (128,256,384):
        dc.line([0,y,MS,y], fill=(38,28,18), width=6)
    write_tga("gamedata/textures/prop/prop_crate.tga", np.asarray(pc))
    write_normal_tga("gamedata/textures/prop/prop_crate_nrm.tga", cgr*0.5+cn2*0.3, 3.4, 256)

    pb = Image.fromarray(np.clip(cr*255.0,0,255).astype(np.uint8)).copy()
    db = ImageDraw.Draw(pb)
    for x in range(0, MS, 32):
        db.line([x, 0, x, MS], fill=(34, 26, 18), width=3)
    for hy in (60, 190, 320, 450):
        db.rectangle([0, hy, MS, hy+20], fill=(42, 34, 28))
    write_tga("gamedata/textures/prop/prop_barrel.tga", np.asarray(pb))

    # 16. Bunker heavy green steel door
    sd = np.stack([0.16+rn1*0.06, 0.22+rn1*0.07, 0.19+rn1*0.06], axis=-1) * (0.8+0.35*rn2[...,None])
    psd = Image.fromarray(np.clip(sd*255.0,0,255).astype(np.uint8)).copy()
    dsd = ImageDraw.Draw(psd)
    dsd.rectangle([16,16,MS-16,MS-16], outline=(30,32,28), width=14)
    dsd.ellipse([MS-150, MS//2-38, MS-74, MS//2+38], outline=(110,98,74), width=10)
    dsd.line([MS-150, MS//2, MS-74, MS//2], fill=(110,98,74), width=8)
    dsd.line([MS-112, MS//2-38, MS-112, MS//2+38], fill=(110,98,74), width=8)
    write_tga("gamedata/textures/prop/prop_steel_door.tga", np.asarray(psd))

    # 17. Stalker camo & Sidorovich sweater
    sc1, sc2 = tileable_fbm(MS,4,131,8), tileable_fbm(MS,4,132,16)
    camo = np.stack([0.27+sc1*0.12, 0.28+sc1*0.12, 0.20+sc1*0.08], axis=-1)
    p2 = (sc2 > 0.56).astype(np.float32)
    camo = camo*(1.0-p2[...,None]*0.32) + np.array([0.16,0.17,0.12], np.float32)*p2[...,None]*0.32
    write_tga("gamedata/textures/act/act_stalker.tga", np.clip(camo*255.0,0,255).astype(np.uint8))

    sid = np.stack([0.42+sc1*0.10, 0.30+sc1*0.08, 0.21+sc1*0.06], axis=-1) * (0.82+0.3*sc2[...,None])
    write_tga("gamedata/textures/act/act_sidorovich.tga", np.clip(sid*255.0,0,255).astype(np.uint8))

    flat = np.zeros((32,32,3), dtype=np.uint8)
    flat[...,0], flat[...,1], flat[...,2] = 128, 128, 255
    write_tga("gamedata/textures/flat_nrm.tga", flat)

def gen_shaders():
    print("Generating GLSL 330 core shaders...")
    write_text("gamedata/shaders/r2_shadow.vert", """#version 330 core
layout(location=0) in vec3 aPos;
layout(location=2) in vec2 aUV;
uniform mat4 uLightSpace;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = uLightSpace * vec4(aPos, 1.0);
}
""")
    write_text("gamedata/shaders/r2_shadow.frag", """#version 330 core
in vec2 vUV;
uniform sampler2D uAlbedoTex;
uniform float uAlphaTest;
void main() {
    if (uAlphaTest > 0.5) {
        if (texture(uAlbedoTex, vUV).a < 0.35) discard;
    }
}
""")
    write_text("gamedata/shaders/r2_world.vert", """#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aColor;
layout(location=4) in float aMatFlag;

uniform mat4 uVP;
uniform mat4 uLightSpace;
uniform mat4 uModel;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vColor;
out float vMatFlag;
out vec4 vLightPos;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = normalize(mat3(uModel) * aNormal);
    vUV = aUV;
    vColor = aColor;
    vMatFlag = aMatFlag;
    vLightPos = uLightSpace * wp;
    gl_Position = uVP * wp;
}
""")
    write_text("gamedata/shaders/r2_world.frag", """#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
in float vMatFlag;
in vec4 vLightPos;

uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform sampler2D uAlbedoTex2;
uniform sampler2D uShadowMap;
uniform sampler2D uNormalTex2;

uniform vec3 uCamPos;
uniform vec3 uCamDir;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uSkyColor;
uniform vec3 uGroundColor;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform int uEnableShadows;
uniform int uFlashlightOn;
uniform float uTime;
uniform float uCampfireFlicker;
uniform vec3 uAnomalyPos0;
uniform vec3 uAnomalyPos1;
uniform float uUseNormalMap;

out vec4 FragColor;

vec3 perturbNormal(vec3 N, vec3 pos, vec2 uv, vec3 mapN) {
    vec3 dp1 = dFdx(pos);
    vec3 dp2 = dFdy(pos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float mx = max(dot(T, T), dot(B, B));
    if (mx < 1e-8) return N;
    float invmax = inversesqrt(mx);
    mat3 TBN = mat3(T * invmax, B * invmax, N);
    return normalize(TBN * (mapN * 2.0 - 1.0));
}

float calcShadow(vec4 lp, float ndotl) {
    if (uEnableShadows == 0) return 1.0;
    vec3 proj = lp.xyz / max(abs(lp.w), 1e-5);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0)
        return 1.0;
    float bias = max(0.0024 * (1.0 - ndotl), 0.00075);
    float shadow = 0.0;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(uShadowMap, proj.xy + vec2(x, y) * texel).r;
            shadow += (proj.z - bias <= d) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    vec4 tex1 = texture(uAlbedoTex, vUV);
    if (vMatFlag > 0.5 && vMatFlag < 1.5 && tex1.a < 0.35) discard;
    if (vMatFlag > 1.5 && vMatFlag < 2.5) {
        FragColor = vec4(vColor * tex1.rgb * 2.4, tex1.a);
        return;
    }

    vec3 albedo;
    vec3 nSample = texture(uNormalTex, vUV).rgb;
    if (vMatFlag > 2.5 && vMatFlag < 3.5) {
        vec4 texRoad = texture(uAlbedoTex2, vUV);
        float rMask = clamp(vColor.r, 0.0, 1.0);
        albedo = mix(tex1.rgb, texRoad.rgb, rMask);
        albedo *= mix(1.0, 0.72, clamp(vColor.g, 0.0, 1.0));
        vec3 nRoad = texture(uNormalTex2, vUV).rgb;
        nSample = mix(nSample, nRoad, rMask);
    } else {
        albedo = tex1.rgb * vColor;
    }

    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    if (uUseNormalMap > 0.5) {
        N = perturbNormal(N, vWorldPos, vUV, nSample);
    }
    vec3 V = normalize(uCamPos - vWorldPos + vec3(0.0, 1e-5, 0.0));
    vec3 L = normalize(uSunDir);

    float ndotl = max(dot(N, L), 0.0);
    float shadow = calcShadow(vLightPos, ndotl);
    float bunkerMask = 1.0;
    if (vWorldPos.x < -44.8 && vWorldPos.y < -0.35 && vWorldPos.z < -7.0 && vWorldPos.z > -16.0)
        bunkerMask = 0.06;

    vec3 hemi = mix(uGroundColor, uSkyColor, N.y * 0.5 + 0.5) * mix(0.28, 1.0, bunkerMask);
    vec3 col = albedo * hemi;

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0001), 28.0) * 0.16;
    col += (albedo * ndotl * uSunColor + spec * uSunColor) * shadow * bunkerMask;

    float rim = pow(max(1.0 - max(dot(N, V), 0.0), 0.0001), 3.0) * max(dot(-L, V), 0.0) * 0.25 * bunkerMask;
    col += uSunColor * rim * albedo;

    vec3 firePos = vec3(-5.2, 0.85, -7.6);
    vec3 fVec = firePos - vWorldPos;
    float fDist = length(fVec);
    float fAtt = 1.0 / (1.0 + 0.18 * fDist + 0.11 * fDist * fDist);
    float fDot = max(dot(N, fVec / max(fDist, 0.001)), 0.15);
    col += albedo * vec3(3.1, 1.35, 0.36) * fAtt * fDot * uCampfireFlicker;

    vec3 lampPos = vec3(-49.2, -0.45, -11.5);
    vec3 lVec = lampPos - vWorldPos;
    float lDist = length(lVec);
    float lAtt = 1.0 / (1.0 + 0.22 * lDist + 0.14 * lDist * lDist);
    float lDot = max(dot(N, lVec / max(lDist, 0.001)), 0.22);
    col += albedo * vec3(2.8, 2.05, 1.15) * lAtt * lDot;

    for (int i = 0; i < 2; ++i) {
        vec3 ap = (i == 0) ? uAnomalyPos0 : uAnomalyPos1;
        vec3 av = ap - vWorldPos;
        float ad = length(av);
        float aa = 1.0 / (1.0 + 0.32 * ad + 0.20 * ad * ad);
        float pulse = 0.65 + 0.35 * sin(uTime * 5.0 + float(i) * 2.1);
        col += albedo * vec3(0.45, 1.45, 2.4) * aa * pulse;
    }

    if (uFlashlightOn == 1) {
        vec3 fv = uCamPos - vWorldPos;
        float fd = length(fv);
        vec3 fl = fv / max(fd, 0.001);
        float spot = dot(-fl, normalize(uCamDir));
        float cone = smoothstep(0.86, 0.96, spot);
        float att = 1.0 / (1.0 + 0.05 * fd + 0.012 * fd * fd);
        col += albedo * vec3(2.5, 2.35, 2.05) * cone * att * max(dot(N, fl), 0.12);
    }

    if (uFogDensity > 0.0001) {
        float dist = length(vWorldPos - uCamPos);
        float fog = 1.0 - exp(-pow(max(dist * uFogDensity, 0.0001), 1.35));
        col = mix(col, uFogColor, clamp(fog, 0.0, 0.92));
    }

    FragColor = vec4(col, tex1.a);
}
""")
    write_text("gamedata/shaders/r2_sky.vert", """#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uViewRotProj;
out vec3 vDir;
void main() {
    vDir = aPos;
    vec4 p = uViewRotProj * vec4(aPos, 1.0);
    gl_Position = p.xyww;
}
""")
    write_text("gamedata/shaders/r2_sky.frag", """#version 330 core
in vec3 vDir;
uniform vec3 uSunDir;
uniform float uTime;
out vec4 FragColor;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1,311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f*f*(3.0-2.0*f);
    return mix(mix(hash(i), hash(i+vec2(1,0)), f.x),
               mix(hash(i+vec2(0,1)), hash(i+vec2(1,1)), f.x), f.y);
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i=0;i<5;i++) { v += a*noise(p); p *= 2.04; a *= 0.5; }
    return v;
}
void main() {
    vec3 d = normalize(vDir);
    float h = clamp(d.y, 0.0, 1.0);
    vec3 zenith = vec3(0.11, 0.12, 0.19);
    vec3 mid = vec3(0.32, 0.28, 0.32);
    vec3 horizon = vec3(0.70, 0.44, 0.32);
    vec3 col = mix(horizon, mid, smoothstep(0.0, 0.28, h));
    col = mix(col, zenith, smoothstep(0.22, 0.9, h));

    float sunAmt = max(dot(d, normalize(uSunDir)), 0.0001);
    col += vec3(1.5, 0.85, 0.45) * pow(sunAmt, 14.0) * 0.9;
    col += vec3(2.8, 1.9, 1.1) * pow(sunAmt, 220.0);

    if (d.y > 0.01) {
        vec2 uv = d.xz / (d.y + 0.18) * 1.4 + vec2(uTime * 0.008, uTime * 0.003);
        float c = fbm(uv);
        float c2 = fbm(uv * 2.2 - vec2(uTime*0.005, 0.0));
        float cloud = smoothstep(0.34, 0.78, c*0.7 + c2*0.3);
        vec3 cloudDark = vec3(0.13, 0.12, 0.15);
        vec3 cloudLit = vec3(0.92, 0.64, 0.45);
        vec3 cCol = mix(cloudDark, cloudLit, smoothstep(0.2, 0.8, sunAmt*0.9 + (1.0-c)*0.35));
        col = mix(col, cCol, cloud * smoothstep(0.01, 0.18, d.y) * 0.88);
    }
    FragColor = vec4(col, 1.0);
}
""")
    write_text("gamedata/shaders/r2_post.vert", """#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
""")
    write_text("gamedata/shaders/r2_post.frag", """#version 330 core
in vec2 vUV;
uniform sampler2D uSceneTex;
uniform float uTime;
uniform float uDamage;
uniform float uRadiation;
uniform int uEnablePost;
out vec4 FragColor;

vec3 aces(vec3 x) {
    return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0);
}
void main() {
    vec3 col = texture(uSceneTex, vUV).rgb;
    if (uEnablePost == 1) {
        vec2 ts = 2.0 / vec2(textureSize(uSceneTex, 0));
        vec3 b = vec3(0.0);
        b += max(texture(uSceneTex, vUV+vec2(ts.x,0)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV-vec2(ts.x,0)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV+vec2(0,ts.y)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV-vec2(0,ts.y)).rgb - 1.0, 0.0);
        col += b * 0.14;
    }
    col = aces(col * 1.15);
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));

    if (uEnablePost == 1) {
        vec2 cc = vUV - 0.5;
        float vig = 1.0 - dot(cc, cc) * 0.68;
        col *= vig;
        float g = fract(sin(dot(vUV * vec2(1280,720) + uTime * 37.0, vec2(12.9898,78.233))) * 43758.5453);
        col += (g - 0.5) * (0.022 + uRadiation * 0.14);
    }
    col = mix(col, vec3(0.65, 0.06, 0.04), clamp(uDamage * 0.55, 0.0, 0.65));
    FragColor = vec4(col, 1.0);
}
""")
    write_text("gamedata/shaders/r2_ui.vert", """#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aCol;
uniform vec2 uScreenSize;
out vec2 vUV;
out vec4 vCol;
void main() {
    vec2 ndc = (aPos / uScreenSize) * 2.0 - 1.0;
    ndc.y = -ndc.y;
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vCol = aCol;
}
""")
    write_text("gamedata/shaders/r2_ui.frag", """#version 330 core
in vec2 vUV;
in vec4 vCol;
uniform sampler2D uTex;
uniform int uMode;
out vec4 FragColor;
void main() {
    if (uMode == 0) FragColor = vCol;
    else if (uMode == 1) FragColor = vec4(vCol.rgb, vCol.a * texture(uTex, vUV).r);
    else FragColor = texture(uTex, vUV) * vCol;
}
""")

def save_wav(rel, samples, sr=22050):
    p = os.path.join(OUT, rel)
    makedirs(os.path.dirname(p))
    s = np.clip(samples, -1.0, 1.0)
    pcm = (s * 32767.0).astype(np.int16)
    with wave.open(p, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())

def synth_guitar_loop(sr=22050):
    """Synthesize melancholic Russian campfire acoustic guitar melody (Am - F - C - E)."""
    dur = 12.8
    out = np.zeros(int(sr * dur), dtype=np.float32)
    rng = np.random.default_rng(2007)
    def note(start_s, freq, length=1.6, amp=0.22):
        idx = int(start_s * sr)
        n = min(int(length * sr), len(out) - idx)
        if n <= 0: return
        t = np.arange(n, dtype=np.float32) / sr
        env = np.exp(-t * 2.7) * (1.0 - np.exp(-t * 240.0))
        body = (
            np.sin(2*np.pi*freq*t) * 1.0 +
            np.sin(2*np.pi*freq*2.0*t) * 0.42 * np.exp(-t*1.2) +
            np.sin(2*np.pi*freq*3.0*t) * 0.20 * np.exp(-t*2.4) +
            np.sin(2*np.pi*freq*4.0*t) * 0.08 * np.exp(-t*3.6)
        )
        pluck = rng.normal(0, 0.25, n).astype(np.float32) * np.exp(-t * 95.0)
        out[idx:idx+n] += (body * env + pluck) * amp

    # Am, F, C, Em arpeggios
    chords = [
        (0.0,  [110.0, 164.8, 220.0, 261.6, 329.6, 261.6, 220.0, 164.8]),
        (3.2,  [87.3,  174.6, 220.0, 261.6, 349.2, 261.6, 220.0, 174.6]),
        (6.4,  [130.8, 164.8, 196.0, 261.6, 329.6, 261.6, 196.0, 164.8]),
        (9.6,  [82.4,  123.5, 164.8, 246.9, 329.6, 246.9, 196.0, 164.8]),
    ]
    for base_t, freqs in chords:
        for i, fr in enumerate(freqs):
            note(base_t + i * 0.4, fr, 2.2 if i == 0 else 1.45, 0.24 if i == 0 else 0.16)
    return np.clip(out * 0.85, -1.0, 1.0)

def gen_sounds():
    print("Synthesizing Zone ambient, campfire guitar & SFX WAV files...")
    sr = 22050
    rng = np.random.default_rng(7)
    t = np.linspace(0.0, 8.0, sr*8, endpoint=False)
    w = rng.normal(0.0, 0.35, t.shape)
    wind = np.convolve(w, np.ones(45)/45.0, mode='same') * (0.65 + 0.35*np.sin(2.0*np.pi*t/8.0))
    drone = 0.08*np.sin(2.0*np.pi*52.0*t) + 0.05*np.sin(2.0*np.pi*78.0*t + 0.4)
    save_wav("gamedata/sounds/ambient/zone_ambient.wav", wind*0.9 + drone)

    save_wav("gamedata/sounds/ambient/guitar_campfire.wav", synth_guitar_loop(sr))

    tb = np.linspace(0.0, 3.0, sr*3, endpoint=False)
    hum = 0.22*np.sin(2.0*np.pi*50.0*tb) + 0.12*np.sin(2.0*np.pi*100.0*tb) + 0.05*rng.normal(0.0, 0.4, tb.shape)
    save_wav("gamedata/sounds/ambient/bunker_hum.wav", hum*0.65)

    cf = np.convolve(rng.normal(0.0, 0.2, tb.shape), np.ones(20)/20.0, mode='same')
    pops = (rng.random(tb.shape) > 0.9985).astype(np.float32) * rng.uniform(0.4, 1.0, tb.shape)
    pops = np.convolve(pops, np.exp(-np.arange(120)/18.0), mode='same')
    save_wav("gamedata/sounds/ambient/campfire_loop.wav", cf*0.5 + pops*0.8)

    ts = np.linspace(0.0, 0.18, int(sr*0.18), endpoint=False)
    for i, f0 in enumerate([95.0, 118.0]):
        env = np.exp(-ts*22.0)
        nz = np.convolve(rng.normal(0.0, 0.7, ts.shape), np.ones(8)/8.0, mode='same')
        save_wav(f"gamedata/sounds/actor/step_dirt_{i+1}.wav", (nz*0.75 + 0.4*np.sin(2.0*np.pi*f0*ts))*env)

    tg = np.linspace(0.0, 0.34, int(sr*0.34), endpoint=False)
    nz = rng.normal(0.0, 1.0, tg.shape)
    save_wav("gamedata/sounds/weapons/gun_pm.wav", nz*np.exp(-tg*34.0)*0.82 + np.sin(2.0*np.pi*165.0*tg)*np.exp(-tg*26.0)*0.52)
    save_wav("gamedata/sounds/weapons/gun_ak.wav", nz*np.exp(-tg*22.0)*0.96 + np.sin(2.0*np.pi*112.0*tg)*np.exp(-tg*19.0)*0.62)

    tt = np.linspace(0.0, 0.04, int(sr*0.04), endpoint=False)
    save_wav("gamedata/sounds/detectors/geiger_tick.wav", rng.normal(0.0, 1.0, tt.shape)*np.exp(-tt*220.0))
    tp = np.linspace(0.0, 0.12, int(sr*0.12), endpoint=False)
    save_wav("gamedata/sounds/interface/pda_beep.wav", np.sin(2.0*np.pi*1420.0*tp)*np.exp(-tp*18.0)*0.5)
    save_wav("gamedata/sounds/interface/ui_click.wav", np.sin(2.0*np.pi*820.0*tt)*np.exp(-tt*90.0)*0.45)
    tz = np.linspace(0.0, 0.45, int(sr*0.45), endpoint=False)
    zap = np.sin(2.0*np.pi*(900.0*np.exp(-tz*6.0))*tz)*np.exp(-tz*7.0)*0.6 + rng.normal(0.0,0.6,tz.shape)*np.exp(-tz*10.0)*0.5
    save_wav("gamedata/sounds/detectors/electro_zap.wav", zap)

def gen_stalker_files():
    files = {
        "gamedata/config/system.ltx": "[engine]\nversion = 1.0006\nsse42 = true\nsingle_exe = true\n",
        "gamedata/levels/l01_escape/level.ltx": "[level]\nname = l01_escape\nregion = Cordon Rookie Village\n",
        "gamedata/scripts/trader_sidorovich.script": "TRADER_NAME = 'Сидорович'\nBUNKER_COORDS = {-49.0, -2.8, -11.5}\n",
    }
    for k, v in files.items():
        write_text(k, v)

def gen_app_icon():
    makedirs(RES_DIR)
    ico = Image.new("RGBA", (64, 64), (18, 17, 15, 255))
    d = ImageDraw.Draw(ico)
    d.ellipse([2, 2, 61, 61], fill=(224, 178, 42, 255), outline=(45, 38, 22, 255), width=3)
    for start in (30, 150, 270):
        d.pieslice([10, 10, 53, 53], start=start, end=start + 60, fill=(24, 22, 18, 255))
    d.ellipse([24, 24, 39, 39], fill=(224, 178, 42, 255))
    d.ellipse([27, 27, 36, 36], fill=(24, 22, 18, 255))
    ico.save(os.path.join(RES_DIR, "app.ico"), format="ICO", sizes=[(64, 64), (32, 32), (16, 16)])

def pack_embedded_resources():
    makedirs(RES_DIR)
    pak_path = os.path.join(RES_DIR, "embedded_pak.bin")
    entries = []
    for root, _, files in os.walk(OUT):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, OUT).replace("\\", "/")
            with open(full, "rb") as f:
                data = f.read()
            entries.append((rel.encode("utf-8"), data))

    with open(pak_path, "wb") as pf:
        pf.write(struct.pack("<II", 0x504B4147, len(entries)))
        for rel_b, data in entries:
            pf.write(struct.pack("<H", len(rel_b)))
            pf.write(rel_b)
            pf.write(struct.pack("<I", len(data)))
            pf.write(data)

    rc_path = os.path.join(RES_DIR, "resources.rc")
    with open(rc_path, "w", encoding="ascii", newline="\n") as rf:
        rf.write('1 ICON "app.ico"\n')
        rf.write('101 RCDATA "embedded_pak.bin"\n')

    mb = os.path.getsize(pak_path) / (1024.0 * 1024.0)
    print(f"Packed {len(entries)} HD files into '{pak_path}' ({mb:.2f} MB) for single EXE!")

if __name__ == "__main__":
    gen_textures()
    gen_shaders()
    gen_sounds()
    gen_stalker_files()
    gen_app_icon()
    pack_embedded_resources()