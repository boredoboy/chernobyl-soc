#pragma once
#include "gl_loader.h"
#include "world.h"
#include "ui.h"
#include <string>
#include <vector>

enum class GameState {
    MAIN_MENU,
    PLAYING,
    PAUSED,
    OPTIONS,
    INVENTORY,
    PDA,
    DIALOG,
    TRADE,
    DEAD
};

struct ItemSlot {
    std::string id, name;
    int qty, price;
};

class Game {
public:
    GameState state = GameState::MAIN_MENU;
    World world;
    UIRenderer ui;

    // Shaders & FBOs
    GLuint shShadow = 0, shWorld = 0, shSky = 0, shPost = 0;
    GLuint shadowFBO = 0, shadowTex = 0;
    GLuint sceneFBO = 0, sceneColor = 0, sceneDepth = 0;
    GLuint quadVao = 0, quadVbo = 0;
    int fbW = 0, fbH = 0;

    // Options
    bool optShadows = true;
    bool optNormalMap = true;
    bool optPost = true;
    float mouseSens = 0.0022f;

    // Player state
    Vec3 playerPos = {38.0f, 0.0f, 0.2f};
    Vec3 playerVel = {0,0,0};
    float yaw = -1.57f, pitch = -0.05f;
    bool onGround = true, flashlightOn = false;
    int weapon = 2; // 1=bolt, 2=PM, 3=AKS-74U
    float hp = 100, stamina = 100, rad = 0, money = 2500;
    int ammoPM = 32, ammoAK = 90;
    float fireCooldown = 0, damageFlash = 0, stepTimer = 0, geigerTimer = 0, boltCooldown = 0;
    float recoil = 0;

    // Quests & Dialog
    bool metWolf = false;
    bool questMedusaDone = false;
    std::string activeNPC;
    std::string toastText;
    float toastTimer = 0;
    std::vector<ItemSlot> inv;
    std::vector<ItemSlot> traderInv;

    // Timing & input
    float timeSec = 0;
    int winW = 1280, winH = 720;
    bool keys[256] = {};
    bool mouseClicked = false;
    bool rightClicked = false;
    bool wantQuit = false;
    float mouseX = 0, mouseY = 0;
    bool menuWasPlaying = false;

    bool init(int w, int h);
    void shutdown();
    void resize(int w, int h);
    void onKeyDown(int vk);
    void onKeyUp(int vk);
    void onMouseMoveDelta(float dx, float dy);
    void onMousePos(float x, float y);
    void update(float dt);
    void render();
    bool needsMouseLock() const { return state == GameState::PLAYING; }

private:
    void createSceneFBO(int w, int h);
    void resetNewGame();
    void saveGame();
    void loadGame();
    void showToast(const std::string& s, float sec = 3.0f);
    void interact();
    void shoot();
    void renderShadowPass();
    void renderWorldPass(const Vec3& camPos, const Vec3& camTarget, float fovRad);
    void renderPostPass();
    void renderUI();
    void renderMinimap(float x, float y, float sz);
    void addInvItem(std::vector<ItemSlot>& list, const std::string& id, const std::string& nm, int q, int p);
};