#include "world.h"
#include "assets.h"
#include <cmath>
#include <algorithm>
#include <initializer_list>

static const float PI = 3.14159265f;

void MeshBatch::upload(bool dynamic) {
    if (verts.empty()) { vertCount = 0; return; }
    if (!vao) glGenVertexArrays(1, &vao);
    if (!vbo) glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(WorldVertex)), verts.data(),
                 dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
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

static void addFence(World& w, float x0, float z0, float x1, float z1, float h = 1.68f, bool collide = true) {
    float dx = x1 - x0, dz = z1 - z0;
    float L = std::sqrt(dx * dx + dz * dz);
    if (L < 0.1f) return;
    pushQuad(w.fenceWood, {x0,0,z0}, {x1,0,z1}, {x1,h,z1}, {x0,h,z0}, {0,0}, {L*0.42f,0}, {L*0.42f,1.0f}, {0,1.0f}, {0.95f,0.95f,0.93f});
    int n = std::max(2, (int)(L / 2.6f) + 1);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (n - 1);
        float px = x0 + dx * t, pz = z0 + dz * t;
        addBox(w.concrete, {px-0.085f, 0, pz-0.085f}, {px+0.085f, h+0.14f, pz+0.085f}, 0.5f, {0.9f,0.9f,0.88f});
    }
    if (collide) {
        w.colliders.push_back({std::min(x0,x1)-0.12f, 0.0f, std::min(z0,z1)-0.12f,
                               std::max(x0,x1)+0.12f, h, std::max(z0,z1)+0.12f});
    }
}

static void addWire(MeshBatch& m, Vec3 p0, Vec3 p1, float sag = 0.55f) {
    const int segs = 10;
    for (int i = 0; i < segs; ++i) {
        float t0 = (float)i / segs, t1 = (float)(i+1) / segs;
        Vec3 a = p0 + (p1 - p0) * t0; a.y -= sag * 4.0f * t0 * (1.0f - t0);
        Vec3 b = p0 + (p1 - p0) * t1; b.y -= sag * 4.0f * t1 * (1.0f - t1);
        pushQuad(m, {a.x,a.y-0.025f,a.z}, {b.x,b.y-0.025f,b.z}, {b.x,b.y+0.025f,b.z}, {a.x,a.y+0.025f,a.z},
                 {0,0},{1,0},{1,1},{0,1}, {0.06f,0.06f,0.06f});
    }
}

static void addWheel(World& w, Vec3 c, float radius, float width, float yaw, Vec3 pivot) {
    addBox(w.rustMetal, {c.x-radius, c.y-radius, c.z-width*0.5f},
                        {c.x+radius, c.y+radius, c.z+width*0.5f}, 1.0f, {0.10f,0.10f,0.10f}, yaw, pivot);
    addBox(w.concrete,  {c.x-radius*0.48f, c.y-radius*0.48f, c.z-width*0.53f},
                        {c.x+radius*0.48f, c.y+radius*0.48f, c.z+width*0.53f}, 1.0f, {0.42f,0.40f,0.38f}, yaw, pivot);
}

static void addLadder(MeshBatch& m, Vec3 base, float height, float yaw) {
    addBox(m, {base.x-0.28f, base.y, base.z-0.04f}, {base.x-0.22f, base.y+height, base.z+0.04f}, 0.5f, {0.86f,0.8f,0.74f}, yaw, base);
    addBox(m, {base.x+0.22f, base.y, base.z-0.04f}, {base.x+0.28f, base.y+height, base.z+0.04f}, 0.5f, {0.86f,0.8f,0.74f}, yaw, base);
    int steps = (int)(height / 0.34f);
    for (int i = 1; i <= steps; ++i) {
        float y = base.y + i * 0.34f;
        addBox(m, {base.x-0.25f, y-0.03f, base.z-0.03f}, {base.x+0.25f, y+0.03f, base.z+0.03f}, 0.5f, {0.9f,0.84f,0.78f}, yaw, base);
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
    for (int i = 0; i < segs; ++i) {
        float a0 = 2*PI*i/segs, a1 = 2*PI*(i+1)/segs;
        Vec3 c = {base.x, base.y+h, base.z};
        Vec3 t0 = {base.x+std::cos(a0)*rTop, base.y+h, base.z+std::sin(a0)*rTop};
        Vec3 t1 = {base.x+std::cos(a1)*rTop, base.y+h, base.z+std::sin(a1)*rTop};
        pushTri(m, c, t0, t1, {0,1,0}, {0.5f,0.5f},
                {0.5f+0.5f*std::cos(a0),0.5f+0.5f*std::sin(a0)},
                {0.5f+0.5f*std::cos(a1),0.5f+0.5f*std::sin(a1)}, col);
    }
}

static void addWindow(World& w, Vec3 c, bool alongZ) {
    float hw = 0.72f, hh = 0.62f;
    if (!alongZ) {
        addBox(w.darkWood, {c.x-hw, c.y-hh, c.z-0.06f}, {c.x+hw, c.y+hh, c.z+0.06f}, 1.0f, {0.07f,0.08f,0.09f});
        addBox(w.concrete, {c.x-hw-0.14f, c.y-hh-0.10f, c.z-0.14f}, {c.x+hw+0.14f, c.y-hh, c.z+0.14f}, 0.8f);
        // Frame + cross mullions
        addBox(w.darkWood, {c.x-0.04f, c.y-hh, c.z-0.09f}, {c.x+0.04f, c.y+hh, c.z+0.09f}, 1.0f, {0.58f,0.54f,0.48f});
        addBox(w.darkWood, {c.x-hw, c.y+0.08f, c.z-0.09f}, {c.x+hw, c.y+0.16f, c.z+0.09f}, 1.0f, {0.58f,0.54f,0.48f});
        addBox(w.darkWood, {c.x-hw-0.06f, c.y+hh, c.z-0.10f}, {c.x+hw+0.06f, c.y+hh+0.10f, c.z+0.10f}, 1.0f, {0.42f,0.38f,0.32f});
    } else {
        addBox(w.darkWood, {c.x-0.06f, c.y-hh, c.z-hw}, {c.x+0.06f, c.y+hh, c.z+hw}, 1.0f, {0.07f,0.08f,0.09f});
        addBox(w.concrete, {c.x-0.14f, c.y-hh-0.10f, c.z-hw-0.14f}, {c.x+0.14f, c.y-hh, c.z+hw+0.14f}, 0.8f);
        addBox(w.darkWood, {c.x-0.09f, c.y-hh, c.z-0.04f}, {c.x+0.09f, c.y+hh, c.z+0.04f}, 1.0f, {0.58f,0.54f,0.48f});
        addBox(w.darkWood, {c.x-0.09f, c.y+0.08f, c.z-hw}, {c.x+0.09f, c.y+0.16f, c.z+hw}, 1.0f, {0.58f,0.54f,0.48f});
    }
}

static void addHouse(World& w, MeshBatch& wallBatch, float cx, float cz, float wx, float dz,
                     float wallH, float ridgeH, bool ridgeAlongX, int roofState,
                     int porchType = 0 /*0=none, 1=pergola N2, 2=veranda N3*/) {
    addBox(w.concrete, {cx-wx*0.5f-0.14f, -0.35f, cz-dz*0.5f-0.14f},
                       {cx+wx*0.5f+0.14f, 0.48f, cz+dz*0.5f+0.14f}, 0.4f);
    addBox(wallBatch, {cx-wx*0.5f, 0.48f, cz-dz*0.5f},
                      {cx+wx*0.5f, wallH, cz+dz*0.5f}, 0.35f);
    addBoxCollider(w, cx, cz, wx*0.5f + 0.14f, dz*0.5f + 0.14f, 0.0f, wallH);

    addBox(w.darkWood, {cx-wx*0.44f, wallH-0.25f, cz-dz*0.44f},
                       {cx+wx*0.44f, wallH+0.12f, cz+dz*0.44f}, 0.5f, {0.28f,0.24f,0.20f});
    // Chimney with cap
    addBox(w.brick, {cx-0.6f, wallH, cz-0.48f}, {cx+0.25f, wallH+ridgeH+0.95f, cz+0.35f}, 0.6f);
    addBox(w.concrete, {cx-0.72f, wallH+ridgeH+0.95f, cz-0.58f}, {cx+0.37f, wallH+ridgeH+1.10f, cz+0.46f}, 0.6f);

    float ov = 0.48f;
    float eaveY = wallH - 0.14f;
    float topY = wallH + ridgeH;

    if (ridgeAlongX) {
        Vec3 wl = {cx-wx*0.5f, wallH, cz+dz*0.5f}, wr = {cx-wx*0.5f, wallH, cz-dz*0.5f}, wt = {cx-wx*0.5f, topY, cz};
        Vec3 el = {cx+wx*0.5f, wallH, cz-dz*0.5f}, er = {cx+wx*0.5f, wallH, cz+dz*0.5f}, et = {cx+wx*0.5f, topY, cz};
        pushTri(w.darkWood, wl, wt, wr, {-1,0,0}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        pushTri(w.darkWood, el, et, er, {1,0,0}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        // Attic vent windows on gables
        addBox(w.darkWood, {cx-wx*0.5f-0.06f, wallH+0.55f, cz-0.42f}, {cx-wx*0.5f+0.04f, wallH+1.35f, cz+0.42f}, 1.0f, {0.06f,0.06f,0.06f});
        addBox(w.darkWood, {cx+wx*0.5f-0.04f, wallH+0.55f, cz-0.42f}, {cx+wx*0.5f+0.06f, wallH+1.35f, cz+0.42f}, 1.0f, {0.06f,0.06f,0.06f});
        // Ridge cap beam
        addBox(w.rustMetal, {cx-wx*0.5f-ov, topY+0.02f, cz-0.11f}, {cx+wx*0.5f+ov, topY+0.14f, cz+0.11f}, 0.5f, {0.42f,0.38f,0.36f});
        int nr = std::max(6, (int)(wx / 1.05f));
        for (int i = 0; i <= nr; ++i) {
            float rx = cx - wx*0.5f + (wx * i) / nr;
            Vec3 rN = {rx, eaveY, cz-dz*0.5f-ov}, rS = {rx, eaveY, cz+dz*0.5f+ov}, rT = {rx, topY, cz};
            pushQuad(w.darkWood, {rN.x-0.055f,rN.y,rN.z}, {rN.x+0.055f,rN.y,rN.z}, {rT.x+0.055f,rT.y,rT.z}, {rT.x-0.055f,rT.y,rT.z}, {0,0},{1,0},{1,3},{0,3}, {0.72f,0.62f,0.52f});
            pushQuad(w.darkWood, {rT.x-0.055f,rT.y,rT.z}, {rT.x+0.055f,rT.y,rT.z}, {rS.x+0.055f,rS.y,rS.z}, {rS.x-0.055f,rS.y,rS.z}, {0,0},{1,0},{1,3},{0,3}, {0.72f,0.62f,0.52f});
        }
        for (int k = 1; k <= 3; ++k) {
            float f = k / 4.0f;
            float py = topY + (eaveY - topY) * f;
            float pzN = cz - (dz*0.5f+ov) * f, pzS = cz + (dz*0.5f+ov) * f;
            addBox(w.darkWood, {cx-wx*0.5f-ov, py-0.04f, pzN-0.04f}, {cx+wx*0.5f+ov, py+0.04f, pzN+0.04f});
            addBox(w.darkWood, {cx-wx*0.5f-ov, py-0.04f, pzS-0.04f}, {cx+wx*0.5f+ov, py+0.04f, pzS+0.04f});
        }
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
                    pushQuad(w.slateRoof, {x0, topY+0.06f, cz}, {x1, topY+0.06f, cz},
                                          {x1, eaveY+0.06f, zs}, {x0, eaveY+0.06f, zs},
                                          {0,0}, {1.2f,0}, {1.2f,2.0f}, {0,2.0f});
                }
            }
        }
        addWindow(w, {cx - wx*0.25f, 1.98f, cz + dz*0.5f}, false);
        addWindow(w, {cx - wx*0.25f, 1.98f, cz - dz*0.5f}, false);
        addWindow(w, {cx + wx*0.25f, 1.98f, cz - dz*0.5f}, false);
        if (porchType == 0) addWindow(w, {cx + wx*0.25f, 1.98f, cz + dz*0.5f}, false);
    } else {
        Vec3 nl = {cx-wx*0.5f, wallH, cz-dz*0.5f}, nr = {cx+wx*0.5f, wallH, cz-dz*0.5f}, nt = {cx, topY, cz-dz*0.5f};
        Vec3 sl = {cx+wx*0.5f, wallH, cz+dz*0.5f}, sr = {cx-wx*0.5f, wallH, cz+dz*0.5f}, st = {cx, topY, cz+dz*0.5f};
        pushTri(w.darkWood, nl, nt, nr, {0,0,-1}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        pushTri(w.darkWood, sl, st, sr, {0,0,1}, {0,0},{0.5f,1},{1,0}, {0.82f,0.8f,0.75f});
        addBox(w.rustMetal, {cx-0.11f, topY+0.02f, cz-dz*0.5f-ov}, {cx+0.11f, topY+0.14f, cz+dz*0.5f+ov}, 0.5f, {0.42f,0.38f,0.36f});
        int nz = 7;
        for (int iz = 0; iz < nz; ++iz) {
            float z0 = cz - dz*0.5f - ov + (dz + 2*ov) * iz / nz;
            float z1 = cz - dz*0.5f - ov + (dz + 2*ov) * (iz+1) / nz;
            for (int side = 0; side < 2; ++side) {
                float xs = (side == 0) ? (cx - wx*0.5f - ov) : (cx + wx*0.5f + ov);
                bool hole = (roofState == 1 && iz == 5 && side == 1);
                if (!hole) {
                    pushQuad(w.slateRoof, {cx, topY+0.06f, z0}, {cx, topY+0.06f, z1},
                                          {xs, eaveY+0.06f, z1}, {xs, eaveY+0.06f, z0},
                                          {0,0},{1.2f,0},{1.2f,2.0f},{0,2.0f});
                }
            }
        }
        addWindow(w, {cx - wx*0.5f, 1.98f, cz - dz*0.24f}, true);
        addWindow(w, {cx + wx*0.5f, 1.98f, cz + dz*0.22f}, true);
    }

    if (porchType == 1) {
        // N2 Wolf's brick house concrete porch + wooden pergola (input_file_7.jpeg!)
        float pz = cz + dz*0.5f;
        addBox(w.concrete, {cx+1.1f, 0.0f, pz}, {cx+3.4f, 0.74f, pz+1.82f}, 0.6f);
        addBox(w.concrete, {cx+1.5f, 0.0f, pz+1.82f}, {cx+3.0f, 0.36f, pz+2.42f}, 0.6f);
        addBox(w.darkWood, {cx+1.45f, 0.74f, pz-0.02f}, {cx+2.95f, 2.92f, pz+0.08f}, 0.6f, {0.10f,0.09f,0.08f});
        for (int s = 0; s < 7; ++s) {
            float sx = cx + 1.0f + s * 0.42f;
            pushQuad(w.darkWood, {sx-0.05f, 3.12f, pz}, {sx+0.05f, 3.12f, pz},
                                 {sx+0.05f, 2.58f, pz+1.95f}, {sx-0.05f, 2.58f, pz+1.95f},
                                 {0,0},{0.2f,0},{0.2f,1.5f},{0,1.5f}, {0.32f,0.27f,0.22f});
        }
        addBox(w.darkWood, {cx+1.0f, 2.54f, pz+1.88f}, {cx+3.6f, 2.66f, pz+1.98f});
    } else if (porchType == 2) {
        // N3 green-blue house front veranda (input_file_5.jpeg right side!)
        float pz = cz + dz*0.5f;
        addBox(w.concrete, {cx-1.6f, 0.0f, pz}, {cx+2.4f, 0.45f, pz+2.2f}, 0.5f);
        addBox(w.woodGreen, {cx-1.6f, 0.45f, pz}, {cx+2.4f, 2.75f, pz+2.1f}, 0.45f);
        pushQuad(w.slateRoof, {cx-1.9f, 3.2f, pz}, {cx+2.7f, 3.2f, pz},
                              {cx+2.7f, 2.65f, pz+2.5f}, {cx-1.9f, 2.65f, pz+2.5f}, {0,0},{1.5f,0},{1.5f,1.5f},{0,1.5f});
        addWindow(w, {cx-0.3f, 1.85f, pz+2.1f}, false);
        addWindow(w, {cx+1.4f, 1.85f, pz+2.1f}, false);
        addBoxCollider(w, cx+0.4f, pz+1.05f, 2.0f, 1.15f, 0.0f, 2.8f);
    }
}

static void addTree(World& w, float x, float z, float h, bool leafy, float seed) {
    float r = 0.28f + 0.08f * std::sin(seed);
    addCylinder(w.bark, {x, 0, z}, r*1.35f, r*0.48f, h*0.65f, 8);
    addBoxCollider(w, x, z, r*1.15f, r*1.15f, 0.0f, h*0.5f);
    for (int i = 0; i < 6; ++i) {
        float a = seed + i * (2*PI/6.0f);
        float by = h * (0.35f + 0.08f * i);
        float bx = x + std::cos(a) * (1.85f + 0.55f * std::sin(seed + i));
        float bz = z + std::sin(a) * (1.85f + 0.55f * std::sin(seed + i));
        Vec3 b0 = {x, by, z}, b1 = {bx, by + h*0.28f, bz};
        pushQuad(w.bark, {b0.x-0.09f,b0.y,b0.z}, {b0.x+0.09f,b0.y,b0.z}, {b1.x+0.03f,b1.y,b1.z}, {b1.x-0.03f,b1.y,b1.z}, {0,0},{0.5f,0},{0.5f,2},{0,2});
        float cardSz = leafy ? (2.8f + 0.6f * std::cos(seed+i)) : (1.8f + 0.4f * std::cos(seed+i));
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
        float topSz = 4.4f;
        Vec3 tc = {x, h * 0.86f, z};
        for (int c = 0; c < 3; ++c) {
            float ca = seed + c * PI / 3.0f;
            float dx = std::cos(ca)*topSz*0.5f, dz = std::sin(ca)*topSz*0.5f;
            pushQuad(w.foliage, {tc.x-dx, tc.y-topSz*0.4f, tc.z-dz}, {tc.x+dx, tc.y-topSz*0.4f, tc.z+dz},
                                {tc.x+dx, tc.y+topSz*0.6f, tc.z+dz}, {tc.x-dx, tc.y+topSz*0.6f, tc.z-dz},
                                {0,0},{1,0},{1,1},{0,1}, {0.9f,0.9f,0.85f}, 1.0f);
        }
    }
}

static void addBush(MeshBatch& m, float x, float z, float sz, float seed) {
    Vec3 tint = {0.65f, 0.52f, 0.36f};
    for (int i = 0; i < 3; ++i) {
        float a = seed + i * PI / 3.0f;
        float dx = std::cos(a) * sz * 0.5f, dz = std::sin(a) * sz * 0.5f;
        pushQuad(m, {x-dx, 0.0f, z-dz}, {x+dx, 0.0f, z+dz}, {x+dx, sz*0.9f, z+dz}, {x-dx, sz*0.9f, z-dz},
                 {0,0},{1,0},{1,1},{0,1}, tint, 1.0f);
    }
}

static void addStalkerModel(MeshBatch& m, Vec3 pos, float yaw, bool mask, bool sitting, bool fatTrader, float armPhase) {
    float hScale = fatTrader ? 0.92f : 1.0f;
    float wScale = fatTrader ? 1.50f : 1.0f;
    float hipY = sitting ? 0.42f : 0.88f;
    Vec3 bodyCol = fatTrader ? Vec3{0.96f, 0.90f, 0.82f} : Vec3{0.88f, 0.90f, 0.80f};
    if (!sitting) {
        float sw = std::sin(armPhase) * 0.14f;
        addBox(m, {pos.x-0.19f, 0.14f, pos.z-0.10f+sw}, {pos.x-0.04f, hipY, pos.z+0.10f+sw}, 1.0f, bodyCol, yaw, pos);
        addBox(m, {pos.x+0.04f, 0.14f, pos.z-0.10f-sw}, {pos.x+0.19f, hipY, pos.z+0.10f-sw}, 1.0f, bodyCol, yaw, pos);
        // Boots
        addBox(m, {pos.x-0.20f, 0.0f, pos.z-0.11f+sw}, {pos.x-0.03f, 0.18f, pos.z+0.16f+sw}, 1.0f, {0.14f,0.12f,0.10f}, yaw, pos);
        addBox(m, {pos.x+0.03f, 0.0f, pos.z-0.11f-sw}, {pos.x+0.20f, 0.18f, pos.z+0.16f-sw}, 1.0f, {0.14f,0.12f,0.10f}, yaw, pos);
    } else {
        addBox(m, {pos.x-0.22f, 0.0f, pos.z+0.08f}, {pos.x-0.04f, 0.48f, pos.z+0.44f}, 1.0f, bodyCol, yaw, pos);
        addBox(m, {pos.x+0.04f, 0.0f, pos.z+0.08f}, {pos.x+0.22f, 0.48f, pos.z+0.44f}, 1.0f, bodyCol, yaw, pos);
    }
    // Torso + chest armor plate + backpack
    addBox(m, {pos.x-0.24f*wScale, hipY, pos.z-0.15f*wScale},
              {pos.x+0.24f*wScale, hipY+0.62f*hScale, pos.z+0.15f*wScale}, 1.0f, bodyCol, yaw, pos);
    if (!fatTrader) {
        addBox(m, {pos.x-0.21f, hipY+0.16f, pos.z+0.14f}, {pos.x+0.21f, hipY+0.54f, pos.z+0.21f}, 1.0f, {0.58f,0.56f,0.44f}, yaw, pos);
        addBox(m, {pos.x-0.20f, hipY+0.10f, pos.z-0.31f}, {pos.x+0.20f, hipY+0.56f, pos.z-0.15f}, 1.0f, {0.42f,0.38f,0.30f}, yaw, pos);
    }
    // Arms
    float aOff = std::sin(armPhase) * 0.04f;
    addBox(m, {pos.x-0.35f*wScale, hipY+0.14f+aOff, pos.z-0.08f},
              {pos.x-0.23f*wScale, hipY+0.58f*hScale, pos.z+0.12f}, 1.0f, bodyCol, yaw, pos);
    addBox(m, {pos.x+0.23f*wScale, hipY+0.14f-aOff, pos.z-0.08f},
              {pos.x+0.35f*wScale, hipY+0.58f*hScale, pos.z+0.12f}, 1.0f, bodyCol, yaw, pos);
    // Head + hood + gas mask respirator
    Vec3 skinCol = mask ? Vec3{0.62f, 0.58f, 0.48f} : Vec3{0.78f, 0.56f, 0.44f};
    addBox(m, {pos.x-0.13f, hipY+0.62f*hScale, pos.z-0.13f},
              {pos.x+0.13f, hipY+0.88f*hScale, pos.z+0.13f}, 1.0f, skinCol, yaw, pos);
    if (!fatTrader) {
        addBox(m, {pos.x-0.155f, hipY+0.64f*hScale, pos.z-0.155f},
                  {pos.x+0.155f, hipY+0.92f*hScale, pos.z+0.06f}, 1.0f, bodyCol, yaw, pos);
    } else {
        // Sidorovich hair ring / ears
        addBox(m, {pos.x-0.14f, hipY+0.78f*hScale, pos.z-0.14f},
                  {pos.x+0.14f, hipY+0.86f*hScale, pos.z+0.02f}, 1.0f, {0.36f,0.32f,0.28f}, yaw, pos);
    }
    if (mask) {
        addBox(m, {pos.x-0.06f, hipY+0.64f, pos.z+0.12f}, {pos.x+0.06f, hipY+0.74f, pos.z+0.25f}, 1.0f, {0.22f,0.22f,0.22f}, yaw, pos);
        addBox(m, {pos.x-0.04f, hipY+0.57f, pos.z+0.18f}, {pos.x+0.04f, hipY+0.66f, pos.z+0.26f}, 1.0f, {0.28f,0.32f,0.26f}, yaw, pos);
        addBox(m, {pos.x-0.10f, hipY+0.75f, pos.z+0.13f}, {pos.x-0.02f, hipY+0.82f, pos.z+0.16f}, 1.0f, {0.06f,0.06f,0.06f}, yaw, pos);
        addBox(m, {pos.x+0.02f, hipY+0.75f, pos.z+0.13f}, {pos.x+0.10f, hipY+0.82f, pos.z+0.16f}, 1.0f, {0.06f,0.06f,0.06f}, yaw, pos);
    }
    if (!fatTrader && !sitting) {
        addBox(m, {pos.x-0.08f, hipY+0.27f, pos.z+0.17f}, {pos.x+0.46f, hipY+0.35f, pos.z+0.24f}, 1.0f, {0.13f,0.13f,0.13f}, yaw, pos);
        addBox(m, {pos.x+0.16f, hipY+0.14f, pos.z+0.19f}, {pos.x+0.22f, hipY+0.28f, pos.z+0.23f}, 1.0f, {0.12f,0.12f,0.12f}, yaw, pos);
    }
}

float World::getTerrainHeight(float x, float z) const {
    if (x < -40.5f && x > -56.0f && z > -15.5f && z < -7.5f) {
        if (x > -45.5f) {
            float t = (-40.5f - x) / 5.0f;
            return -2.8f * std::clamp(t, 0.0f, 1.0f);
        }
        return -2.8f;
    }
    float dEdge = std::max({std::fabs(x) - 42.0f, std::fabs(z) - 27.0f, 0.0f});
    float h = 0.0f;
    if (dEdge > 0.0f) {
        h = (dEdge * 0.24f) + 1.15f * std::sin(x * 0.075f) * std::cos(z * 0.085f) * std::min(1.0f, dEdge / 14.0f);
        if (h > 14.0f) h = 14.0f;
    }
    float bx = x + 50.5f, bz = z + 11.5f;
    float bd = std::sqrt(bx*bx + bz*bz);
    if (bd < 11.0f && !(x > -45.5f && z > -14.2f && z < -8.8f)) {
        h = std::max(h, 2.2f * std::cos(bd / 11.0f * PI * 0.5f));
    }
    return h;
}

void World::build() {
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
    barrelWood.texAlbedo   = loadTextureTGA("gamedata/textures/prop/prop_barrel.tga");
    barrelWood.texNormal   = flatNrm;
    steelDoor.texAlbedo    = loadTextureTGA("gamedata/textures/prop/prop_steel_door.tga", true);
    steelDoor.texNormal    = flatNrm;
    stalkerMat.texAlbedo   = loadTextureTGA("gamedata/textures/act/act_stalker.tga");
    stalkerMat.texNormal   = flatNrm;
    sidorovichMat.texAlbedo= loadTextureTGA("gamedata/textures/act/act_sidorovich.tga");
    sidorovichMat.texNormal= flatNrm;
    emissive.texAlbedo     = createSolidTexture(255,255,255,255);
    emissive.texNormal     = flatNrm;
    emissive.hasNormal     = false;
    emissive.castsShadow   = false;

    const int NX = 88, NZ = 70;
    for (int iz = 0; iz < NZ; ++iz) {
        for (int ix = 0; ix < NX; ++ix) {
            float x0 = -88.0f + ix * 2.0f, x1 = x0 + 2.0f;
            float z0 = -70.0f + iz * 2.0f, z1 = z0 + 2.0f;
            auto makeV = [&](float x, float z) -> WorldVertex {
                float y = getTerrainHeight(x, z);
                if (x < -45.5f && x > -55.0f && z > -15.0f && z < -8.0f) y = -2.8f;
                float hx = getTerrainHeight(x+0.5f, z) - getTerrainHeight(x-0.5f, z);
                float hz = getTerrainHeight(x, z+0.5f) - getTerrainHeight(x, z-0.5f);
                Vec3 n = norm3({-hx, 1.0f, -hz});
                float road = 1.0f - std::clamp((std::fabs(z) - 2.9f) / 1.9f, 0.0f, 1.0f);
                if (x < -46.0f) road = 0.0f;
                if (x < -38.0f && x > -46.0f && z < -1.0f && z > -13.0f) road = std::max(road, 0.72f);
                float dark = (x > -24 && x < 24 && std::fabs(z) < 2.2f) ? 0.35f : 0.0f;
                return {x,y,z, n.x,n.y,n.z, x*0.24f,z*0.24f, road, dark, 0.0f, 3.0f};
            };
            WorldVertex a = makeV(x0,z0), b = makeV(x0,z1), c = makeV(x1,z1), d = makeV(x1,z0);
            terrain.verts.push_back(a); terrain.verts.push_back(b); terrain.verts.push_back(c);
            terrain.verts.push_back(a); terrain.verts.push_back(c); terrain.verts.push_back(d);
        }
    }

    // 7 EXACT HOUSES from input_file_1.jpeg
    addHouse(*this, plasterCream, -18.3f, -11.8f, 9.6f, 7.6f, 3.3f, 2.2f, true, 2, 0);
    addHouse(*this, brick,          6.6f, -11.4f, 10.6f, 7.4f, 3.6f, 2.5f, true, 1, 1); // N2 pergola porch!
    pushQuad(plasterCream, {1.26f,0.45f,-15.1f}, {1.26f,0.45f,-7.7f}, {1.26f,3.6f,-7.7f}, {1.26f,3.6f,-15.1f}, {0,0},{2,0},{2,1.2f},{0,1.2f});
    addLadder(darkWood, {1.20f, 0.0f, -10.8f}, 3.9f, PI * 0.5f);
    addCylinder(barrelWood, {0.35f, 0.0f, -8.8f}, 0.42f, 0.42f, 0.96f, 14);
    addBox(crateWood, {-0.15f, 0.0f, -10.2f}, {0.55f, 0.58f, -9.5f}, 1.4f);

    addHouse(*this, woodGreen,     24.5f, -11.5f, 10.8f, 7.6f, 3.3f, 2.3f, true, 0, 2); // N3 green veranda!
    addHouse(*this, plasterCream, -34.0f,   5.4f, 9.2f, 7.2f, 3.2f, 2.2f, true, 2, 0);
    addHouse(*this, plasterCream, -20.2f,  14.6f, 7.4f, 12.2f, 3.4f, 2.3f, false, 1, 0);
    addHouse(*this, plasterPink,   -0.3f,  11.6f, 9.4f, 7.8f, 3.4f, 2.3f, true, 2, 0);  // S2 PINK ruined house!
    // Exact S2 pink wall props (input_file_2.jpeg!)
    addLadder(darkWood, {1.6f, 0.0f, 7.55f}, 3.8f, 0.0f);
    addBox(crateWood, {2.85f, 0.0f, 6.95f}, {3.55f, 0.55f, 7.6f}, 1.4f);
    addCylinder(barrelWood, {3.85f, 0.0f, 6.2f}, 0.44f, 0.44f, 0.98f, 14);
    addCylinder(emissive, {3.85f, 0.98f, 6.2f}, 0.045f, 0.045f, 0.15f, 8, {0.35f,0.75f,0.48f});
    // Pyramid stack of 9 logs (input_file_2.jpeg!)
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 4 - row; ++k) {
            float lz = 6.35f + k * 0.28f + row * 0.14f;
            float ly = row * 0.24f;
            addBox(darkWood, {5.5f, ly, lz}, {7.3f, ly + 0.22f, lz + 0.24f}, 0.8f, {0.72f,0.66f,0.58f});
        }
    }
    addHouse(*this, plasterCream,  20.0f,  11.5f, 9.8f, 7.6f, 3.3f, 2.3f, true, 1, 0);

    // Brick cellar next to N2 (input_file_4.jpeg!)
    addBox(brick, {-4.0f, 0.0f, -15.6f}, {-3.35f, 2.4f, -11.9f}, 0.6f);
    addBox(brick, {-1.45f, 0.0f, -15.6f}, {-0.8f, 2.4f, -11.9f}, 0.6f);
    addBox(brick, {-4.0f, 0.0f, -15.8f}, {-0.8f, 2.5f, -15.2f}, 0.6f);
    addBox(slateRoof, {-4.2f, 2.38f, -15.9f}, {-0.6f, 2.55f, -11.7f}, 0.6f);
    addBox(darkWood, {-3.35f, 0.0f, -15.2f}, {-1.45f, 2.15f, -13.0f}, 0.6f, {0.06f,0.06f,0.06f});
    addBoxCollider(*this, -2.4f, -13.8f, 1.6f, 1.9f);

    // Outhouse & stash crate
    addBox(woodGreen, {-10.6f, 0.0f, -10.0f}, {-9.2f, 2.2f, -8.4f}, 0.7f, {0.75f,0.7f,0.62f});
    addBox(slateRoof, {-10.8f, 2.2f, -10.2f}, {-9.0f, 2.38f, -8.2f}, 0.7f);
    addBox(crateWood, {-10.8f, 0.0f, -7.5f}, {-10.1f, 0.55f, -6.8f}, 1.5f);

    // Campfire ring (-5.2, -7.6)
    for (int i = 0; i < 10; ++i) {
        float a = 2*PI*i/10.0f;
        float sx = campfirePos.x + std::cos(a)*0.65f, sz = campfirePos.z + std::sin(a)*0.65f;
        addBox(concrete, {sx-0.14f,0,sz-0.14f}, {sx+0.14f,0.22f,sz+0.14f}, 1.0f, {0.35f,0.34f,0.32f});
    }
    addBox(darkWood, {campfirePos.x-1.6f,0,campfirePos.z+1.3f}, {campfirePos.x+0.2f,0.38f,campfirePos.z+1.7f}, 0.6f);
    addBox(darkWood, {campfirePos.x+1.3f,0,campfirePos.z-0.8f}, {campfirePos.x+1.7f,0.38f,campfirePos.z+1.0f}, 0.6f);
    // Crossed charred logs inside fire
    addBox(darkWood, {campfirePos.x-0.4f,0.05f,campfirePos.z-0.08f}, {campfirePos.x+0.4f,0.22f,campfirePos.z+0.08f}, 1.0f, {0.14f,0.10f,0.08f}, 0.4f, campfirePos);
    addBox(darkWood, {campfirePos.x-0.08f,0.05f,campfirePos.z-0.4f}, {campfirePos.x+0.08f,0.22f,campfirePos.z+0.4f}, 1.0f, {0.14f,0.10f,0.08f}, 0.4f, campfirePos);

    // Sidorovich detailed underground bunker
    addBox(concrete, {-54.5f, -3.1f, -15.5f}, {-45.0f, -2.75f, -7.5f}, 0.35f);
    addBox(concrete, {-54.5f, -0.05f, -15.5f}, {-45.0f, 0.38f, -7.5f}, 0.35f);
    addBox(concrete, {-54.8f, -2.8f, -15.5f}, {-54.2f, 0.38f, -7.5f}, 0.35f);
    addBox(concrete, {-54.5f, -2.8f, -15.8f}, {-45.0f, 0.38f, -15.2f}, 0.35f);
    addBox(concrete, {-54.5f, -2.8f, -7.8f}, {-45.0f, 0.38f, -7.2f}, 0.35f);
    addBox(concrete, {-45.5f, -2.8f, -15.5f}, {-44.8f, 0.38f, -12.9f}, 0.4f);
    addBox(concrete, {-45.5f, -2.8f, -10.1f}, {-44.8f, 0.38f, -7.5f}, 0.4f);
    addBox(concrete, {-45.5f, -0.6f, -12.9f}, {-44.8f, 0.38f, -10.1f}, 0.4f);
    addBox(concrete, {-45.0f, -2.8f, -13.2f}, {-40.4f, 0.8f, -12.8f}, 0.4f);
    addBox(concrete, {-45.0f, -2.8f, -10.2f}, {-40.4f, 0.8f, -9.8f}, 0.4f);
    // Open heavy green steel blast door!
    pushQuad(steelDoor, {-45.5f,-2.75f,-10.2f}, {-46.8f,-2.75f,-9.4f}, {-46.8f,-0.55f,-9.4f}, {-45.5f,-0.55f,-10.2f},
             {0,0},{1,0},{1,1},{0,1});
    // Overhead ventilation pipe
    addBox(rustMetal, {-54.2f, -0.35f, -14.8f}, {-45.4f, -0.05f, -14.3f}, 0.6f, {0.42f,0.44f,0.42f});
    // Counter desk + Soviet radio with glowing green dial + lamp!
    addBox(darkWood, {-48.4f, -2.8f, -14.8f}, {-47.6f, -1.65f, -8.2f}, 0.6f, {0.68f,0.60f,0.48f});
    addBox(rustMetal, {-48.3f, -1.65f, -9.8f}, {-47.8f, -1.25f, -8.9f}, 1.0f, {0.26f,0.28f,0.24f});
    addBox(emissive, {-47.80f, -1.52f, -9.55f}, {-47.76f, -1.42f, -9.15f}, 1.0f, {0.25f,0.95f,0.45f}, 0, {0,0,0}, 2.0f);
    // Shelves & crates behind Sidorovich
    addBox(crateWood, {-53.2f, -2.8f, -14.6f}, {-52.1f, -0.8f, -13.4f}, 1.0f);
    addBox(crateWood, {-53.2f, -2.8f, -9.6f}, {-52.1f, -0.8f, -8.4f}, 1.0f);
    addBox(barrelWood, {-52.8f, -2.8f, -12.8f}, {-51.9f, -1.6f, -11.9f}, 1.0f);
    addBox(emissive, {-49.4f, -0.55f, -11.7f}, {-49.0f, -0.35f, -11.3f}, 1.0f, {1.0f,0.88f,0.55f}, 0, {-49.2f,-0.45f,-11.5f}, 2.0f);
    addBoxCollider(*this, -54.5f, -11.5f, 0.4f, 4.2f, -3.5f, 1.0f);
    addBoxCollider(*this, -49.8f, -15.5f, 4.8f, 0.4f, -3.5f, 1.0f);
    addBoxCollider(*this, -49.8f, -7.5f, 4.8f, 0.4f, -3.5f, 1.0f);
    addBoxCollider(*this, -48.0f, -11.5f, 0.45f, 3.3f, -3.0f, -1.6f);
    addBoxCollider(*this, -42.7f, -13.0f, 2.3f, 0.3f, -3.0f, 1.0f);
    addBoxCollider(*this, -42.7f, -10.0f, 2.3f, 0.3f, -3.0f, 1.0f);

    // Fences
    addFence(*this, -26.0f, -20.0f, 32.0f, -20.0f);
    addFence(*this, -26.0f, -20.0f, -26.0f, -4.2f);
    addFence(*this,  -5.8f, -20.0f,  -5.8f, -4.2f);
    addFence(*this,  15.8f, -20.0f,  15.8f, -4.2f);
    addFence(*this,  32.0f, -20.0f,  32.0f, -4.2f);
    addFence(*this, -26.0f, -4.2f, -11.0f, -4.2f);
    addFence(*this,  -8.0f, -4.2f,   1.8f, -4.2f);
    addFence(*this,   4.8f, -4.2f,  14.8f, -4.2f);
    addFence(*this,  16.2f, -4.2f,  23.5f, -4.2f);
    addFence(*this,  26.5f, -4.2f,  32.0f, -4.2f);
    addFence(*this, -26.0f,  22.5f,  29.0f,  22.5f);
    addFence(*this, -26.0f,   4.4f, -26.0f,  22.5f);
    addFence(*this, -12.0f,   4.4f, -12.0f,  22.5f);
    addFence(*this,   8.5f,   4.4f,   8.5f,  22.5f);
    addFence(*this,  29.0f,   4.4f,  29.0f,  22.5f);
    addFence(*this, -26.0f,   4.4f, -14.5f,   4.4f);
    addFence(*this, -11.8f,   4.4f,  -4.0f,   4.4f);
    addFence(*this,  -1.0f,   4.4f,   9.8f,   4.4f);
    addFence(*this,  12.6f,   4.4f,  29.0f,   4.4f);

    // Blue-white Soviet Bus 5982 XMO with wheels & bumpers
    {
        float bx = 34.5f, bz = 3.2f, bl = 6.2f, bw = 2.35f, bh = 2.75f;
        pushQuad(busRear, {bx+bl*0.5f, 0.42f, bz-bw*0.5f}, {bx+bl*0.5f, 0.42f, bz+bw*0.5f},
                          {bx+bl*0.5f, bh, bz+bw*0.5f},    {bx+bl*0.5f, bh, bz-bw*0.5f},
                          {1,0},{0,0},{0,1},{1,1});
        pushQuad(busSide, {bx-bl*0.5f, 0.42f, bz+bw*0.5f}, {bx+bl*0.5f, 0.42f, bz+bw*0.5f},
                          {bx+bl*0.5f, bh, bz+bw*0.5f},    {bx-bl*0.5f, bh, bz+bw*0.5f},
                          {0,0},{1,0},{1,1},{0,1});
        pushQuad(busSide, {bx+bl*0.5f, 0.42f, bz-bw*0.5f}, {bx-bl*0.5f, 0.42f, bz-bw*0.5f},
                          {bx-bl*0.5f, bh, bz-bw*0.5f},    {bx+bl*0.5f, bh, bz-bw*0.5f},
                          {0,0},{1,0},{1,1},{0,1});
        pushQuad(busSide, {bx-bl*0.5f, 0.42f, bz-bw*0.5f}, {bx-bl*0.5f, 0.42f, bz+bw*0.5f},
                          {bx-bl*0.5f, bh, bz+bw*0.5f},    {bx-bl*0.5f, bh, bz-bw*0.5f},
                          {0,0},{0.5f,0},{0.5f,1},{0,1});
        addBox(whiteCar, {bx-bl*0.5f, bh, bz-bw*0.5f}, {bx+bl*0.5f, bh+0.16f, bz+bw*0.5f}, 0.5f, {0.38f,0.58f,0.74f});
        addBox(rustMetal, {bx+bl*0.5f-0.02f, 0.34f, bz-bw*0.52f}, {bx+bl*0.5f+0.18f, 0.50f, bz+bw*0.52f}, 1.0f, {0.16f,0.15f,0.14f});
        addWheel(*this, {bx-1.95f, 0.44f, bz-1.08f}, 0.44f, 0.28f, 0, {bx,0,bz});
        addWheel(*this, {bx-1.95f, 0.44f, bz+1.08f}, 0.44f, 0.28f, 0, {bx,0,bz});
        addWheel(*this, {bx+1.95f, 0.44f, bz-1.08f}, 0.44f, 0.28f, 0, {bx,0,bz});
        addWheel(*this, {bx+1.95f, 0.44f, bz+1.08f}, 0.44f, 0.28f, 0, {bx,0,bz});
        addBoxCollider(*this, bx, bz, bl*0.5f, bw*0.5f, 0.0f, bh);
    }
    // White sedan with 4 wheels & windows
    {
        Vec3 c = {7.2f, 0.0f, 2.6f}; float yaw = 0.34f;
        addBox(whiteCar, {c.x-2.05f, 0.34f, c.z-0.88f}, {c.x+2.05f, 0.98f, c.z+0.88f}, 0.6f, {0.9f,0.9f,0.88f}, yaw, c);
        addBox(whiteCar, {c.x-0.95f, 0.98f, c.z-0.78f}, {c.x+0.78f, 1.52f, c.z+0.78f}, 0.6f, {0.72f,0.72f,0.70f}, yaw, c);
        addBox(darkWood, {c.x-0.98f, 1.04f, c.z-0.72f}, {c.x+0.80f, 1.44f, c.z+0.72f}, 1.0f, {0.10f,0.12f,0.14f}, yaw, c);
        addWheel(*this, {c.x-1.25f, 0.30f, c.z-0.84f}, 0.30f, 0.22f, yaw, c);
        addWheel(*this, {c.x-1.25f, 0.30f, c.z+0.84f}, 0.30f, 0.22f, yaw, c);
        addWheel(*this, {c.x+1.25f, 0.30f, c.z-0.84f}, 0.30f, 0.22f, yaw, c);
        addWheel(*this, {c.x+1.25f, 0.30f, c.z+0.84f}, 0.30f, 0.22f, yaw, c);
        addBoxCollider(*this, c.x, c.z, 1.9f, 1.1f, 0.0f, 1.6f);
    }
    // Rusty GAZ-53 Truck with wheels
    {
        Vec3 c = {33.5f, 0.0f, 13.8f}; float yaw = -0.66f;
        addBox(rustMetal, {c.x-2.8f, 0.55f, c.z-1.1f}, {c.x+0.6f, 2.0f, c.z+1.1f}, 0.6f, {0.82f,0.78f,0.72f}, yaw, c);
        addBox(whiteCar,  {c.x+0.6f, 0.55f, c.z-1.0f}, {c.x+2.6f, 2.38f, c.z+1.0f}, 0.6f, {0.72f,0.72f,0.70f}, yaw, c);
        addWheel(*this, {c.x-1.8f, 0.45f, c.z-1.05f}, 0.45f, 0.28f, yaw, c);
        addWheel(*this, {c.x-1.8f, 0.45f, c.z+1.05f}, 0.45f, 0.28f, yaw, c);
        addWheel(*this, {c.x+1.6f, 0.45f, c.z-1.05f}, 0.45f, 0.28f, yaw, c);
        addWheel(*this, {c.x+1.6f, 0.45f, c.z+1.05f}, 0.45f, 0.28f, yaw, c);
        addBoxCollider(*this, c.x, c.z, 2.4f, 1.8f, 0.0f, 2.4f);
    }
    addCylinder(rustMetal, {15.5f, 0.0f, 2.6f}, 0.5f, 0.5f, 0.34f, 12, {0.16f,0.16f,0.16f});
    // Water tank trailer (input_file_6.jpeg!)
    addCylinder(rustMetal, {4.5f, 0.55f, 15.8f}, 0.72f, 0.72f, 1.1f, 14, {0.88f,0.72f,0.62f});
    addWheel(*this, {3.9f, 0.32f, 15.8f}, 0.32f, 0.20f, 0, {0,0,0});
    addWheel(*this, {5.1f, 0.32f, 15.8f}, 0.32f, 0.20f, 0, {0,0,0});

    // Utility poles + sagging overhead power lines!
    float poles[] = {-28.0f, -6.0f, 15.5f, 34.0f};
    for (int i = 0; i < 4; ++i) {
        float px = poles[i];
        addBox(darkWood, {px-0.14f, 0.0f, -4.4f}, {px+0.14f, 8.2f, -4.12f}, 0.5f, {0.42f,0.34f,0.28f});
        addBox(darkWood, {px-0.95f, 7.6f, -4.32f}, {px+0.95f, 7.76f, -4.20f}, 0.5f, {0.42f,0.34f,0.28f});
        if (i < 3) {
            float nx = poles[i+1];
            addWire(darkWood, {px, 7.68f, -4.26f-0.75f}, {nx, 7.68f, -4.26f-0.75f}, 0.65f);
            addWire(darkWood, {px, 7.68f, -4.26f+0.75f}, {nx, 7.68f, -4.26f+0.75f}, 0.55f);
        }
    }

    // Autumn bushes along fences & yards
    float bushes[][2] = {
        {-12.5f,-5.0f},{-9.2f,-5.2f},{-1.5f,-5.0f},{14.0f,-5.1f},{28.0f,-5.0f},
        {-24.0f,5.2f},{-13.0f,5.3f},{-3.2f,5.2f},{11.8f,5.2f},{27.0f,5.3f},
        {-15.0f,-19.2f},{2.0f,-19.2f},{21.0f,-19.0f},{38.0f,-6.0f},{40.0f,7.0f}
    };
    for (int i = 0; i < 15; ++i) addBush(foliage, bushes[i][0], bushes[i][1], 1.35f + 0.35f*std::sin(i*1.9f), i*1.1f);

    // Trees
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

    // NPCs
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
                  &rustMetal, &whiteCar, &crateWood, &barrelWood, &steelDoor, &emissive};
    for (auto* b : allBatches) b->upload(false);

    dynamicNPCBatch.texAlbedo = stalkerMat.texAlbedo;
    dynamicNPCBatch.texNormal = flatNrm;
    dynamicNPCBatch.hasNormal = false;

    sidorovichBatch.texAlbedo = sidorovichMat.texAlbedo;
    sidorovichBatch.texNormal = flatNrm;
    sidorovichBatch.hasNormal = false;

    particlesBatch.texAlbedo = emissive.texAlbedo;
    particlesBatch.texNormal = flatNrm;
    particlesBatch.hasNormal = false;
    particlesBatch.castsShadow = false;

    // 3D First-person weapon viewmodels (camera-space looking down +Z!)
    weaponPMBatch.texAlbedo = emissive.texAlbedo; weaponPMBatch.texNormal = flatNrm; weaponPMBatch.hasNormal = false;
    addBox(weaponPMBatch, {0.19f,-0.26f,0.34f}, {0.25f,-0.16f,0.44f}, 1.0f, {0.14f,0.12f,0.11f}); // grip
    addBox(weaponPMBatch, {0.188f,-0.16f,0.33f}, {0.252f,-0.10f,0.62f}, 1.0f, {0.20f,0.20f,0.22f}); // slide
    addBox(weaponPMBatch, {0.205f,-0.10f,0.59f}, {0.235f,-0.085f,0.61f}, 1.0f, {0.32f,0.32f,0.34f}); // front sight
    weaponPMBatch.upload(false);

    weaponAKBatch.texAlbedo = emissive.texAlbedo; weaponAKBatch.texNormal = flatNrm; weaponAKBatch.hasNormal = false;
    addBox(weaponAKBatch, {0.16f,-0.24f,0.22f}, {0.24f,-0.12f,0.62f}, 1.0f, {0.14f,0.14f,0.16f}); // receiver
    addBox(weaponAKBatch, {0.155f,-0.21f,0.56f}, {0.245f,-0.13f,0.78f}, 1.0f, {0.42f,0.23f,0.11f}); // wood handguard
    addBox(weaponAKBatch, {0.185f,-0.17f,0.78f}, {0.215f,-0.14f,0.96f}, 1.0f, {0.12f,0.12f,0.14f}); // barrel
    addBox(weaponAKBatch, {0.175f,-0.38f,0.48f}, {0.225f,-0.21f,0.56f}, 1.0f, {0.44f,0.20f,0.10f}); // curved mag
    weaponAKBatch.upload(false);

    weaponBoltBatch.texAlbedo = emissive.texAlbedo; weaponBoltBatch.texNormal = flatNrm; weaponBoltBatch.hasNormal = false;
    addBox(weaponBoltBatch, {0.19f,-0.22f,0.42f}, {0.23f,-0.18f,0.46f}, 1.0f, {0.58f,0.58f,0.60f}); // bolt nut
    addBox(weaponBoltBatch, {0.198f,-0.24f,0.43f}, {0.222f,-0.14f,0.45f}, 1.0f, {0.48f,0.48f,0.50f});
    weaponBoltBatch.upload(false);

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

void World::updateDynamic(float time, float dt, const Vec3& playerPos) {
    dynamicNPCBatch.verts.clear();
    sidorovichBatch.verts.clear();
    particlesBatch.verts.clear();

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
        if (n.isSidorovich) addStalkerModel(sidorovichBatch, n.pos, n.yaw, false, false, true, time * 1.5f);
        else addStalkerModel(dynamicNPCBatch, n.pos, n.yaw, isMask, sitting, false, phase);
    }

    // Animated campfire flame tongues, sparks & rising smoke!
    for (int i = 0; i < 6; ++i) {
        float ph = time * (6.0f + i * 1.2f) + i * 1.7f;
        float h = 0.42f + 0.25f * std::fabs(std::sin(ph));
        float ox = std::sin(ph * 0.7f) * 0.14f, oz = std::cos(ph * 0.9f) * 0.14f;
        Vec3 c = (i % 2 == 0) ? Vec3{1.0f, 0.52f, 0.12f} : Vec3{1.0f, 0.85f, 0.25f};
        addBox(particlesBatch, {campfirePos.x+ox-0.09f, 0.16f, campfirePos.z+oz-0.09f},
                               {campfirePos.x+ox+0.09f, 0.16f+h, campfirePos.z+oz+0.09f}, 1.0f, c, 0, {0,0,0}, 2.0f);
    }
    for (int i = 0; i < 12; ++i) {
        float t = std::fmod(time * 0.7f + i * 0.37f, 1.0f);
        float px = campfirePos.x + std::sin(time*1.3f + i*2.1f) * (0.2f + t*0.8f);
        float pz = campfirePos.z + std::cos(time*1.1f + i*1.9f) * (0.2f + t*0.6f);
        float py = 0.5f + t * 3.8f;
        addBox(particlesBatch, {px-0.03f, py-0.03f, pz-0.03f}, {px+0.03f, py+0.03f, pz+0.03f}, 1.0f, {1.0f,0.68f,0.18f}, 0, {0,0,0}, 2.0f);
    }
    // Electro anomaly pulsing sparks
    for (int a = 0; a < 2; ++a) {
        Vec3 ap = anomalyPos[a];
        for (int i = 0; i < 8; ++i) {
            float ang = time * 2.8f + i * (2*PI/8.0f);
            float rad = 0.9f + 0.6f * std::sin(time * 3.0f + i);
            float y = 0.35f + 1.2f * std::fmod(time * 0.6f + i * 0.19f, 1.0f);
            addBox(particlesBatch, {ap.x+std::cos(ang)*rad-0.05f, y-0.05f, ap.z+std::sin(ang)*rad-0.05f},
                                   {ap.x+std::cos(ang)*rad+0.05f, y+0.05f, ap.z+std::sin(ang)*rad+0.05f},
                                   1.0f, {0.35f, 0.85f, 1.0f}, 0, {0,0,0}, 2.0f);
        }
    }
    // Circling dark Chernobyl crows high overhead!
    for (int i = 0; i < 6; ++i) {
        float ang = time * (0.28f + i * 0.03f) + i * 1.1f;
        float cx = std::cos(ang) * (18.0f + i * 3.2f);
        float cz = std::sin(ang) * (12.0f + i * 2.5f);
        float cy = 19.0f + i * 1.4f + std::sin(time * 2.2f + i) * 0.6f;
        float fl = std::sin(time * 9.0f + i * 2.0f) * 0.18f;
        pushTri(particlesBatch, {cx,cy,cz}, {cx-0.55f,cy+fl,cz-0.18f}, {cx,cy,cz+0.28f}, {0,1,0}, {0,0},{1,0},{0,1}, {0.04f,0.04f,0.05f}, 2.0f);
        pushTri(particlesBatch, {cx,cy,cz}, {cx+0.55f,cy+fl,cz-0.18f}, {cx,cy,cz+0.28f}, {0,1,0}, {0,0},{1,0},{0,1}, {0.04f,0.04f,0.05f}, 2.0f);
    }
    // Floating artifact Medusa
    if (!artifactTaken) {
        float bob = 0.25f * std::sin(time * 2.5f);
        addBox(particlesBatch,
               {artifactPos.x-0.24f, artifactPos.y+bob-0.24f, artifactPos.z-0.24f},
               {artifactPos.x+0.24f, artifactPos.y+bob+0.24f, artifactPos.z+0.24f},
               1.0f, {0.35f,0.95f,1.0f}, time * 1.5f, artifactPos, 2.0f);
    }

    dynamicNPCBatch.upload(true);
    sidorovichBatch.upload(true);
    particlesBatch.upload(true);
}

void World::destroy() {
    for (auto* b : allBatches) b->destroy();
    dynamicNPCBatch.destroy();
    sidorovichBatch.destroy();
    particlesBatch.destroy();
    weaponPMBatch.destroy();
    weaponAKBatch.destroy();
    weaponBoltBatch.destroy();
    if (skyVbo) glDeleteBuffers(1, &skyVbo);
    if (skyVao) glDeleteVertexArrays(1, &skyVao);
}