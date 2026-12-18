import os, sys, math, wave, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else "dist"

def makedirs(p):
    os.makedirs(p, exist_ok=True)

def write_text(rel, content):
    p = os.path.join(OUT, rel)
    makedirs(os.path.dirname(p))
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)

def write_tga_rgba(rel, arr):
    p = os.path.join(OUT, rel)
    makedirs(os.path.dirname(p))
    if arr.shape[2] == 3:
        alpha = np.full((arr.shape[0], arr.shape[1], 1), 255, dtype=np.uint8)
        arr = np.concatenate([arr, alpha], axis=-1)
    h, w, _ = arr.shape
    bgra = arr[:, :, [2, 1, 0, 3]].astype(np.uint8)
    hdr = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    with open(p, "wb") as f:
        f.write(hdr)
        f.write(bgra.tobytes())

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
        im = Image.fromarray((pad * 255).astype(np.uint8), mode='L').resize((up, up), Image.BICUBIC)
        arr = np.asarray(im, dtype=np.float32) / 255.0
        off = int(round(step))
        layer = arr[off:off+size, off:off+size]
        if layer.shape != (size, size):
            layer = np.asarray(Image.fromarray((layer * 255).astype(np.uint8)).resize((size, size), Image.BILINEAR), dtype=np.float32) / 255.0
        acc += layer * amp
        norm += amp
        amp *= 0.5
    return np.clip(acc / max(norm, 1e-6), 0.0, 1.0)

def height_to_normal(height, strength=3.0):
    gx = np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)
    gy = np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)
    nz = np.ones_like(height) / strength
    n = np.stack([-gx, gy, nz], axis=-1)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return np.clip((n * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)

def gen_textures(sz=512):
    print("Generating 512x512 textures & normal maps...")
    rng = np.random.default_rng(77)

    # 1. Autumn grass & dead leaves
    n1, n2, n3 = tileable_fbm(sz,5,11,4), tileable_fbm(sz,5,12,12), tileable_fbm(sz,4,13,32)
    brown = np.array([0.27, 0.19, 0.11], np.float32)
    olive = np.array([0.20, 0.23, 0.11], np.float32)
    img = brown * (1 - n1[...,None]) + olive * n1[...,None]
    leaf = np.clip((n2 - 0.62) * 4.0, 0, 1)
    img = img * (1 - leaf[...,None]*0.65) + np.array([0.41, 0.23, 0.10], np.float32) * (leaf[...,None]*0.65)
    img *= (0.72 + 0.52 * n3[...,None])
    write_tga_rgba("gamedata/textures/terrain/terrain_autumn_grass.tga", np.clip(img*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/terrain/terrain_autumn_grass_nrm.tga", height_to_normal(n2*0.5+n3*0.5, 3.0))

    # 2. Muddy dirt road with tiny pebbles
    n1, n2, n3 = tileable_fbm(sz,5,21,4), tileable_fbm(sz,5,22,16), rng.random((sz,sz), dtype=np.float32)
    img = np.stack([0.38+n1*0.16, 0.27+n1*0.12, 0.20+n1*0.09], axis=-1)
    gravel = (n3 > 0.965).astype(np.float32) * 0.22 - (n3 < 0.04).astype(np.float32) * 0.16
    img += gravel[...,None]
    img *= (0.76 + 0.42 * n2[...,None])
    write_tga_rgba("gamedata/textures/terrain/terrain_dirt_road.tga", np.clip(img*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/terrain/terrain_dirt_road_nrm.tga", height_to_normal(n2*0.6 + gravel*0.8, 3.2))

    # 3. Old weathered brick (House N2 & Cellar)
    n1, n2 = tileable_fbm(sz,5,31,4), tileable_fbm(sz,4,32,12)
    br = np.zeros((sz, sz, 3), dtype=np.float32)
    bh = np.full((sz, sz), 0.12, dtype=np.float32) + n2*0.12
    br[:] = np.array([0.34, 0.31, 0.28], np.float32) * (0.78 + 0.42*n2[...,None])
    rows, cols = 16, 8
    rh, cw = sz//rows, sz//cols
    rb = np.random.default_rng(33)
    for r in range(rows):
        y0, y1 = r*rh+3, (r+1)*rh-3
        xo = (cw//2) if (r%2) else 0
        for c in range(cols+1):
            x0, x1 = c*cw-xo+3, (c+1)*cw-xo-3
            s = rb.uniform(0.65, 1.22)
            t = rb.uniform(-0.05, 0.06)
            col = np.array([0.46+t, 0.26+t*0.5, 0.19], np.float32) * s
            for dx in (0, sz, -sz):
                a, b = max(0, x0+dx), min(sz, x1+dx)
                if a < b:
                    pn = n1[y0:y1, a:b]
                    br[y0:y1, a:b] = col * (0.76 + 0.45*pn[...,None])
                    bh[y0:y1, a:b] = 0.72 + 0.25*pn
    moss = np.clip((n1 - 0.62)*3.0, 0, 1)
    br = br*(1-moss[...,None]*0.42) + np.array([0.16,0.18,0.11])*moss[...,None]*0.42
    write_tga_rgba("gamedata/textures/wall/wall_brick_old.tga", np.clip(br*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wall/wall_brick_old_nrm.tga", height_to_normal(bh, 4.5))

    # 4. Peeling pink plaster (House S2 - input_file_2.jpeg)
    n1, n2, n3 = tileable_fbm(sz,5,41,4), tileable_fbm(sz,5,42,10), tileable_fbm(sz,4,43,6)
    yy = np.linspace(0, 1, sz)[:, None]
    plaster = np.stack([0.66+n1*0.16, 0.37+n1*0.11, 0.31+n1*0.09], axis=-1)
    under = np.stack([0.43+n2*0.12, 0.38+n2*0.10, 0.33+n2*0.09], axis=-1)
    pmask = np.clip((n1*0.72+n2*0.28-0.37)*10.0, 0, 1)
    img = plaster*pmask[...,None] + under*(1-pmask[...,None])
    damp = np.clip((1-yy)*0.55 + (yy**2)*0.85, 0, 1) * (0.35+0.65*n3)
    img *= (1.0 - 0.38*damp[...,None])
    write_tga_rgba("gamedata/textures/wall/wall_plaster_pink.tga", np.clip(img*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wall/wall_plaster_pink_nrm.tga", height_to_normal(pmask*0.6 + n2*0.35, 3.8))

    # 5. Peeling cream plaster (House N2 side - input_file_4.jpeg)
    plaster_c = np.stack([0.68+n1*0.14, 0.59+n1*0.13, 0.48+n1*0.11], axis=-1)
    under_c = np.stack([0.42+n2*0.12, 0.37+n2*0.10, 0.31+n2*0.08], axis=-1)
    cmask = np.clip((n2*0.6+n1*0.4-0.39)*9.0, 0, 1)
    img_c = plaster_c*cmask[...,None] + under_c*(1-cmask[...,None])
    img_c *= (1.0 - 0.38*damp[...,None])
    write_tga_rgba("gamedata/textures/wall/wall_plaster_cream.tga", np.clip(img_c*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wall/wall_plaster_cream_nrm.tga", height_to_normal(cmask*0.65 + n2*0.35, 3.8))

    # 6. Greenish-blue painted wood siding (House N3 - input_file_5.jpeg)
    n1, n2 = tileable_fbm(sz,5,51,6), tileable_fbm(sz,4,52,20)
    yy_i = np.arange(sz)[:, None]
    plank = (yy_i % 32)
    seam = (plank < 2).astype(np.float32)
    grad = 0.85 + 0.15 * (plank / 32.0)
    img = np.stack([0.24+n1*0.10, 0.38+n1*0.12, 0.35+n1*0.11], axis=-1) * grad[...,None]
    img *= (1.0 - 0.65*seam[...,None]) * (0.8 + 0.35*n2[...,None])
    write_tga_rgba("gamedata/textures/wall/wall_wood_green.tga", np.clip(img*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wall/wall_wood_green_nrm.tga", height_to_normal((1-seam)*grad*0.6+n2*0.2, 3.5))

    # 7. Concrete foundation & bunker walls
    n1, n2 = tileable_fbm(sz,5,61,4), tileable_fbm(sz,5,62,16)
    img = np.stack([0.46+n1*0.14, 0.45+n1*0.13, 0.42+n1*0.12], axis=-1) * (0.76 + 0.42*n2[...,None])
    moss = np.clip((n1-0.65)*3.0, 0, 1) * np.clip(yy*1.4, 0, 1)
    img = img*(1-moss[...,None]*0.45) + np.array([0.18,0.20,0.12])*moss[...,None]*0.45
    write_tga_rgba("gamedata/textures/crete/concrete_base.tga", np.clip(img*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/crete/concrete_base_nrm.tga", height_to_normal(n1*0.4+n2*0.6, 3.2))

    # 8. Corrugated asbestos slate roof (shifer)
    n1, n2 = tileable_fbm(sz,5,71,4), tileable_fbm(sz,4,72,12)
    xx = np.linspace(0, 1, sz)[None, :]
    wave = 0.5 + 0.5*np.sin(xx * 2*np.pi * 20)
    sh = np.stack([0.36+wave*0.18, 0.37+wave*0.18, 0.40+wave*0.19], axis=-1)
    sh_h = wave * 0.75 + n2 * 0.25
    for r in range(4):
        ry = r*(sz//4)
        sh[ry:ry+5] *= 0.42
        sh[ry+5:ry+10] *= 0.82
        sh_h[ry:ry+5] *= 0.2
    moss = np.clip((n1-0.56)*2.8, 0, 1)
    sh = sh*(1-moss[...,None]*0.5) + np.array([0.22,0.23,0.13])*moss[...,None]*0.5
    sh *= (0.78 + 0.38*n2[...,None])
    write_tga_rgba("gamedata/textures/roof/roof_slate_shifer.tga", np.clip(sh*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/roof/roof_slate_shifer_nrm.tga", height_to_normal(sh_h, 5.0))

    # 9. Grey weathered wooden fence planks
    n1, n2 = tileable_fbm(sz,5,81,4), tileable_fbm(sz,4,82,24)
    xx_i = np.arange(sz)[None, :]
    p_gap = ((xx_i % 32) < 3).astype(np.float32)
    grain = np.sin((xx_i * 0.35 + n1 * 18.0)) * 0.5 + 0.5
    wf = np.stack([0.33+grain*0.09, 0.32+grain*0.09, 0.29+grain*0.08], axis=-1)
    wf *= (1.0 - 0.78*p_gap[...,None]) * (0.75 + 0.45*n2[...,None])
    write_tga_rgba("gamedata/textures/wood/wood_fence_grey.tga", np.clip(wf*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wood/wood_fence_grey_nrm.tga", height_to_normal((1-p_gap)*0.7+grain*0.3, 4.0))

    # 10. Dark rotting timber (rafters, porch, ladders, logs)
    wt = np.stack([0.26+grain*0.10, 0.21+grain*0.08, 0.16+grain*0.06], axis=-1) * (0.72 + 0.48*n2[...,None])
    write_tga_rgba("gamedata/textures/wood/wood_planks_dark.tga", np.clip(wt*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wood/wood_planks_dark_nrm.tga", height_to_normal(grain*0.6+n2*0.4, 3.6))

    # 11. Poplar tree bark
    n1, n2 = tileable_fbm(sz,5,88,6), tileable_fbm(sz,5,89,24)
    furrow = np.sin((xx_i * 0.22 + n1 * 24.0)) * 0.5 + 0.5
    bk = np.stack([0.24+furrow*0.14, 0.22+furrow*0.12, 0.19+furrow*0.10], axis=-1) * (0.68+0.55*n2[...,None])
    write_tga_rgba("gamedata/textures/wood/wood_bark_poplar.tga", np.clip(bk*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/wood/wood_bark_poplar_nrm.tga", height_to_normal(furrow*0.7+n2*0.3, 4.5))

    # 12. Autumn leafy foliage with alpha cutout
    fol = Image.new("RGBA", (sz, sz), (0, 0, 0, 0))
    fd = ImageDraw.Draw(fol)
    rf = np.random.default_rng(101)
    for _ in range(950):
        cx, cy = int(rf.integers(32, sz-32)), int(rf.integers(32, sz-32))
        if (cx-sz/2)**2 + (cy-sz/2)**2 > (sz*0.44)**2:
            continue
        rx, ry = int(rf.integers(8, 22)), int(rf.integers(6, 16))
        pick = rf.random()
        if pick < 0.52:
            c = (int(rf.integers(45,82)), int(rf.integers(60,98)), int(rf.integers(28,48)), 255)
        elif pick < 0.82:
            c = (int(rf.integers(78,118)), int(rf.integers(68,96)), int(rf.integers(26,44)), 255)
        else:
            c = (int(rf.integers(95,132)), int(rf.integers(58,82)), int(rf.integers(24,38)), 255)
        fd.ellipse([cx-rx, cy-ry, cx+rx, cy+ry], fill=c)
    write_tga_rgba("gamedata/textures/wood/foliage_autumn.tga", np.asarray(fol))

    # 13. Bus side texture (blue & white Soviet PAZ/UAZ)
    n1 = tileable_fbm(sz,5,91,4)
    fine = rng.random((sz,sz), dtype=np.float32)
    bus = np.where((((yy>0.08)&(yy<0.16))|(yy>0.58))[...,None],
                   np.array([0.24,0.43,0.59],np.float32), np.array([0.67,0.69,0.70],np.float32))
    rust = np.clip((n1-0.54)*3.2 + (yy>0.65)*0.28, 0, 1) * (0.5+0.5*fine)
    bus = bus*(1-rust[...,None]*0.72) + np.array([0.32,0.15,0.08])*rust[...,None]*0.72
    bus *= (0.82 + 0.25*n1[...,None])
    pil_s = Image.fromarray(np.clip(bus*255,0,255).astype(np.uint8))
    ds = ImageDraw.Draw(pil_s)
    for x0 in range(28, 460, 88):
        ds.rounded_rectangle([x0, 96, x0+72, 232], radius=10, fill=(28,34,38), outline=(22,20,19), width=6)
    ds.rectangle([0, 448, sz, sz], fill=(38,34,32))
    write_tga_rgba("gamedata/textures/veh/veh_bus_side.tga", np.asarray(pil_s))
    write_tga_rgba("gamedata/textures/veh/veh_bus_side_nrm.tga", height_to_normal(n1*0.4+rust*0.3, 2.5))

    # 14. Bus rear texture with big crisp 5982 XMO plate (input_file_5.jpeg!)
    pil_r = Image.fromarray(np.clip(bus*255,0,255).astype(np.uint8))
    dr = ImageDraw.Draw(pil_r)
    for x0, x1 in [(36,150),(174,338),(362,476)]:
        dr.rounded_rectangle([x0, 95, x1, 240], radius=16, outline=(34,30,28), width=8)
        dr.rounded_rectangle([x0+8, 103, x1-8, 232], radius=10, outline=(128,125,120), width=3)
    for lx in (68, 412):
        dr.rectangle([lx, 275, lx+34, 378], fill=(34,29,27), outline=(18,16,15), width=3)
        dr.ellipse([lx+6, 284, lx+28, 306], fill=(165,52,25))
        dr.ellipse([lx+6, 315, lx+28, 337], fill=(175,24,20))
        dr.ellipse([lx+6, 346, lx+28, 368], fill=(190,185,168))
    dr.rectangle([204, 314, 308, 392], fill=(178,168,148), outline=(52,42,34), width=4)
    try:
        fnt = ImageFont.load_default(size=28)
    except TypeError:
        fnt = ImageFont.load_default()
    dr.text((220, 320), "5982", fill=(28,24,20), font=fnt)
    dr.text((224, 353), "XMO", fill=(28,24,20), font=fnt)
    dr.rectangle([0, 448, sz, sz], fill=(38,34,32))
    write_tga_rgba("gamedata/textures/veh/veh_bus_rear.tga", np.asarray(pil_r))

    # 15. Rusty metal & white car paint
    n1, n2 = tileable_fbm(sz,5,111,4), tileable_fbm(sz,5,112,14)
    rm = np.array([0.34,0.17,0.11])*n1[...,None] + np.array([0.22,0.20,0.18])*(1-n1[...,None])
    rm *= (0.72 + 0.45*n2[...,None])
    write_tga_rgba("gamedata/textures/veh/veh_rust_metal.tga", np.clip(rm*255,0,255).astype(np.uint8))
    write_tga_rgba("gamedata/textures/veh/veh_rust_metal_nrm.tga", height_to_normal(n1*0.5+n2*0.5, 3.0))

    wc = np.array([0.66,0.66,0.63])*(0.82+0.25*n1[...,None])
    wc_r = np.clip((n2-0.66)*3.5, 0, 1)
    wc = wc*(1-wc_r[...,None]*0.65) + np.array([0.33,0.17,0.10])*wc_r[...,None]*0.65
    write_tga_rgba("gamedata/textures/veh/veh_white_car.tga", np.clip(wc*255,0,255).astype(np.uint8))

    # 16. Wooden crate & barrel
    cr = np.stack([0.36+grain*0.10, 0.29+grain*0.08, 0.20+grain*0.06], axis=-1) * (0.75+0.42*n2[...,None])
    pc = Image.fromarray(np.clip(cr*255,0,255).astype(np.uint8))
    dc = ImageDraw.Draw(pc)
    dc.rectangle([0,0,sz-1,sz-1], outline=(50,38,26), width=36)
    dc.line([0,0,sz,sz], fill=(58,44,30), width=26)
    for y in (128,256,384):
        dc.line([0,y,sz,y], fill=(38,28,18), width=6)
    write_tga_rgba("gamedata/textures/prop/prop_crate.tga", np.asarray(pc))
    write_tga_rgba("gamedata/textures/prop/prop_crate_nrm.tga", height_to_normal(grain*0.5+n2*0.3, 3.0))

    # 17. Stalker camo & Sidorovich sweater
    sc1, sc2 = tileable_fbm(sz,4,131,8), tileable_fbm(sz,4,132,16)
    camo = np.stack([0.27+sc1*0.12, 0.28+sc1*0.12, 0.20+sc1*0.08], axis=-1)
    p2 = (sc2 > 0.56).astype(np.float32)
    camo = camo*(1-p2[...,None]*0.32) + np.array([0.16,0.17,0.12])*p2[...,None]*0.32
    write_tga_rgba("gamedata/textures/act/act_stalker.tga", np.clip(camo*255,0,255).astype(np.uint8))

    sid = np.stack([0.38+sc1*0.10, 0.30+sc1*0.08, 0.23+sc1*0.06], axis=-1) * (0.82+0.3*sc2[...,None])
    write_tga_rgba("gamedata/textures/act/act_sidorovich.tga", np.clip(sid*255,0,255).astype(np.uint8))

    # Flat default normal map (128, 128, 255)
    flat = np.zeros((32,32,4), dtype=np.uint8)
    flat[...,0], flat[...,1], flat[...,2], flat[...,3] = 128, 128, 255, 255
    write_tga_rgba("gamedata/textures/flat_nrm.tga", flat)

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
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-6);
    mat3 TBN = mat3(T * invmax, B * invmax, N);
    return normalize(TBN * (mapN * 2.0 - 1.0));
}

float calcShadow(vec4 lp, float ndotl) {
    if (uEnableShadows == 0) return 1.0;
    vec3 proj = lp.xyz / max(lp.w, 1e-5);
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
        FragColor = vec4(vColor * tex1.rgb * 2.2, tex1.a);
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
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(uSunDir);

    float ndotl = max(dot(N, L), 0.0);
    float shadow = calcShadow(vLightPos, ndotl);
    // Reduce sunlight inside Sidorovich underground bunker
    float bunkerMask = 1.0;
    if (vWorldPos.x < -44.8 && vWorldPos.y < -0.35 && vWorldPos.z < -7.0 && vWorldPos.z > -16.0)
        bunkerMask = 0.06;

    vec3 hemi = mix(uGroundColor, uSkyColor, N.y * 0.5 + 0.5) * mix(0.28, 1.0, bunkerMask);
    vec3 col = albedo * hemi;

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 28.0) * 0.14;
    col += (albedo * ndotl * uSunColor + spec * uSunColor) * shadow * bunkerMask;

    // Warm rim sunset glow
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * max(dot(-L, V), 0.0) * 0.25 * bunkerMask;
    col += uSunColor * rim * albedo;

    // Campfire dynamic flickering point light (-5.2, 0.8, -7.6)
    vec3 firePos = vec3(-5.2, 0.85, -7.6);
    vec3 fVec = firePos - vWorldPos;
    float fDist = length(fVec);
    float fAtt = 1.0 / (1.0 + 0.18 * fDist + 0.12 * fDist * fDist);
    float fDot = max(dot(N, fVec / max(fDist, 0.001)), 0.15);
    col += albedo * vec3(2.8, 1.25, 0.35) * fAtt * fDot * uCampfireFlicker;

    // Sidorovich bunker hanging lamp (-49.2, -0.5, -11.5)
    vec3 lampPos = vec3(-49.2, -0.45, -11.5);
    vec3 lVec = lampPos - vWorldPos;
    float lDist = length(lVec);
    float lAtt = 1.0 / (1.0 + 0.25 * lDist + 0.18 * lDist * lDist);
    float lDot = max(dot(N, lVec / max(lDist, 0.001)), 0.22);
    col += albedo * vec3(2.5, 1.85, 1.05) * lAtt * lDot;

    // Electro anomalies cyan glow
    for (int i = 0; i < 2; ++i) {
        vec3 ap = (i == 0) ? uAnomalyPos0 : uAnomalyPos1;
        vec3 av = ap - vWorldPos;
        float ad = length(av);
        float aa = 1.0 / (1.0 + 0.35 * ad + 0.22 * ad * ad);
        float pulse = 0.65 + 0.35 * sin(uTime * 5.0 + float(i) * 2.1);
        col += albedo * vec3(0.45, 1.35, 2.2) * aa * pulse;
    }

    // Player flashlight (L)
    if (uFlashlightOn == 1) {
        vec3 fv = uCamPos - vWorldPos;
        float fd = length(fv);
        vec3 fl = fv / max(fd, 0.001);
        float spot = dot(-fl, normalize(uCamDir));
        float cone = smoothstep(0.86, 0.96, spot);
        float att = 1.0 / (1.0 + 0.06 * fd + 0.015 * fd * fd);
        col += albedo * vec3(2.4, 2.25, 1.95) * cone * att * max(dot(N, fl), 0.12);
    }

    // Exponential atmospheric dusk fog
    float dist = length(vWorldPos - uCamPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 1.35));
    col = mix(col, uFogColor, clamp(fog, 0.0, 0.92));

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
    vec3 zenith = vec3(0.11, 0.12, 0.18);
    vec3 mid = vec3(0.32, 0.28, 0.31);
    vec3 horizon = vec3(0.68, 0.43, 0.32);
    vec3 col = mix(horizon, mid, smoothstep(0.0, 0.28, h));
    col = mix(col, zenith, smoothstep(0.22, 0.9, h));

    float sunAmt = max(dot(d, normalize(uSunDir)), 0.0);
    col += vec3(1.5, 0.85, 0.45) * pow(sunAmt, 14.0) * 0.9;
    col += vec3(2.8, 1.9, 1.1) * pow(sunAmt, 220.0);

    if (d.y > 0.01) {
        vec2 uv = d.xz / (d.y + 0.18) * 1.4 + vec2(uTime * 0.008, uTime * 0.003);
        float c = fbm(uv);
        float c2 = fbm(uv * 2.2 - vec2(uTime*0.005, 0.0));
        float cloud = smoothstep(0.36, 0.78, c*0.7 + c2*0.3);
        vec3 cloudDark = vec3(0.14, 0.13, 0.16);
        vec3 cloudLit = vec3(0.88, 0.62, 0.44);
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
        // Cheap soft bloom tap from bright pixels
        vec2 ts = 2.0 / vec2(textureSize(uSceneTex, 0));
        vec3 b = vec3(0.0);
        b += max(texture(uSceneTex, vUV+vec2(ts.x,0)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV-vec2(ts.x,0)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV+vec2(0,ts.y)).rgb - 1.0, 0.0);
        b += max(texture(uSceneTex, vUV-vec2(0,ts.y)).rgb - 1.0, 0.0);
        col += b * 0.14;
    }
    col = aces(col * 1.15);
    col = pow(col, vec3(1.0 / 2.2));

    if (uEnablePost == 1) {
        // SoC gritty color grade + subtle vignette + film grain
        vec2 cc = vUV - 0.5;
        float vig = 1.0 - dot(cc, cc) * 0.72;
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
uniform int uMode; // 0=solid, 1=font alpha, 2=rgba tex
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

def gen_sounds():
    print("Synthesizing Zone ambient & SFX WAV files...")
    sr = 22050
    rng = np.random.default_rng(7)
    # 1. Zone ambient eerie wind loop (4s)
    t = np.linspace(0, 4.0, sr*4, endpoint=False)
    w = rng.normal(0, 0.35, t.shape)
    # smooth lowpass wind
    k = np.ones(45)/45.0
    wind = np.convolve(w, k, mode='same') * (0.65 + 0.35*np.sin(2*np.pi*t/4.0))
    drone = 0.08*np.sin(2*np.pi*52*t) + 0.05*np.sin(2*np.pi*78*t + 0.4)
    save_wav("gamedata/sounds/ambient/zone_ambient.wav", wind*0.9 + drone)

    # 2. Bunker hum (2s)
    tb = np.linspace(0, 2.0, sr*2, endpoint=False)
    hum = 0.22*np.sin(2*np.pi*50*tb) + 0.12*np.sin(2*np.pi*100*tb) + 0.05*rng.normal(0, 0.4, tb.shape)
    save_wav("gamedata/sounds/ambient/bunker_hum.wav", hum*0.65)

    # 3. Campfire crackle loop (2s)
    cf = np.convolve(rng.normal(0, 0.2, tb.shape), np.ones(20)/20.0, mode='same')
    pops = (rng.random(tb.shape) > 0.9985).astype(np.float32) * rng.uniform(0.4, 1.0, tb.shape)
    pops = np.convolve(pops, np.exp(-np.arange(120)/18.0), mode='same')
    save_wav("gamedata/sounds/ambient/campfire_loop.wav", cf*0.5 + pops*0.8)

    # 4. Footsteps
    ts = np.linspace(0, 0.18, int(sr*0.18), endpoint=False)
    for i, f0 in enumerate([95, 118]):
        env = np.exp(-ts*22.0)
        nz = np.convolve(rng.normal(0, 0.7, ts.shape), np.ones(8)/8.0, mode='same')
        save_wav(f"gamedata/sounds/actor/step_dirt_{i+1}.wav", (nz*0.75 + 0.4*np.sin(2*np.pi*f0*ts))*env)

    # 5. PM & AK gunshots
    tg = np.linspace(0, 0.32, int(sr*0.32), endpoint=False)
    nz = rng.normal(0, 1.0, tg.shape)
    save_wav("gamedata/sounds/weapons/gun_pm.wav", (nz*np.exp(-tg*36.0)*0.8 + np.sin(2*np.pi*160*tg)*np.exp(-tg*28.0)*0.5))
    save_wav("gamedata/sounds/weapons/gun_ak.wav", (nz*np.exp(-tg*24.0)*0.95 + np.sin(2*np.pi*115*tg)*np.exp(-tg*20.0)*0.6))

    # 6. Geiger tick, PDA beep, UI click, Electro zap
    tt = np.linspace(0, 0.04, int(sr*0.04), endpoint=False)
    save_wav("gamedata/sounds/detectors/geiger_tick.wav", rng.normal(0, 1.0, tt.shape)*np.exp(-tt*220.0))
    tp = np.linspace(0, 0.12, int(sr*0.12), endpoint=False)
    save_wav("gamedata/sounds/interface/pda_beep.wav", np.sin(2*np.pi*1420*tp)*np.exp(-tp*18.0)*0.5)
    save_wav("gamedata/sounds/interface/ui_click.wav", np.sin(2*np.pi*820*tt)*np.exp(-tt*90.0)*0.45)
    tz = np.linspace(0, 0.45, int(sr*0.45), endpoint=False)
    zap = np.sin(2*np.pi*(900*np.exp(-tz*6.0))*tz)*np.exp(-tz*7.0)*0.6 + rng.normal(0,0.6,tz.shape)*np.exp(-tz*10.0)*0.5
    save_wav("gamedata/sounds/detectors/electro_zap.wav", zap)

def gen_stalker_files():
    print("Generating authentic S.T.A.L.K.E.R. folder hierarchy & configs...")
    write_text("fsgame.ltx", """$app_data_root$ = true| false| $fs_root$| user\\
$game_data$     = true| true|  $fs_root$| gamedata\\
$game_config$   = true| true|  $game_data$| config\\
$game_scripts$  = true| true|  $game_data$| scripts\\
$game_levels$   = true| true|  $game_data$| levels\\
$game_meshes$   = true| true|  $game_data$| meshes\\
$game_shaders$  = true| true|  $game_data$| shaders\\
$game_sounds$   = true| true|  $game_data$| sounds\\
$game_textures$ = true| true|  $game_data$| textures\\
$game_saves$    = true| false| $app_data_root$| savedgames\\
$logs$          = true| false| $app_data_root$| logs\\
""")
    files = {
        "gamedata/config/system.ltx": "[info_portions]\nfiles = info_l01escape\n[engine]\nversion = 1.0006\nno_sse42 = true\nrenderer = r2_gl33_core\n",
        "gamedata/config/alife.ltx": "[alife]\ntime_factor = 1.0\nswitch_distance = 150\nstart_time = 18:45:00\nstart_date = 01.05.2012\n",
        "gamedata/config/localization.ltx": "[string_table]\nlanguage = rus\nfont_prefix = _cent\n",
        "gamedata/config/game_levels.ltx": "[levels]\nlevel01 = l01_escape\n[l01_escape]\nname = Кордон\n",
        "gamedata/config/creatures/actor.ltx": "[actor]\nwalk_speed = 4.2\nsprint_speed = 7.6\ncrouch_speed = 2.0\njump_speed = 5.4\nmax_health = 100\n",
        "gamedata/config/creatures/m_stalker.ltx": "[stalker]\nsight_range = 60\nfaction = stalker\n",
        "gamedata/config/creatures/stalkers_esc.ltx": "[esc_trader]\nname = Сидорович\npos = -49.0, -2.8, -11.5\n[esc_wolf]\nname = Волк\npos = -0.5, 0.0, -10.2\n",
        "gamedata/config/gameplay/character_desc_escape.xml": "<xml><specific_character id='escape_trader'><name>Сидорович</name><bio>Местный торговец в бункере на Кордоне.</bio></specific_character></xml>\n",
        "gamedata/config/gameplay/dialogs_escape.xml": "<game_dialogs><dialog id='esc_trader_start'><phrase id='0'><text>Привет, Меченый! Заходи, поторгуем.</text></phrase></dialog></game_dialogs>\n",
        "gamedata/config/gameplay/tasks_escape.xml": "<game_tasks><game_task id='esc_find_medusa'><title>Найти артефакт «Медуза» у аномалии</title></game_task><game_task id='esc_talk_wolf'><title>Поговорить с Волком у погреба</title></game_task></game_tasks>\n",
        "gamedata/config/gameplay/info_l01escape.xml": "<game_information_portions><info_portion id='esc_tutorial_start'/><info_portion id='esc_wolf_met'/></game_information_portions>\n",
        "gamedata/config/misc/items.ltx": "[medkit]\ncost=300\n[bandage]\ncost=100\n[conserva]\ncost=150\n[vodka]\ncost=200\n[af_medusa]\ncost=2500\n",
        "gamedata/config/misc/trade_trader.ltx": "[trader]\nbuy_condition = 0.65\nsell_condition = 1.15\n[supplies_start]\nmedkit = 5\nbandage = 8\nconserva = 6\nvodka = 4\nammo_9x18 = 8\nammo_545x39 = 6\nwpn_aks74u = 1\n",
        "gamedata/config/misc/quest_items.ltx": "[af_medusa_quest]\nname = Артефакт «Медуза»\ninv_weight = 0.5\n",
        "gamedata/config/misc/zone_electro.ltx": "[zone_witches_galantine]\nradius = 3.2\ndamage = 28\nlight_color = 0.45, 1.35, 2.2\n",
        "gamedata/config/weathers/weather_escape_dusk.ltx": "[escape_dusk]\nsun_dir = -0.78, 0.34, -0.52\nsun_color = 1.35, 0.86, 0.56\nfog_color = 0.25, 0.22, 0.24\nfog_density = 0.011\n",
        "gamedata/config/weathers/env_ambient.ltx": "[esc_ambient]\nwind = ambient/zone_ambient.wav\ncampfire = ambient/campfire_loop.wav\nbunker = ambient/bunker_hum.wav\n",
        "gamedata/config/weapons/weapons.ltx": "#include w_pm.ltx\n#include w_aks74u.ltx\n#include w_bolt.ltx\n",
        "gamedata/config/weapons/w_pm.ltx": "[wpn_pm]\nname = ПМм\nammo_mag = 8\ndamage = 24\n",
        "gamedata/config/weapons/w_aks74u.ltx": "[wpn_aks74u]\nname = АКС-74У\nammo_mag = 30\ndamage = 36\n",
        "gamedata/config/weapons/w_bolt.ltx": "[bolt]\nname = Болт\nthrow_speed = 15\n",
        "gamedata/config/ui/ui_main_menu.xml": "<w><background/><title text='S.T.A.L.K.E.R.: Тень Чернобыля'/></w>\n",
        "gamedata/config/ui/hud_soc.xml": "<hud><health_bar/><stamina_bar/><minimap/></hud>\n",
        "gamedata/config/ui/trade.xml": "<trade><sidorovich_panel/><player_panel/></trade>\n",
        "gamedata/config/ui/pda.xml": "<pda><map level='l01_escape'/><tasks/></pda>\n",
        "gamedata/config/text/rus/ui_st_mm.xml": "<string_table><string id='ui_mm_newgame'><text>НОВАЯ ИГРА</text></string></string_table>\n",
        "gamedata/config/text/rus/st_items.xml": "<string_table><string id='st_medkit'><text>Аптечка</text></string></string_table>\n",
        "gamedata/config/text/rus/st_dialogs_escape.xml": "<string_table><string id='sid_hi'><text>Короче, Меченый, я тебя спас и в благородство играть не буду...</text></string></string_table>\n",
        "gamedata/levels/l01_escape/level.ltx": "[level]\nname = l01_escape\nregion = Cordon Rookie Village\nbunker_pos = -45.5, -11.5\nspawn_pos = 38.0, 0.2\n",
        "gamedata/levels/l01_escape/level.spawn": "SPAWN_CAMPFIRE=-5.2,-7.6\nSPAWN_SIDOROVICH=-49.0,-11.5\nSPAWN_WOLF=-0.5,-10.2\nSPAWN_GUARD_MASK=5.0,8.2\nSPAWN_GUARD_PORCH=8.8,-6.4\n",
        "gamedata/levels/l01_escape/level.snd_env": "zone_wind_dusk=1.0\nbunker_reverb=0.65\n",
        "gamedata/levels/l01_escape/level_stat.txt": "Houses: 7 (+ cellar + outhouse + bunker)\nVehicles: bus_5982_XMO, gaz53_truck, white_sedan, rusty_trailer\nTrees: 22\n",
        "gamedata/levels/l01_escape/village_map.cfg": "road_z=0.0\nroad_width=7.4\nbus=34.5,3.2\ntruck=33.5,13.8\ncar=7.2,2.6\ncampfire=-5.2,-7.6\n",
        "gamedata/scripts/xr_logic.script": "-- X-Ray logic stub\nfunction activate_by_section(npc, sec) return true end\n",
        "gamedata/scripts/escape_dialog.script": "function trader_greeting()\n  return 'Привет, Меченый! За артефакт Медуза хорошо заплачу.'\nend\n",
        "gamedata/scripts/trader_sidorovich.script": "TRADER_NAME = 'Сидорович'\nBUNKER_COORDS = {-49.0, -2.8, -11.5}\n",
        "gamedata/scripts/ui_main_menu.script": "VERSION = '1.0006 (No-SSE4.2)'\n",
        "gamedata/scripts/bind_stalker.script": "function actor_spawn() end\n",
        "gamedata/meshes/actors/stalker_manifest.txt": "stalker_novice, stalker_gasmask, stalker_wolf, trader_sidorovich\n",
        "gamedata/meshes/objects/props_manifest.txt": "crate, barrel, ladder, logs, campfire, tire, pole, artifact_medusa\n",
        "gamedata/meshes/veh/vehicles_manifest.txt": "bus_paz_5982_XMO, truck_gaz53, car_vaz_white, trailer_tank\n",
        "user/logs/xray_info.log": "Engine ready: X-Ray GL3.3 No-SSE4.2\n",
    }
    for k, v in files.items():
        write_text(k, v)
    makedirs(os.path.join(OUT, "user/savedgames"))

if __name__ == "__main__":
    gen_textures(512)
    gen_shaders()
    gen_sounds()
    gen_stalker_files()
    print(f"Done! All gamedata generated into '{OUT}'.")