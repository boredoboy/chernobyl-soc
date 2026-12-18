#pragma once
#include "gl_loader.h"
#include "math3d.h"
#include <vector>
#include <string>

struct WorldVertex {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
    float r, g, b;
    float matFlag; // 0=normal, 1=cutout alpha, 2=emissive, 3=terrain blend
};

struct MeshBatch {
    GLuint vao = 0, vbo = 0;
    GLuint texAlbedo = 0, texNormal = 0;
    GLuint texAlbedo2 = 0, texNormal2 = 0;
    int vertCount = 0;
    bool alphaTest = false;
    bool hasNormal = true;
    bool castsShadow = true;
    std::vector<WorldVertex> verts;
    void upload(bool dynamic = false);
    void destroy();
};

struct AABB {
    float minX, minY, minZ, maxX, maxY, maxZ;
};

struct NPCData {
    std::string id;
    std::string name;
    std::string role;
    Vec3 pos;
    float yaw = 0.0f;
    bool isSidorovich = false;
    bool isPatrol = false;
    float patrolDir = 1.0f;
    float phase = 0.0f;
};

struct World {
    MeshBatch terrain, brick, plasterPink, plasterCream, woodGreen, concrete,
              slateRoof, fenceWood, darkWood, bark, foliage, busSide, busRear,
              rustMetal, whiteCar, crateWood, barrelWood, steelDoor, stalkerMat,
              sidorovichMat, emissive;
    std::vector<AABB> colliders;
    std::vector<NPCData> npcs;
    Vec3 campfirePos = {-5.2f, 0.0f, -7.6f};
    Vec3 anomalyPos[2] = { {-24.0f, 0.3f, -25.0f}, {25.0f, 0.3f, 25.0f} };
    Vec3 artifactPos = {-22.5f, 0.85f, -22.5f};
    Vec3 stashPos = {-10.6f, 0.6f, -7.2f};
    bool artifactTaken = false;
    bool stashTaken = false;

    std::vector<MeshBatch*> allBatches;
    MeshBatch dynamicNPCBatch;
    MeshBatch sidorovichBatch;
    MeshBatch particlesBatch;
    MeshBatch weaponPMBatch, weaponAKBatch, weaponBoltBatch;
    GLuint skyVao = 0, skyVbo = 0;

    float getTerrainHeight(float x, float z) const;
    void build();
    void updateDynamic(float time, float dt, const Vec3& playerPos);
    void destroy();
};