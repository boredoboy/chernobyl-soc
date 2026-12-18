#include "world.h"
#include "assets.h"
#include <cmath>
#include <algorithm>

static const float PI = 3.14159265f;

void MeshBatch::upload() {
    if (verts.empty()) { vertCount = 0; return; }
    if (!vao) glGenVertexArrays(1, &vao);
    if (!vbo) glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(WorldVertex)), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)(8 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(WorldVertex), (void*)(11 * sizeof(float)));
    glBindVertexArray(0);
    vertCount = (int)verts.size();
}

void MeshBatch::destroy() {
    if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
    if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
}

static void pushTri(MeshBatch& m, Vec3 a, Vec3 b, Vec3 c, Vec3 n,
                    Vec2 ua, Vec2 ub, Vec2 uc, Vec3 col, float flag = 0.0f) {
    m.verts.push_back({a.x,a.y,a.z, n.x,n.y,n.z, ua.x,ua.y, col.x,col.y,col.z, flag});
    m.verts.push_back({b.x,b.y,b.z, n.x,n.y,n.z, ub.x,ub.y, col.x,col.y,col.z, flag});
    m.verts.push_back({c.x,c.y,c.z, n.x,n.y,n.z, uc.x,uc.y, col.x,col.y,col.z, flag});
}

static void pushQuad(MeshBatch& m, Vec3 a, Vec3 b, Vec3 c, Vec3 d,
                     Vec2 ua, Vec2 ub, Vec2 uc, Vec2 ud, Vec3 col = {1,1,1}, float flag = 0.0f) {
    Vec3 n = norm3(cross3(b - a, c - a));
    pushTri(m, a, b, c, n, ua, ub, uc, col, flag);
    pushTri(m, a, c, d, n, ua, uc, ud, col, flag);
}

static Vec3 rotPt(Vec3 p, Vec3 c, float yaw) {
    float co = std::cos(yaw), si = std::sin(yaw);
    float dx = p.x - c.x, dz = p.z - c.z;
    return { c.x + dx * co + dz * si, p.y, c.z - dx * si + dz * co };
}

static void addBox(MeshBatch& m, Vec3 mn, Vec3 mx, float uvScale = 0.5f,
                   Vec3 col = {1,1,1}, float yaw = 0.0f, Vec3 pivot = {0,0,0}, float flag = 0.0f) {
    Vec3 p[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
        {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}
    };
    if (std::fabs(yaw) > 1e-4f) for (int i=0;i<8;++i) p[i] = rotPt(p[i], pivot, yaw);
    float sx = (mx.x - mn.x) * uvScale, sy = (mx.y - mn.y) * uvScale, sz = (mx.z - mn.z) * uvScale;
    // Front (+Z), Back (-Z), Right (+X), Left (-X), Top (+Y), Bottom (-Y)
    pushQuad(m, p[4], p[5], p[6], p[7], {0,0}, {sx,0}, {sx,sy}, {0,sy}, col, flag);
    pushQuad(m, p[1], p[0], p[3], p[2], {0,0}, {sx,0}, {sx,sy}, {0,sy}, col, flag);
    pushQuad(m, p[5], p[1], p[2], p[6], {0,0}, {sz,0}, {sz,sy}, {0,sy}, col, flag);
    pushQuad(m, p[0], p[4], p[7], p[3], {0,0}, {sz,0}, {sz,sy}, {0,sy}, col, flag);
    pushQuad(m, p[7], p[6], p[2], p[3], {0,0}, {sx,0}, {sx,sz}, {0,sz}, col, flag);
    pushQuad(m, p[0], p[1], p[5], p[4], {0,0}, {sx,0}, {sx,sz}, {0,sz}, col, flag);
}

static void addBoxCollider(World& w, float cx, float cz, float hx, float hz, float minY = 0.0f, float maxY = 4.0f) {
    w.colliders.push_back({cx - hx, minY, cz - hz, cx + hx, maxY, cz + hz});
}

static void addFence(World& w, float x0, float z0, float x1, float z1, float h = 1.65f, bool collide = true) {
    float dx = x1 - x0, dz = z1 - z0;
    float L = std::sqrt(dx * dx + dz * dz);
    if (L < 0.1f) return;
    Vec3 a0 = {x0, 0, z0}, a1 = {x1, 0, z1}, b1 = {x1, h, z1}, b0 = {x0, h, z0};
    pushQuad(w.fenceWood, a0, a1, b1, b0, {0,0}, {L*0.45f,0}, {L*0.45f,1.0f}, {0,1.0f}, {0.95f,0.95f,0.93f});
    // Concrete posts every ~2.8 m
    int n = std::max(2, (int)(L / 2.8f) + 1);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (n - 1);
        float px = x0 + dx * t, pz = z0 + dz * t;
        addBox(w.concrete, {px-0.08f, 0, pz-0.08f}, {px+0.08f, h+0.12f, pz+0.08f}, 0.5f, {0.9f,0.9f,0.88f});
    }
    if (collide) {
        float mnx = std::min(x0, x1) - 0.12f, mxx = std::max(x0, x1) + 0.12f;
        float mnz = std::min(z0, z1) - 0.12f, mxz = std::max(z0, z1) + 0.12f;
        w.colliders.push_back({mnx, 0.0f, mnz, mxx, h, mxz});
    }
}

static void addLadder(MeshBatch& m, Vec3 base, float height, float yaw) {
    Vec3 p = base;
    addBox(m, {p.x-0.28f, p.y, p.z-0.04f}, {p.x-0.22f, p.y+height, p.z+0.04f}, 0.5f, {0.85f,0.8f,0.75f}, yaw, p);
    addBox(m, {p.x+0.22f, p.y, p.z-0.04f}, {p.x+0.28f, p.y+height, p.z+0.04f}, 0.5f, {0.85f,0.8f,0.75f}, yaw, p);
    int steps = (int)(height / 0.36f);
    for (int i = 1; i <= steps; ++i) {
        float y = p.y + i * 0.36f;
        addBox(m, {p.x-0.25f, y-0.03f, p.z-0.03f}, {p.x+0.25f, y+0.03f, p.z+0.03f}, 0.5f, {0.9f,0.84f,0.78f}, yaw, p);
    }
}

static void addCylinder(MeshBatch& m, Vec3 base, float rBot, float rTop, float h, int segs, Vec3 col = {1,1,1}) {
    for (int i = 0; i < segs; ++i) {
        float a0 = 2*PI*i/segs, a1 = 2*PI*(i+1)/segs;
        Vec3 b0 = {base.x+std::cos(a0)*rBot, base.y, base.z+std::sin(a0)*rBot};
        Vec3 b1 = {base.x+std::cos(a1)*rBot, base.y, base.z+std::sin(a1)*rBot};
        Vec3 t1 = {base.x+std::cos(a1)*rTop, base.y+h, base.z+std::sin(a1)*rTop};
        Vec3 t0 = {base.x+std::cos(a0)*rTop, base.y+h, base.z+std::sin(a0)*rTop};
        pushQuad(m, b0, b1, t1, t0, {(float)i/segs,0}, {(float)(i+1)/segs,0}, {(float)(i+1)/segs,1}, {(float)i/segs,1}, col);
    }
    // Top cap
    for (int i = 0; i < segs; ++i) {
        float a0 = 2*PI*i/segs, a1 = 2*PI*(i+1)/segs;
        Vec3 c = {base.x, base.y+h, base.z};
        Vec3 t0 = {base.x+std::cos(a0)*rTop, base.y+h, base.z+std::sin(a0)*rTop};
        Vec3 t1 = {base.x+std::cos(a1)*rTop, base.y+h, base.z+std::sin(a1)*rTop};
        pushTri(m, c, t0, t1, {0,1,0}, {0.5f,0.5f}, {0.5f+0.5f*std::cos(a0),0.5f+0.5f*std::sin(a0)}, {0.5f+0.5f*std::cos(a1),0.5f+0.5f*std::sin(a1)}, col);
    }
}

static void addHouse(World& w, MeshBatch& wallBatch, float cx, float cz, float wx, float dz,
                     float wallH, float ridgeH, bool ridgeAlongX, int roofState,
                     float porchDir = 0 /*0=none, 1=south, -1=north*/) {
    // Concrete foundation plinth
    addBox(w.concrete, {cx-wx*0.5f-0.12f, -0.3f, cz-dz*0.5f-0.12f},
                       {cx+wx*0.5f+0.12f, 0.45f, cz+dz*0.5f+0.12f}, 0.4f);
    // Main solid house shell
    addBox(wallBatch, {cx-wx*0.5f, 0.45f, cz-dz*0.5f},
                      {cx+wx*0.5f, wallH, cz+dz*0.5f}, 0.35f);
    addBoxCollider(w, cx, cz, wx*0.5f + 0.12f, dz*0.5f + 0.12f, 0.0f, wallH);

    // Gable ends & dark interior attic box (seen through holes in roof!)
    addBox(w.darkWood, {cx-wx*0.44f, wallH-0.25f, cz-dz*0.44f},
                       {cx+wx*0.44f, wallH+0.12f, cz+dz*0.44f}, 0.5f, {0.35f,0.32f,0.28f});

    // Chimney
    addBox(w.brick, {cx-0.55f, wallH, cz-0.45f}, {cx+0.25f, wallH+ridgeH+0.9f, cz+0.35f}, 0.6f);

    float ov = 0.45f;
    float eaveY = wallH - 0.12f;
    float topY = wallH + ridgeH;

    if (ridgeAlongX) {
        // Gable triangles at west & east
        Vec3 wl = {cx-wx*0.5f, wallH, cz+dz*0.5f}, wr = {cx-wx*0.5f, wallH, cz-dz*0.5f}, wt = {cx-wx*0.5f, topY, cz};
        Vec3 el = {cx+wx*0.5f, wallH, cz-dz*0.5f}, er = {cx+wx*0.5f, wallH, cz+dz*0.5f}, et = {cx+wx*0.5f, topY, cz};
        pushTri(w.darkWood, wl, wt, wr, {-1,0,0}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        pushTri(w.darkWood, el, et, er, {1,0,0}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        // Wooden rafters every ~1.2m (ALWAYS visible on ruined roofs like input_file_1 & 2!)
        int nr = std::max(5, (int)(wx / 1.15f));
        for (int i = 0; i <= nr; ++i) {
            float rx = cx - wx*0.5f + (wx * i) / nr;
            addBox(w.darkWood, {rx-0.06f, topY-0.12f, cz-0.06f}, {rx+0.06f, topY+0.04f, cz+0.06f});
            Vec3 rN = {rx, eaveY, cz-dz*0.5f-ov}, rS = {rx, eaveY, cz+dz*0.5f+ov}, rT = {rx, topY, cz};
            pushQuad(w.darkWood, {rN.x-0.05f,rN.y,rN.z}, {rN.x+0.05f,rN.y,rN.z}, {rT.x+0.05f,rT.y,rT.z}, {rT.x-0.05f,rT.y,rT.z}, {0,0},{1,0},{1,3},{0,3}, {0.72f,0.62f,0.52f});
            pushQuad(w.darkWood, {rT.x-0.05f,rT.y,rT.z}, {rT.x+0.05f,rT.y,rT.z}, {rS.x+0.05f,rS.y,rS.z}, {rS.x-0.05f,rS.y,rS.z}, {0,0},{1,0},{1,3},{0,3}, {0.72f,0.62f,0.52f});
        }
        // Horizontal purlins
        for (int k = 1; k <= 3; ++k) {
            float f = k / 4.0f;
            float py = topY + (eaveY - topY) * f;
            float pzN = cz - (dz*0.5f+ov) * f, pzS = cz + (dz*0.5f+ov) * f;
            addBox(w.darkWood, {cx-wx*0.5f-ov, py-0.04f, pzN-0.04f}, {cx+wx*0.5f+ov, py+0.04f, pzN+0.04f});
            addBox(w.darkWood, {cx-wx*0.5f-ov, py-0.04f, pzS-0.04f}, {cx+wx*0.5f+ov, py+0.04f, pzS+0.04f});
        }
        // Slate sheet panels (selective holes based on roofState!)
        int nx = 7;
        for (int ix = 0; ix < nx; ++ix) {
            float x0 = cx - wx*0.5f - ov + (wx + 2*ov) * ix / nx;
            float x1 = cx - wx*0.5f - ov + (wx + 2*ov) * (ix+1) / nx;
            for (int side = 0; side < 2; ++side) {
                float zs = (side == 0) ? (cz - dz*0.5f - ov) : (cz + dz*0.5f + ov);
                bool hole = false;
                if (roofState == 2 && ix >= 1 && ix <= 5 && ((ix + side) % 2 == 0 || ix == 2 || ix == 3)) hole = true;
                if (roofState == 1 && ((ix == 2 && side == 1) || (ix == 4 && side == 0) || (ix == 1 && side == 0))) hole = true;
                if (roofState == 0 && ix == 5 && side == 1) hole = true;
                if (!hole) {
                    pushQuad(w.slateRoof, {x0, topY+0.05f, cz}, {x1, topY+0.05f, cz},
                                          {x1, eaveY+0.05f, zs}, {x0, eaveY+0.05f, zs},
                                          {0,0}, {1.2f,0}, {1.2f,2.0f}, {0,2.0f});
                }
            }
        }
    } else {
        // Ridge along Z (House S1!)
        Vec3 nl = {cx-wx*0.5f, wallH, cz-dz*0.5f}, nr = {cx+wx*0.5f, wallH, cz-dz*0.5f}, nt = {cx, topY, cz-dz*0.5f};
        Vec3 sl = {cx+wx*0.5f, wallH, cz+dz*0.5f}, sr = {cx-wx*0.5f, wallH, cz+dz*0.5f}, st = {cx, topY, cz+dz*0.5f};
        pushTri(w.darkWood, nl, nt, nr, {0,0,-1}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        pushTri(w.darkWood, sl, st, sr, {0,0,1}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        int nz = 7;
        for (int iz = 0; iz < nz; ++iz) {
            float z0 = cz - dz*0.5f - ov + (dz + 2*ov) * iz / nz;
            float z1 = cz - dz*0.5f - ov + (dz + 2*ov) * (iz+1) / nz;
            for (int side = 0; side < 2; ++side) {
                float xs = (side == 0) ? (cx - wx*0.5f - ov) : (cx + wx*0.5f + ov);
                bool hole = (roofState == 1 && iz == 5 && side == 1);
                if (!hole) {
                    pushQuad(w.slateRoof, {cx, topY+0.05f, z0}, {cx, topY+0.05f, z1},
                                          {xs, eaveY+0.05f, z1}, {xs, eaveY+0.05f, z0},
                                          {0,0},{1.2f,0},{1.2f,2.0f},{0,2.0f});
                }
            }
        }
    }

    // Dark recessed windows around house perimeter
    for (int i = -1; i <= 1; i += 2) {
        if (wx > 6.5f) {
            float wxp = cx + i * wx * 0.25f;
            addBox(w.darkWood, {wxp-0.75f, 1.35f, cz+dz*0.5f-0.02f}, {wxp+0.75f, 2.55f, cz+dz*0.5f+0.09f}, 0.8f, {0.22f,0.20f,0.18f});
            addBox(w.concrete, {wxp-0.88f, 1.25f, cz+dz*0.5f-0.01f}, {wxp+0.88f, 1.38f, cz+dz*0.5f+0.18f}, 0.8f);
            addBox(w.darkWood, {wxp-0.75f, 1.35f, cz-dz*0.5f-0.09f}, {wxp+0.75f, 2.55f, cz-dz*0.5f+0.02f}, 0.8f, {0.22f,0.20f,0.18f});
            addBox(w.concrete, {wxp-0.88f, 1.25f, cz-dz*0.5f-0.18f}, {wxp+0.88f, 1.38f, cz-dz*0.5f+0.01f}, 0.8f);
        }
    }

    // Concrete porch + wooden pergola awning (input_file_7.jpeg!)
    if (porchDir > 0.5f) {
        float pz = cz + dz*0.5f;
        addBox(w.concrete, {cx+1.1f, 0.0f, pz}, {cx+3.3f, 0.72f, pz+1.75f}, 0.6f);
        addBox(w.concrete, {cx+1.5f, 0.0f, pz+1.75f}, {cx+2.9f, 0.36f, pz+2.35f}, 0.6f);
        addBox(w.darkWood, {cx+1.45f, 0.72f, pz-0.02f}, {cx+2.95f, 2.85f, pz+0.08f}, 0.6f, {0.14f,0.13f,0.12f});
        // Slanted slatted pergola rafters above doorway
        for (int s = 0; s < 6; ++s) {
            float sx = cx + 1.1f + s * 0.42f;
            pushQuad(w.darkWood, {sx-0.05f, 3.05f, pz}, {sx+0.05f, 3.05f, pz},
                                 {sx+0.05f, 2.55f, pz+1.85f}, {sx-0.05f, 2.55f, pz+1.85f},
                                 {0,0},{0.2f,0},{0.2f,1.5f},{0,1.5f}, {0.32f,0.27f,0.22f});
        }
    }
}

static void addTree(World& w, float x, float z, float h, bool leafy, float seed) {
    float r = 0.28f + 0.08f * std::sin(seed);
    addCylinder(w.bark, {x, 0, z}, r*1.35f, r*0.48f, h*0.65f, 7);
    addBoxCollider(w, x, z, r*1.2f, r*1.2f, 0.0f, h*0.5f);
    // Branches
    for (int i = 0; i < 6; ++i) {
        float a = seed + i * (2*PI/6.0f);
        float by = h * (0.35f + 0.08f * i);
        float bx = x + std::cos(a) * (1.8f + 0.5f * std::sin(seed + i));
        float bz = z + std::sin(a) * (1.8f + 0.5f * std::sin(seed + i));
        Vec3 b0 = {x, by, z}, b1 = {bx, by + h*0.28f, bz};
        pushQuad(w.bark, {b0.x-0.09f,b0.y,b0.z}, {b0.x+0.09f,b0.y,b0.z}, {b1.x+0.03f,b1.y,b1.z}, {b1.x-0.03f,b1.y,b1.z}, {0,0},{0.5f,0},{0.5f,2},{0,2});
        // Crossed autumn foliage cards
        float cardSz = leafy ? (2.6f + 0.6f * std::cos(seed+i)) : (1.7f + 0.4f * std::cos(seed+i));
        Vec3 tint = leafy ? Vec3{0.92f, 0.95f, 0.88f} : Vec3{0.46f, 0.42f, 0.36f};
        for (int c = 0; c < 2; ++c) {
            float ca = a + c * PI * 0.5f;
            float dx = std::cos(ca) * cardSz * 0.5f, dz = std::sin(ca) * cardSz * 0.5f;
            pushQuad(w.foliage, {b1.x-dx, b1.y-cardSz*0.4f, b1.z-dz}, {b1.x+dx, b1.y-cardSz*0.4f, b1.z+dz},
                                {b1.x+dx, b1.y+cardSz*0.6f, b1.z+dz}, {b1.x-dx, b1.y+cardSz*0.6f, b1.z-dz},
                                {0,0},{1,0},{1,1},{0,1}, tint, 1.0f);
        }
    }
    if (leafy) {
        float topSz = 4.2f;
        Vec3 tc = {x, h * 0.85f, z};
        for (int c = 0; c < 3; ++c) {
            float ca = seed + c * PI / 3.0f;
            float dx = std::cos(ca)*topSz*0.5f, dz = std::sin(ca)*topSz*0.5f;
            pushQuad(w.foliage, {tc.x-dx, tc.y-topSz*0.4f, tc.z-dz}, {tc.x+dx, tc.y-topSz*0.4f, tc.z+dz},
                                {tc.x+dx, tc.y+topSz*0.6f, tc.z+dz}, {tc.x-dx, tc.y+topSz*0.6f, tc.z-dz},
                                {0,0},{1,0},{1,1},{0,1}, {0.9f,0.9f,0.85f}, 1.0f);
        }
    }
}

static void addStalkerModel(MeshBatch& m, Vec3 pos, float yaw, bool mask, bool sitting, bool fatTrader, float armPhase) {
    float hScale = fatTrader ? 0.92f : 1.0f;
    float wScale = fatTrader ? 1.48f : 1.0f;
    float hipY = sitting ? 0.42f : 0.88f;
    Vec3 bodyCol = fatTrader ? Vec3{0.92f, 0.88f, 0.82f} : Vec3{0.85f, 0.87f, 0.78f};
    // Legs
    if (!sitting) {
        float sw = std::sin(armPhase) * 0.12f;
        addBox(m, {pos.x-0.19f, 0.0f, pos.z-0.10f+sw}, {pos.x-0.04f, hipY, pos.z+0.10f+sw}, 1.0f, bodyCol, yaw, pos);
        addBox(m, {pos.x+0.04f, 0.0f, pos.z-0.10f-sw}, {pos.x+0.19f, hipY, pos.z+0.10f-sw}, 1.0f, bodyCol, yaw, pos);
    } else {
        addBox(m, {pos.x-0.22f, 0.0f, pos.z+0.08f}, {pos.x-0.04f, 0.48f, pos.z+0.44f}, 1.0f, bodyCol, yaw, pos);
        addBox(m, {pos.x+0.04f, 0.0f, pos.z+0.08f}, {pos.x+0.22f, 0.48f, pos.z+0.44f}, 1.0f, bodyCol, yaw, pos);
    }
    // Torso
    addBox(m, {pos.x-0.24f*wScale, hipY, pos.z-0.15f*wScale},
              {pos.x+0.24f*wScale, hipY+0.62f*hScale, pos.z+0.15f*wScale}, 1.0f, bodyCol, yaw, pos);
    // Arms
    float aOff = std::sin(armPhase) * 0.04f;
    addBox(m, {pos.x-0.35f*wScale, hipY+0.14f+aOff, pos.z-0.08f},
              {pos.x-0.23f*wScale, hipY+0.58f*hScale, pos.z+0.12f}, 1.0f, bodyCol, yaw, pos);
    addBox(m, {pos.x+0.23f*wScale, hipY+0.14f-aOff, pos.z-0.08f},
              {pos.x+0.35f*wScale, hipY+0.58f*hScale, pos.z+0.12f}, 1.0f, bodyCol, yaw, pos);
    // Head + hood/mask
    Vec3 skinCol = mask ? Vec3{0.62f, 0.58f, 0.48f} : Vec3{0.78f, 0.56f, 0.44f};
    addBox(m, {pos.x-0.13f, hipY+0.62f*hScale, pos.z-0.13f},
              {pos.x+0.13f, hipY+0.88f*hScale, pos.z+0.13f}, 1.0f, skinCol, yaw, pos);
    if (!fatTrader) {
        // Stalker hood
        addBox(m, {pos.x-0.15f, hipY+0.64f*hScale, pos.z-0.15f},
                  {pos.x+0.15f, hipY+0.91f*hScale, pos.z+0.06f}, 1.0f, bodyCol, yaw, pos);
    }
    if (mask) {
        // Gas mask snout & dark lenses
        addBox(m, {pos.x-0.06f, hipY+0.65f, pos.z+0.12f}, {pos.x+0.06f, hipY+0.74f, pos.z+0.24f}, 1.0f, {0.22f,0.22f,0.22f}, yaw, pos);
        addBox(m, {pos.x-0.10f, hipY+0.75f, pos.z+0.13f}, {pos.x-0.02f, hipY+0.81f, pos.z+0.16f}, 1.0f, {0.06f,0.06f,0.06f}, yaw, pos);
        addBox(m, {pos.x+0.02f, hipY+0.75f, pos.z+0.13f}, {pos.x+0.10f, hipY+0.81f, pos.z+0.16f}, 1.0f, {0.06f,0.06f,0.06f}, yaw, pos);
    }
    // AK gun across chest for stalkers
    if (!fatTrader && !sitting) {
        addBox(m, {pos.x-0.04f, hipY+0.28f, pos.z+0.16f}, {pos.x+0.42f, hipY+0.36f, pos.z+0.22f}, 1.0f, {0.14f,0.14f,0.14f}, yaw, pos);
    }
}

float World::getTerrainHeight(float x, float z) const {
    // Underground Sidorovich Bunker ramp & floor on the west side (-41..-55, z=-15..-7)
    if (x < -40.5f && x > -56.0f && z > -15.5f && z < -7.5f) {
        if (x > -45.5f) {
            float t = (-40.5f - x) / 5.0f;
            return -2.8f * std::clamp(t, 0.0f, 1.0f);
        }
        return -2.8f;
    }
    // Gentle hills encircling Rookie Village (keeping village floor completely flat y=0!)
    float dEdge = std::max({std::fabs(x) - 42.0f, std::fabs(z) - 27.0f, 0.0f});
    float h = 0.0f;
    if (dEdge > 0.0f) {
        h = (dEdge * 0.24f) + 1.15f * std::sin(x * 0.075f) * std::cos(z * 0.085f) * std::min(1.0f, dEdge / 14.0f);
        if (h > 14.0f) h = 14.0f;
    }
    // Small hill mound covering Sidorovich bunker roof
    float bx = x + 50.5f, bz = z + 11.5f;
    float bd = std::sqrt(bx*bx + bz*bz);
    if (bd < 11.0f && !(x > -45.5f && z > -14.2f && z < -8.8f)) {
        h = std::max(h, 2.2f * std::cos(bd / 11.0f * PI * 0.5f));
    }
    return h;
}

void World::build() {
    // Load 512x512 textures + normal maps from gamedata/
    GLuint flatNrm = loadTextureTGA("gamedata/textures/flat_nrm.tga");
    terrain.texAlbedo   = loadTextureTGA("gamedata/textures/terrain/terrain_autumn_grass.tga");
    terrain.texNormal   = loadTextureTGA("gamedata/textures/terrain/terrain_autumn_grass_nrm.tga");
    terrain.texAlbedo2  = loadTextureTGA("gamedata/textures/terrain/terrain_dirt_road.tga");
    terrain.texNormal2  = loadTextureTGA("gamedata/textures/terrain/terrain_dirt_road_nrm.tga");
    terrain.castsShadow = false;

    brick.texAlbedo        = loadTextureTGA("gamedata/textures/wall/wall_brick_old.tga");
    brick.texNormal        = loadTextureTGA("gamedata/textures/wall/wall_brick_old_nrm.tga");
    plasterPink.texAlbedo  = loadTextureTGA("gamedata/textures/wall/wall_plaster_pink.tga");
    plasterPink.texNormal  = loadTextureTGA("gamedata/textures/wall/wall_plaster_pink_nrm.tga");
    plasterCream.texAlbedo = loadTextureTGA("gamedata/textures/wall/wall_plaster_cream.tga");
    plasterCream.texNormal = loadTextureTGA("gamedata/textures/wall/wall_plaster_cream_nrm.tga");
    woodGreen.texAlbedo    = loadTextureTGA("gamedata/textures/wall/wall_wood_green.tga");
    woodGreen.texNormal    = loadTextureTGA("gamedata/textures/wall/wall_wood_green_nrm.tga");
    concrete.texAlbedo     = loadTextureTGA("gamedata/textures/crete/concrete_base.tga");
    concrete.texNormal     = loadTextureTGA("gamedata/textures/crete/concrete_base_nrm.tga");
    slateRoof.texAlbedo    = loadTextureTGA("gamedata/textures/roof/roof_slate_shifer.tga");
    slateRoof.texNormal    = loadTextureTGA("gamedata/textures/roof/roof_slate_shifer_nrm.tga");
    fenceWood.texAlbedo    = loadTextureTGA("gamedata/textures/wood/wood_fence_grey.tga");
    fenceWood.texNormal    = loadTextureTGA("gamedata/textures/wood/wood_fence_grey_nrm.tga");
    darkWood.texAlbedo     = loadTextureTGA("gamedata/textures/wood/wood_planks_dark.tga");
    darkWood.texNormal     = loadTextureTGA("gamedata/textures/wood/wood_planks_dark_nrm.tga");
    bark.texAlbedo         = loadTextureTGA("gamedata/textures/wood/wood_bark_poplar.tga");
    bark.texNormal         = loadTextureTGA("gamedata/textures/wood/wood_bark_poplar_nrm.tga");
    foliage.texAlbedo      = loadTextureTGA("gamedata/textures/wood/foliage_autumn.tga", true);
    foliage.texNormal      = flatNrm;
    foliage.alphaTest      = true;
    foliage.hasNormal      = false;
    busSide.texAlbedo      = loadTextureTGA("gamedata/textures/veh/veh_bus_side.tga", true);
    busSide.texNormal      = loadTextureTGA("gamedata/textures/veh/veh_bus_side_nrm.tga", true);
    busRear.texAlbedo      = loadTextureTGA("gamedata/textures/veh/veh_bus_rear.tga", true);
    busRear.texNormal      = flatNrm;
    rustMetal.texAlbedo    = loadTextureTGA("gamedata/textures/veh/veh_rust_metal.tga");
    rustMetal.texNormal    = loadTextureTGA("gamedata/textures/veh/veh_rust_metal_nrm.tga");
    whiteCar.texAlbedo     = loadTextureTGA("gamedata/textures/veh/veh_white_car.tga");
    whiteCar.texNormal     = flatNrm;
    crateWood.texAlbedo    = loadTextureTGA("gamedata/textures/prop/prop_crate.tga");
    crateWood.texNormal    = loadTextureTGA("gamedata/textures/prop/prop_crate_nrm.tga");
    stalkerMat.texAlbedo   = loadTextureTGA("gamedata/textures/act/act_stalker.tga");
    stalkerMat.texNormal   = flatNrm;
    sidorovichMat.texAlbedo= loadTextureTGA("gamedata/textures/act/act_sidorovich.tga");
    sidorovichMat.texNormal= flatNrm;
    emissive.texAlbedo     = createSolidTexture(255,255,255,255);
    emissive.texNormal     = flatNrm;
    emissive.hasNormal     = false;
    emissive.castsShadow   = false;

    // 1. Terrain mesh (-88..+88 X, -70..+70 Z, exact road blend & hills)
    const int NX = 88, NZ = 70;
    for (int iz = 0; iz < NZ; ++iz) {
        for (int ix = 0; ix < NX; ++ix) {
            float x0 = -88.0f + ix * 2.0f, x1 = x0 + 2.0f;
            float z0 = -70.0f + iz * 2.0f, z1 = z0 + 2.0f;
            auto makeV = [&](float x, float z) -> WorldVertex {
                float y = getTerrainHeight(x, z);
                // Cut open mouth of bunker ramp seamlessly
                if (x < -45.5f && x > -55.0f && z > -15.0f && z < -8.0f) y = -2.8f;
                float hx = getTerrainHeight(x+0.5f, z) - getTerrainHeight(x-0.5f, z);
                float hz = getTerrainHeight(x, z+0.5f) - getTerrainHeight(x, z-0.5f);
                Vec3 n = norm3({-hx, 1.0f, -hz});
                float road = 1.0f - std::clamp((std::fabs(z) - 2.9f) / 1.9f, 0.0f, 1.0f);
                if (x < -46.0f) road = 0.0f;
                // Side path to bunker
                if (x < -38.0f && x > -46.0f && z < -1.0f && z > -13.0f) road = std::max(road, 0.72f);
                float dark = (x > -24 && x < 24 && std::fabs(z) < 2.2f) ? 0.35f : 0.0f;
                return {x,y,z, n.x,n.y,n.z, x*0.24f,z*0.24f, road, dark, 0.0f, 3.0f};
            };
            WorldVertex a = makeV(x0,z0), b = makeV(x0,z1), c = makeV(x1,z1), d = makeV(x1,z0);
            terrain.verts.push_back(a); terrain.verts.push_back(b); terrain.verts.push_back(c);
            terrain.verts.push_back(a); terrain.verts.push_back(c); terrain.verts.push_back(d);
        }
    }

    // 2. EXACT 7 HOUSES from input_file_1.jpeg!
    addHouse(*this, plasterCream, -18.3f, -11.8f, 9.6f, 7.6f, 3.3f, 2.2f, true, 2, 0);   // N1 ruined
    addHouse(*this, brick,          6.6f, -11.4f, 10.6f, 7.4f, 3.6f, 2.5f, true, 1, 1);  // N2 Wolf's brick house + pergola porch!
    // Add cream plaster west side overlay on N2 matching input_file_4.jpeg!
    pushQuad(plasterCream, {1.26f,0.45f,-15.1f}, {1.26f,0.45f,-7.7f}, {1.26f,3.6f,-7.7f}, {1.26f,3.6f,-15.1f}, {0,0},{2,0},{2,1.2f},{0,1.2f});
    addLadder(darkWood, {1.22f, 0.0f, -10.8f}, 3.85f, PI * 0.5f);
    addCylinder(darkWood, {0.4f, 0.0f, -8.8f}, 0.42f, 0.42f, 0.96f, 12, {0.72f,0.62f,0.52f});
    addBox(crateWood, {-0.15f, 0.0f, -10.2f}, {0.55f, 0.58f, -9.5f}, 1.4f);

    addHouse(*this, woodGreen,     24.5f, -11.5f, 10.8f, 7.6f, 3.3f, 2.3f, true, 0, 0);  // N3 green-blue house
    addHouse(*this, plasterCream, -34.0f,   5.4f, 9.2f, 7.2f, 3.2f, 2.2f, true, 2, 0);   // S0 ruined west house
    addHouse(*this, plasterCream, -20.2f,  14.6f, 7.4f, 12.2f, 3.4f, 2.3f, false, 1, 0); // S1 long perpendicular house
    addHouse(*this, plasterPink,   -0.3f,  11.6f, 9.4f, 7.8f, 3.4f, 2.3f, true, 2, 0);   // S2 PINK plaster ruined house (input_file_2!)
    // Exact S2 pink wall props from input_file_2.jpeg (ladder, crate, barrel+can, logs)
    addLadder(darkWood, {1.6f, 0.0f, 7.55f}, 3.8f, 0.0f);
    addBox(crateWood, {2.85f, 0.0f, 6.95f}, {3.55f, 0.55f, 7.6f}, 1.4f);
    addCylinder(darkWood, {3.85f, 0.0f, 6.2f}, 0.44f, 0.44f, 0.98f, 14, {0.74f,0.64f,0.54f});
    addCylinder(emissive, {3.85f, 0.98f, 6.2f}, 0.045f, 0.045f, 0.14f, 8, {0.35f,0.7f,0.45f}); // energy drink can!
    for (int i = 0; i < 4; ++i)
        addBox(darkWood, {5.6f, i*0.24f, 6.9f}, {7.4f, (i+1)*0.24f, 7.35f}, 0.7f, {0.78f,0.72f,0.65f});

    addHouse(*this, plasterCream,  20.0f,  11.5f, 9.8f, 7.6f, 3.3f, 2.3f, true, 1, 0);   // S3 slate holes

    // 3. Brick Cellar next to N2 (input_file_4.jpeg!) & Outhouse near campfire
    addBox(brick, {-4.0f, 0.0f, -15.6f}, {-3.35f, 2.4f, -11.9f}, 0.6f);
    addBox(brick, {-1.45f, 0.0f, -15.6f}, {-0.8f, 2.4f, -11.9f}, 0.6f);
    addBox(brick, {-4.0f, 0.0f, -15.8f}, {-0.8f, 2.5f, -15.2f}, 0.6f);
    addBox(slateRoof, {-4.2f, 2.38f, -15.9f}, {-0.6f, 2.55f, -11.7f}, 0.6f);
    addBox(darkWood, {-3.35f, 0.0f, -15.2f}, {-1.45f, 2.15f, -13.0f}, 0.6f, {0.06f,0.06f,0.06f});
    addBoxCollider(*this, -2.4f, -13.8f, 1.6f, 1.9f);

    // Outhouse & shed behind campfire
    addBox(woodGreen, {-10.6f, 0.0f, -10.0f}, {-9.2f, 2.2f, -8.4f}, 0.7f, {0.75f,0.7f,0.62f});
    addBox(slateRoof, {-10.8f, 2.2f, -10.2f}, {-9.0f, 2.38f, -8.2f}, 0.7f);
    addBox(crateWood, {-10.8f, 0.0f, -7.5f}, {-10.1f, 0.55f, -6.8f}, 1.5f); // Stalker stash crate!

    // 4. Campfire ring (-5.2, -7.6) + logs + glowing fire!
    for (int i = 0; i < 10; ++i) {
        float a = 2*PI*i/10.0f;
        float sx = campfirePos.x + std::cos(a)*0.65f, sz = campfirePos.z + std::sin(a)*0.65f;
        addBox(concrete, {sx-0.14f,0,sz-0.14f}, {sx+0.14f,0.22f,sz+0.14f}, 1.0f, {0.35f,0.34f,0.32f});
    }
    addBox(darkWood, {campfirePos.x-1.6f,0,campfirePos.z+1.3f}, {campfirePos.x+0.2f,0.38f,campfirePos.z+1.7f}, 0.6f);
    addBox(darkWood, {campfirePos.x+1.3f,0,campfirePos.z-0.8f}, {campfirePos.x+1.7f,0.38f,campfirePos.z+1.0f}, 0.6f);
    addBox(emissive, {campfirePos.x-0.25f,0.12f,campfirePos.z-0.25f}, {campfirePos.x+0.25f,0.75f,campfirePos.z+0.25f}, 1.0f, {1.0f,0.48f,0.12f}, 0, campfirePos, 2.0f);

    // 5. SIDOROVICH UNDERGROUND BUNKER (west hill: x=-45..-54, z=-15..-8, y=-2.8)
    addBox(concrete, {-54.5f, -3.1f, -15.5f}, {-45.0f, -2.75f, -7.5f}, 0.35f); // floor
    addBox(concrete, {-54.5f, -0.05f, -15.5f}, {-45.0f, 0.38f, -7.5f}, 0.35f); // ceiling
    addBox(concrete, {-54.8f, -2.8f, -15.5f}, {-54.2f, 0.38f, -7.5f}, 0.35f);  // west back wall
    addBox(concrete, {-54.5f, -2.8f, -15.8f}, {-45.0f, 0.38f, -15.2f}, 0.35f); // north wall
    addBox(concrete, {-54.5f, -2.8f, -7.8f}, {-45.0f, 0.38f, -7.2f}, 0.35f);   // south wall
    // Entrance frame & concrete ramp walls
    addBox(concrete, {-45.5f, -2.8f, -15.5f}, {-44.8f, 0.38f, -12.9f}, 0.4f);
    addBox(concrete, {-45.5f, -2.8f, -10.1f}, {-44.8f, 0.38f, -7.5f}, 0.4f);
    addBox(concrete, {-45.5f, -0.6f, -12.9f}, {-44.8f, 0.38f, -10.1f}, 0.4f);
    addBox(concrete, {-45.0f, -2.8f, -13.2f}, {-40.4f, 0.8f, -12.8f}, 0.4f);
    addBox(concrete, {-45.0f, -2.8f, -10.2f}, {-40.4f, 0.8f, -9.8f}, 0.4f);
    // Counter desk, shelves, radio, glowing bulb inside bunker
    addBox(darkWood, {-48.4f, -2.8f, -14.8f}, {-47.6f, -1.65f, -8.2f}, 0.6f, {0.65f,0.58f,0.48f});
    addBox(crateWood, {-53.2f, -2.8f, -14.6f}, {-52.1f, -0.8f, -13.4f}, 1.0f);
    addBox(crateWood, {-53.2f, -2.8f, -9.6f}, {-52.1f, -0.8f, -8.4f}, 1.0f);
    addBox(emissive, {-49.4f, -0.55f, -11.7f}, {-49.0f, -0.35f, -11.3f}, 1.0f, {1.0f,0.88f,0.55f}, 0, {-49.2f,-0.45f,-11.5f}, 2.0f);
    // Colliders for bunker outer walls
    addBoxCollider(*this, -54.5f, -11.5f, 0.4f, 4.2f, -3.5f, 1.0f);
    addBoxCollider(*this, -49.8f, -15.5f, 4.8f, 0.4f, -3.5f, 1.0f);
    addBoxCollider(*this, -49.8f, -7.5f, 4.8f, 0.4f, -3.5f, 1.0f);
    addBoxCollider(*this, -48.0f, -11.5f, 0.45f, 3.3f, -3.0f, -1.6f); // counter desk barrier
    addBoxCollider(*this, -42.7f, -13.0f, 2.3f, 0.3f, -3.0f, 1.0f);
    addBoxCollider(*this, -42.7f, -10.0f, 2.3f, 0.3f, -3.0f, 1.0f);

    // 6. ALL FENCES matching input_file_1.jpeg!
    // North outer perimeter & dividers
    addFence(*this, -26.0f, -20.0f, 32.0f, -20.0f);
    addFence(*this, -26.0f, -20.0f, -26.0f, -4.2f);
    addFence(*this,  -5.8f, -20.0f,  -5.8f, -4.2f);
    addFence(*this,  15.8f, -20.0f,  15.8f, -4.2f);
    addFence(*this,  32.0f, -20.0f,  32.0f, -4.2f);
    // North road-front with gate openings
    addFence(*this, -26.0f, -4.2f, -11.0f, -4.2f);
    addFence(*this,  -8.0f, -4.2f,   1.8f, -4.2f);
    addFence(*this,   4.8f, -4.2f,  14.8f, -4.2f);
    addFence(*this,  16.2f, -4.2f,  23.5f, -4.2f);
    addFence(*this,  26.5f, -4.2f,  32.0f, -4.2f);
    // South outer perimeter & dividers
    addFence(*this, -26.0f,  22.5f,  29.0f,  22.5f);
    addFence(*this, -26.0f,   4.4f, -26.0f,  22.5f);
    addFence(*this, -12.0f,   4.4f, -12.0f,  22.5f);
    addFence(*this,   8.5f,   4.4f,   8.5f,  22.5f);
    addFence(*this,  29.0f,   4.4f,  29.0f,  22.5f);
    // South road-front with gate openings
    addFence(*this, -26.0f,   4.4f, -14.5f,   4.4f);
    addFence(*this, -11.8f,   4.4f,  -4.0f,   4.4f);
    addFence(*this,  -1.0f,   4.4f,   9.8f,   4.4f);
    addFence(*this,  12.6f,   4.4f,  29.0f,   4.4f);

    // 7. VEHICLES (Bus 5982 XMO, Truck, White Sedan, Rusty Trailer, Tire!)
    // Blue-white Soviet Bus facing West (-X) -> rear plate visible at spawn (+38, 0.2)!
    {
        float bx = 34.5f, bz = 3.2f, bl = 6.2f, bw = 2.35f, bh = 2.75f;
        pushQuad(busRear, {bx+bl*0.5f, 0.4f, bz-bw*0.5f}, {bx+bl*0.5f, 0.4f, bz+bw*0.5f},
                          {bx+bl*0.5f, bh, bz+bw*0.5f},   {bx+bl*0.5f, bh, bz-bw*0.5f},
                          {0,0},{1,0},{1,1},{0,1});
        pushQuad(busSide, {bx-bl*0.5f, 0.4f, bz+bw*0.5f}, {bx+bl*0.5f, 0.4f, bz+bw*0.5f},
                          {bx+bl*0.5f, bh, bz+bw*0.5f},   {bx-bl*0.5f, bh, bz+bw*0.5f},
                          {0,0},{1,0},{1,1},{0,1});
        pushQuad(busSide, {bx+bl*0.5f, 0.4f, bz-bw*0.5f}, {bx-bl*0.5f, 0.4f, bz-bw*0.5f},
                          {bx-bl*0.5f, bh, bz-bw*0.5f},   {bx+bl*0.5f, bh, bz-bw*0.5f},
                          {0,0},{1,0},{1,1},{0,1});
        pushQuad(busSide, {bx-bl*0.5f, 0.4f, bz-bw*0.5f}, {bx-bl*0.5f, 0.4f, bz+bw*0.5f},
                          {bx-bl*0.5f, bh, bz+bw*0.5f},   {bx-bl*0.5f, bh, bz-bw*0.5f},
                          {0,0},{0.5f,0},{0.5f,1},{0,1});
        addBox(whiteCar, {bx-bl*0.5f, bh, bz-bw*0.5f}, {bx+bl*0.5f, bh+0.12f, bz+bw*0.5f}, 0.5f, {0.42f,0.62f,0.78f});
        addBoxCollider(*this, bx, bz, bl*0.5f, bw*0.5f, 0.0f, bh);
    }
    // White sedan parked diagonally at (7.2, 2.6)
    {
        Vec3 c = {7.2f, 0.0f, 2.6f}; float yaw = 0.34f;
        addBox(whiteCar, {c.x-2.05f, 0.32f, c.z-0.88f}, {c.x+2.05f, 0.98f, c.z+0.88f}, 0.6f, {0.9f,0.9f,0.88f}, yaw, c);
        addBox(whiteCar, {c.x-0.95f, 0.98f, c.z-0.78f}, {c.x+0.78f, 1.52f, c.z+0.78f}, 0.6f, {0.72f,0.72f,0.70f}, yaw, c);
        addBoxCollider(*this, c.x, c.z, 1.9f, 1.1f, 0.0f, 1.6f);
    }
    // Rusty GAZ-53 Truck at (33.5, 13.8)
    {
        Vec3 c = {33.5f, 0.0f, 13.8f}; float yaw = -0.66f;
        addBox(rustMetal, {c.x-2.8f, 0.5f, c.z-1.1f}, {c.x+0.6f, 2.0f, c.z+1.1f}, 0.6f, {0.82f,0.78f,0.72f}, yaw, c);
        addBox(whiteCar,  {c.x+0.6f, 0.5f, c.z-1.0f}, {c.x+2.6f, 2.35f, c.z+1.0f}, 0.6f, {0.72f,0.72f,0.70f}, yaw, c);
        addBoxCollider(*this, c.x, c.z, 2.4f, 1.8f, 0.0f, 2.4f);
    }
    // Road tire at (15.5, 2.6) & Tank trailer behind S2 (input_file_6!)
    addCylinder(rustMetal, {15.5f, 0.0f, 2.6f}, 0.5f, 0.5f, 0.34f, 10, {0.16f,0.16f,0.16f});
    addCylinder(rustMetal, {4.5f, 0.65f, 15.8f}, 0.72f, 0.72f, 1.1f, 12, {0.88f,0.72f,0.62f});

    // 8. Utility poles & power cables along north road edge
    for (float px : {-28.0f, -6.0f, 15.5f, 34.0f}) {
        addBox(darkWood, {px-0.14f, 0.0f, -4.4f}, {px+0.14f, 8.2f, -4.12f}, 0.5f, {0.42f,0.34f,0.28f});
        addBox(darkWood, {px-0.9f, 7.6f, -4.32f}, {px+0.9f, 7.76f, -4.20f}, 0.5f, {0.42f,0.34f,0.28f});
    }

    // 9. Trees matching input_file_0, 1, 5!
    struct TreeDef { float x, z, h; bool leafy; };
    TreeDef trees[] = {
        {-18.5f, -18.5f, 11.5f, true},  {0.0f, -20.5f, 13.5f, false},  {17.0f, -10.5f, 12.0f, false},
        {30.5f, -21.0f, 11.0f, true},   {34.5f, -5.0f, 13.5f, false},  {31.5f, 5.5f, 12.0f, false},
        {13.0f, 18.0f, 9.5f, true},     {1.5f, 16.0f, 11.5f, false},   {-14.0f, 24.0f, 11.0f, true},
        {-35.0f, -8.5f, 12.0f, false},  {-42.0f, 15.0f, 11.0f, true},  {-50.0f, 2.0f, 12.5f, false},
        {42.0f, -16.0f, 12.0f, true},   {45.0f, 14.0f, 11.0f, true},   {12.0f, -25.0f, 13.0f, false},
        {-30.0f, -27.0f, 12.5f, true},  {-6.0f, -26.0f, 11.0f, true},  {24.0f, 26.0f, 12.0f, true},
        {3.0f, 27.0f, 10.5f, true},     {-22.0f, 28.0f, 11.5f, false}, {-48.0f, -25.0f, 12.0f, true},
        {46.0f, -3.0f, 11.5f, false}
    };
    for (int i = 0; i < 22; ++i) addTree(*this, trees[i].x, trees[i].z, trees[i].h, trees[i].leafy, i * 1.7f);

    // 10. NPCs placed at exact screenshot spots!
    npcs = {
        {"sidorovich", "Сидорович", "trader",  {-49.0f, -2.8f, -11.5f}, PI*0.5f, true, false, 1.0f, 0.0f},
        {"wolf",       "Волк",      "wolf",    {-0.6f,   0.0f, -10.5f}, -PI*0.5f, false, false, 1.0f, 0.5f},
        {"guard_mask", "Часовой",   "guard",   {4.9f,    0.0f,   7.1f}, PI,       false, false, 1.0f, 1.2f},
        {"guard_n2",   "Толик",     "guard",   {8.8f,    0.0f,  -5.6f}, 0.0f,     false, false, 1.0f, 2.0f},
        {"fire_1",     "Шустрый",   "campfire",{-5.9f,    0.0f,  -6.3f}, 2.4f,     false, false, 1.0f, 0.0f},
        {"fire_2",     "Юрик",      "campfire",{-3.8f,    0.0f,  -7.6f}, -1.5f,    false, false, 1.0f, 1.0f},
        {"patrol",     "Новичок",   "patrol",  {21.0f,   0.0f,  -0.4f}, -PI*0.5f, false, true, -1.0f, 0.0f}
    };

    allBatches = {&terrain, &brick, &plasterPink, &plasterCream, &woodGreen, &concrete,
                  &slateRoof, &fenceWood, &darkWood, &bark, &foliage, &busSide, &busRear,
                  &rustMetal, &whiteCar, &crateWood, &emissive};
    for (auto* b : allBatches) b->upload();

    dynamicNPCBatch.texAlbedo = stalkerMat.texAlbedo;
    dynamicNPCBatch.texNormal = flatNrm;
    dynamicNPCBatch.hasNormal = false;

    // Skybox unit cube
    float skyVerts[] = {
        -1,1,-1,-1,-1,-1,1,-1,-1,1,-1,-1,1,1,-1,-1,1,-1,
        -1,-1,1,-1,-1,-1,-1,1,-1,-1,1,-1,-1,1,1,-1,-1,1,
         1,-1,-1,1,-1,1,1,1,1,1,1,1,1,1,-1,1,-1,-1,
        -1,-1,1,-1,1,1,1,1,1,1,1,1,1,-1,1,-1,-1,1,
        -1,1,-1,1,1,-1,1,1,1,1,1,1,-1,1,1,-1,1,-1,
        -1,-1,-1,-1,-1,1,1,-1,-1,1,-1,-1,-1,-1,1,1,-1,1
    };
    glGenVertexArrays(1, &skyVao);
    glGenBuffers(1, &skyVbo);
    glBindVertexArray(skyVao);
    glBindBuffer(GL_ARRAY_BUFFER, skyVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyVerts), skyVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3*sizeof(float), (void*)0);
    glBindVertexArray(0);
}

void World::updateDynamicNPCs(float time, float dt, const Vec3& playerPos) {
    dynamicNPCBatch.verts.clear();
    for (auto& n : npcs) {
        float phase = n.phase;
        if (n.isPatrol) {
            n.pos.x += n.patrolDir * 1.45f * dt;
            if (n.pos.x < -28.0f) { n.patrolDir = 1.0f; n.yaw = PI*0.5f; }
            if (n.pos.x >  24.0f) { n.patrolDir = -1.0f; n.yaw = -PI*0.5f; }
            phase = time * 6.5f;
        } else if (len3(playerPos - n.pos) < 5.5f && n.role != "campfire") {
            n.yaw = std::atan2(playerPos.x - n.pos.x, playerPos.z - n.pos.z);
        }
        bool isMask = (n.id == "guard_mask" || n.id == "guard_n2");
        bool sitting = (n.role == "campfire");
        addStalkerModel(dynamicNPCBatch, n.pos, n.yaw, isMask, sitting, n.isSidorovich, phase);
    }
    // Glowing artifact Medusa near anomaly #0
    if (!artifactTaken) {
        float bob = 0.25f * std::sin(time * 2.5f);
        addBox(dynamicNPCBatch,
               {artifactPos.x-0.22f, artifactPos.y+bob-0.22f, artifactPos.z-0.22f},
               {artifactPos.x+0.22f, artifactPos.y+bob+0.22f, artifactPos.z+0.22f},
               1.0f, {0.35f,0.95f,1.0f}, time * 1.4f, artifactPos, 2.0f);
    }
    dynamicNPCBatch.upload();
}

void World::destroy() {
    for (auto* b : allBatches) b->destroy();
    dynamicNPCBatch.destroy();
    if (skyVbo) glDeleteBuffers(1, &skyVbo);
    if (skyVao) glDeleteVertexArrays(1, &skyVao);
}