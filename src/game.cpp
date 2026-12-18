#include "game.h"
#include "assets.h"
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cstdio>

static const int SHADOW_RES = 2048;

bool Game::init(int w, int h) {
    winW = w;
    winH = h;
    shShadow = loadShaderProgram("gamedata/shaders/r2_shadow.vert", "gamedata/shaders/r2_shadow.frag");
    shWorld  = loadShaderProgram("gamedata/shaders/r2_world.vert",  "gamedata/shaders/r2_world.frag");
    shSky    = loadShaderProgram("gamedata/shaders/r2_sky.vert",    "gamedata/shaders/r2_sky.frag");
    shPost   = loadShaderProgram("gamedata/shaders/r2_post.vert",   "gamedata/shaders/r2_post.frag");

    if (!shWorld || !shSky || !shPost) {
        logDiag("ERROR: Failed to compile core shaders");
        return false;
    }

    glGenFramebuffers(1, &shadowFBO);
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_RES, SHADOW_RES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderCol[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderCol);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        logDiag("WARN: Shadow FBO incomplete, disabling shadows");
        optShadows = false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    float qv[] = { -1,-1, 1,-1, 1,1, -1,-1, 1,1, -1,1 };
    glGenVertexArrays(1, &quadVao);
    glGenBuffers(1, &quadVbo);
    glBindVertexArray(quadVao);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(qv), qv, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindVertexArray(0);

    createSceneFBO(w, h);
    world.build();
    ui.init();

    gAudio.loadClip("wind",   "gamedata/sounds/ambient/zone_ambient.wav");
    gAudio.loadClip("guitar", "gamedata/sounds/ambient/guitar_campfire.wav");
    gAudio.loadClip("bunker", "gamedata/sounds/ambient/bunker_hum.wav");
    gAudio.loadClip("fire",   "gamedata/sounds/ambient/campfire_loop.wav");
    gAudio.loadClip("step1",  "gamedata/sounds/actor/step_dirt_1.wav");
    gAudio.loadClip("step2",  "gamedata/sounds/actor/step_dirt_2.wav");
    gAudio.loadClip("pm",     "gamedata/sounds/weapons/gun_pm.wav");
    gAudio.loadClip("ak",     "gamedata/sounds/weapons/gun_ak.wav");
    gAudio.loadClip("geiger", "gamedata/sounds/detectors/geiger_tick.wav");
    gAudio.loadClip("pda",    "gamedata/sounds/interface/pda_beep.wav");
    gAudio.loadClip("click",  "gamedata/sounds/interface/ui_click.wav");
    gAudio.loadClip("zap",    "gamedata/sounds/detectors/electro_zap.wav");
    gAudio.init();

    resetNewGame();
    state = GameState::MAIN_MENU;
    return true;
}

void Game::createSceneFBO(int w, int h) {
    if (!glGenFramebuffers) return;
    if (w < 64) w = 64;
    if (h < 64) h = 64;
    if (sceneFBO) {
        glDeleteFramebuffers(1, &sceneFBO);
        glDeleteTextures(1, &sceneColor);
        glDeleteRenderbuffers(1, &sceneDepth);
        sceneFBO = sceneColor = sceneDepth = 0;
    }
    fbW = w;
    fbH = h;
    usePostFBO = false;

    auto tryFormat = [&](GLint internalFmt, GLenum dataType) -> bool {
        glGenFramebuffers(1, &sceneFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
        glGenTextures(1, &sceneColor);
        glBindTexture(GL_TEXTURE_2D, sceneColor);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, GL_RGBA, dataType, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColor, 0);
        glGenRenderbuffers(1, &sceneDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth);
        bool ok = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!ok) {
            glDeleteFramebuffers(1, &sceneFBO);
            glDeleteTextures(1, &sceneColor);
            glDeleteRenderbuffers(1, &sceneDepth);
            sceneFBO = sceneColor = sceneDepth = 0;
        }
        return ok;
    };

    if (tryFormat(GL_RGBA16F, GL_HALF_FLOAT)) {
        usePostFBO = true;
    } else if (tryFormat(GL_RGBA, GL_UNSIGNED_BYTE)) {
        usePostFBO = true;
        logDiag("INFO: Falling back to RGBA8 scene FBO");
    } else {
        usePostFBO = false;
        logDiag("WARN: Rendering directly to backbuffer (no post FBO)");
    }
}

void Game::resize(int w, int h) {
    if (w < 64 || h < 64) return;
    winW = w;
    winH = h;
    createSceneFBO(w, h);
}

void Game::shutdown() {
    gAudio.shutdown();
    ui.shutdown();
    world.destroy();
    if (sceneColor) glDeleteTextures(1, &sceneColor);
    if (sceneDepth) glDeleteRenderbuffers(1, &sceneDepth);
    if (sceneFBO) glDeleteFramebuffers(1, &sceneFBO);
    if (shadowTex) glDeleteTextures(1, &shadowTex);
    if (shadowFBO) glDeleteFramebuffers(1, &shadowFBO);
    if (shShadow) glDeleteProgram(shShadow);
    if (shWorld) glDeleteProgram(shWorld);
    if (shSky) glDeleteProgram(shSky);
    if (shPost) glDeleteProgram(shPost);
    if (quadVbo) glDeleteBuffers(1, &quadVbo);
    if (quadVao) glDeleteVertexArrays(1, &quadVao);
}

void Game::addInvItem(std::vector<ItemSlot>& list, const std::string& id, const std::string& nm, int q, int p) {
    for (auto& it : list) {
        if (it.id == id) { it.qty += q; return; }
    }
    list.push_back({id, nm, q, p});
}

void Game::resetNewGame() {
    playerPos = {38.0f, 0.0f, 0.2f};
    playerVel = {0, 0, 0};
    yaw = -1.57f;
    pitch = -0.04f;
    hp = 100; stamina = 100; rad = 0; money = 2500;
    ammoPM = 32; ammoAK = 90; weapon = 2; flashlightOn = false;
    metWolf = false; questMedusaDone = false;
    world.artifactTaken = false; world.stashTaken = false;
    inv.clear();
    addInvItem(inv, "medkit",   "Аптечка", 2, 300);
    addInvItem(inv, "bandage",  "Бинт", 3, 100);
    addInvItem(inv, "conserva", "Тушёнка", 2, 150);
    addInvItem(inv, "vodka",    "Водка Казаки", 1, 200);
    traderInv.clear();
    addInvItem(traderInv, "medkit",   "Аптечка", 8, 300);
    addInvItem(traderInv, "bandage",  "Бинт", 12, 100);
    addInvItem(traderInv, "conserva", "Тушёнка", 8, 150);
    addInvItem(traderInv, "vodka",    "Водка Казаки", 5, 200);
    addInvItem(traderInv, "ammo9",    "Патроны 9x18 (16)", 6, 220);
    addInvItem(traderInv, "ammo545",  "Патроны 5.45 (30)", 6, 480);
    showToast("Кордон. Поговори с Волком у дома и зайди к Сидоровичу в бункер.", 5.0f);
}

void Game::showToast(const std::string& s, float sec) {
    toastText = s;
    toastTimer = sec;
}

void Game::saveGame() {
    std::ofstream f(gBasePath + "/quicksave.sav");
    if (!f) { showToast("Ошибка сохранения!"); return; }
    f << playerPos.x << " " << playerPos.y << " " << playerPos.z << " "
      << yaw << " " << pitch << " " << hp << " " << money << " "
      << ammoPM << " " << ammoAK << " " << metWolf << " "
      << world.artifactTaken << " " << world.stashTaken << " " << questMedusaDone << "\n";
    gAudio.playOneShot("pda", 0.5f);
    showToast("Быстрое сохранение выполнено (quicksave.sav).");
}

void Game::loadGame() {
    std::ifstream f(gBasePath + "/quicksave.sav");
    if (!f) { showToast("Сохранение не найдено!"); return; }
    int mw = 0, at = 0, st = 0, qd = 0;
    f >> playerPos.x >> playerPos.y >> playerPos.z >> yaw >> pitch
      >> hp >> money >> ammoPM >> ammoAK >> mw >> at >> st >> qd;
    metWolf = mw != 0; world.artifactTaken = at != 0; world.stashTaken = st != 0; questMedusaDone = qd != 0;
    state = GameState::PLAYING;
    gAudio.playOneShot("pda", 0.5f);
    showToast("Сохранение загружено.");
}

void Game::onKeyDown(int vk) {
    if (vk >= 0 && vk < 256) keys[vk] = true;
    if (vk == VK_F1) { showFPS = !showFPS; return; }
    if (vk == VK_ESCAPE) {
        gAudio.playOneShot("click", 0.5f);
        if (state == GameState::PLAYING) state = GameState::PAUSED;
        else if (state == GameState::PAUSED || state == GameState::INVENTORY ||
                 state == GameState::PDA || state == GameState::DIALOG || state == GameState::TRADE)
            state = GameState::PLAYING;
        else if (state == GameState::OPTIONS)
            state = menuWasPlaying ? GameState::PAUSED : GameState::MAIN_MENU;
        return;
    }
    if (state == GameState::PLAYING) {
        if (vk == 'L') { flashlightOn = !flashlightOn; gAudio.playOneShot("click", 0.55f); }
        else if (vk == '1') weapon = 1;
        else if (vk == '2') weapon = 2;
        else if (vk == '3') weapon = 3;
        else if (vk == 'F' || vk == 'E') interact();
        else if (vk == 'I') { state = GameState::INVENTORY; gAudio.playOneShot("pda", 0.45f); }
        else if (vk == VK_TAB || vk == 'P') { state = GameState::PDA; gAudio.playOneShot("pda", 0.5f); }
        else if (vk == VK_F5) saveGame();
        else if (vk == VK_F9) loadGame();
    } else if (state == GameState::INVENTORY && vk == 'I') state = GameState::PLAYING;
    else if (state == GameState::PDA && (vk == VK_TAB || vk == 'P')) state = GameState::PLAYING;
}

void Game::onKeyUp(int vk) {
    if (vk >= 0 && vk < 256) keys[vk] = false;
}

void Game::onMouseMoveDelta(float dx, float dy) {
    if (state != GameState::PLAYING) return;
    yaw -= dx * mouseSens;
    pitch -= dy * mouseSens;
    if (pitch > 1.38f) pitch = 1.38f;
    if (pitch < -1.38f) pitch = -1.38f;
}

void Game::onMousePos(float x, float y) { mouseX = x; mouseY = y; }

void Game::interact() {
    if (!world.artifactTaken && len3(playerPos - world.artifactPos) < 2.8f) {
        world.artifactTaken = true;
        addInvItem(inv, "af_medusa", "Артефакт «Медуза»", 1, 2500);
        gAudio.playOneShot("pda", 0.65f);
        showToast("Подобрано: Артефакт «Медуза». Отнеси Сидоровичу!");
        return;
    }
    if (!world.stashTaken && len3(playerPos - world.stashPos) < 2.8f) {
        world.stashTaken = true;
        addInvItem(inv, "medkit", "Аптечка", 1, 300);
        ammoAK += 30; money += 500;
        gAudio.playOneShot("pda", 0.6f);
        showToast("Найден тайник новичков! +500 RU, аптечка и 30 патр. 5.45");
        return;
    }
    for (auto& n : world.npcs) {
        if (len3(playerPos - n.pos) < 3.5f) {
            activeNPC = n.id;
            if (n.id == "wolf") metWolf = true;
            state = GameState::DIALOG;
            gAudio.playOneShot("click", 0.5f);
            return;
        }
    }
}

void Game::shoot() {
    if (fireCooldown > 0) return;
    if (weapon == 1) {
        fireCooldown = 0.6f; boltCooldown = 0.8f;
        gAudio.playOneShot("click", 0.5f);
        showToast("Брошен болт — аномалии разряжаются.");
        return;
    }
    if (weapon == 2) {
        if (ammoPM <= 0) { showToast("Нет патронов 9x18!"); return; }
        ammoPM--; fireCooldown = 0.25f; recoil = 0.032f;
        gAudio.playOneShot("pm", 0.85f);
    } else {
        if (ammoAK <= 0) { showToast("Нет патронов 5.45x39!"); return; }
        ammoAK--; fireCooldown = 0.11f; recoil = 0.022f;
        gAudio.playOneShot("ak", 0.78f);
    }
}

void Game::update(float dt) {
    if (dt < 0.0f || dt > 0.05f) dt = 0.016f;
    if (dt > 0.0001f) fpsSmooth = fpsSmooth * 0.92f + (1.0f / dt) * 0.08f;
    timeSec += dt;
    if (toastTimer > 0) toastTimer -= dt;
    if (fireCooldown > 0) fireCooldown -= dt;
    if (damageFlash > 0) damageFlash -= dt * 1.8f;
    if (recoil > 0) recoil = std::max(0.0f, recoil - dt * 0.2f);
    if (boltCooldown > 0) boltCooldown -= dt;

    world.updateDynamic(timeSec, dt, playerPos);

    float dFire = len3(playerPos - world.campfirePos);
    bool inBunker = (playerPos.x < -44.5f && playerPos.y < -0.5f);
    float windG   = (state == GameState::MAIN_MENU) ? 0.28f : (inBunker ? 0.04f : 0.28f);
    float bunkG   = inBunker ? 0.42f : 0.0f;
    float fireG   = std::max(0.0f, 1.0f - dFire / 16.0f) * 0.45f;
    float guitarG = (state == GameState::MAIN_MENU) ? 0.26f : (inBunker ? 0.0f : (0.10f + 0.34f * std::max(0.0f, 1.0f - dFire / 22.0f)));
    gAudio.setLoopGains(windG, bunkG, fireG, guitarG);
    gAudio.update();

    if (state == GameState::PLAYING) {
        bool run = (keys[VK_SHIFT] != 0) && stamina > 6.0f;
        bool crouch = (keys[VK_CONTROL] != 0);
        float spd = crouch ? 2.1f : (run ? 7.6f : 4.2f);
        Vec3 fwd = { std::sin(yaw), 0.0f, std::cos(yaw) };
        Vec3 right = { -std::cos(yaw), 0.0f, std::sin(yaw) };
        Vec3 move = {0, 0, 0};
        if (keys['W']) move += fwd;
        if (keys['S']) move = move - fwd;
        if (keys['D']) move += right;
        if (keys['A']) move = move - right;
        float ml = len3(move);
        if (ml > 0.01f) {
            move = move * (spd / ml);
            if (run && !crouch) stamina = std::max(0.0f, stamina - 16.0f * dt);
            stepTimer += dt * (run ? 2.6f : 1.75f);
            if (stepTimer >= 0.72f && onGround) {
                stepTimer = 0.0f;
                gAudio.playOneShot((std::sin(timeSec * 9.0f) > 0) ? "step1" : "step2", 0.35f);
            }
        } else {
            stamina = std::min(100.0f, stamina + 20.0f * dt);
        }

        float pr = 0.42f;
        float nx = std::clamp(playerPos.x + move.x * dt, -53.2f, 52.0f);
        float nz = std::clamp(playerPos.z + move.z * dt, -40.0f, 40.0f);
        auto hits = [&](float px, float pz) {
            for (const auto& c : world.colliders) {
                if (playerPos.y + 1.7f > c.minY && playerPos.y + 0.1f < c.maxY) {
                    if (px + pr > c.minX && px - pr < c.maxX && pz + pr > c.minZ && pz - pr < c.maxZ)
                        return true;
                }
            }
            return false;
        };
        if (!hits(nx, playerPos.z)) playerPos.x = nx;
        if (!hits(playerPos.x, nz)) playerPos.z = nz;

        if (keys[VK_SPACE] && onGround) { playerVel.y = 5.4f; onGround = false; }
        playerVel.y -= 14.5f * dt;
        playerPos.y += playerVel.y * dt;
        float gy = world.getTerrainHeight(playerPos.x, playerPos.z);
        if (playerPos.y <= gy) { playerPos.y = gy; playerVel.y = 0; onGround = true; }

        float minAn = 999.0f;
        for (int i = 0; i < 2; ++i) minAn = std::min(minAn, len3(playerPos - world.anomalyPos[i]));
        if (minAn < 8.5f) {
            rad = std::min(1.0f, rad + dt * 0.25f);
            geigerTimer -= dt;
            if (geigerTimer <= 0) {
                geigerTimer = std::max(0.06f, minAn * 0.04f);
                gAudio.playOneShot("geiger", 0.45f);
            }
            if (minAn < 2.6f && boltCooldown <= 0.0f) {
                hp -= 28.0f * dt; damageFlash = 0.8f;
                if (std::fmod(timeSec, 0.55f) < dt) gAudio.playOneShot("zap", 0.55f);
            }
        } else {
            rad = std::max(0.0f, rad - dt * 0.14f);
        }
        if (hp <= 0) { hp = 0; state = GameState::DEAD; }
        if (mouseClicked) shoot();
    }
}

void Game::renderShadowPass() {
    if (!optShadows || !shShadow) return;
    Vec3 sunDir = norm3({-0.78f, 0.34f, -0.52f});
    Mat4 lv = Mat4::lookAt(sunDir * 68.0f, {0.0f, 0.0f, 0.0f}, {0, 1, 0});
    Mat4 lp = Mat4::ortho(-52.0f, 52.0f, -52.0f, 52.0f, 10.0f, 140.0f);
    Mat4 ls = Mat4::mul(lp, lv);

    glViewport(0, 0, SHADOW_RES, SHADOW_RES);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(shShadow);
    glUniformMatrix4fv(glGetUniformLocation(shShadow, "uLightSpace"), 1, GL_FALSE, ls.m);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(shShadow, "uAlbedoTex"), 0);

    auto drawShadow = [&](const MeshBatch& b) {
        if (!b.castsShadow || b.vertCount == 0) return;
        glBindTexture(GL_TEXTURE_2D, b.texAlbedo);
        glUniform1f(glGetUniformLocation(shShadow, "uAlphaTest"), b.alphaTest ? 1.0f : 0.0f);
        glBindVertexArray(b.vao);
        glDrawArrays(GL_TRIANGLES, 0, b.vertCount);
    };
    for (auto* b : world.allBatches) drawShadow(*b);
    drawShadow(world.dynamicNPCBatch);
    drawShadow(world.sidorovichBatch);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Game::renderWorldPass(const Vec3& camPos, const Vec3& camTarget, float fovRad) {
    glBindFramebuffer(GL_FRAMEBUFFER, usePostFBO ? sceneFBO : 0);
    glViewport(0, 0, fbW, fbH);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Mat4 view = Mat4::lookAt(camPos, camTarget, {0, 1, 0});
    Mat4 proj = Mat4::perspective(fovRad, (float)fbW / (float)std::max(1, fbH), 0.12f, 220.0f);
    Mat4 vp = Mat4::mul(proj, view);
    Vec3 sunDir = norm3({-0.78f, 0.34f, -0.52f});
    Mat4 lv = Mat4::lookAt(sunDir * 68.0f, {0.0f, 0.0f, 0.0f}, {0, 1, 0});
    Mat4 lp = Mat4::ortho(-52.0f, 52.0f, -52.0f, 52.0f, 10.0f, 140.0f);
    Mat4 ls = Mat4::mul(lp, lv);

    glDepthFunc(GL_LEQUAL);
    glUseProgram(shSky);
    Mat4 vrp = Mat4::mul(proj, Mat4::stripTranslation(view));
    glUniformMatrix4fv(glGetUniformLocation(shSky, "uViewRotProj"), 1, GL_FALSE, vrp.m);
    glUniform3f(glGetUniformLocation(shSky, "uSunDir"), sunDir.x, sunDir.y, sunDir.z);
    glUniform1f(glGetUniformLocation(shSky, "uTime"), timeSec);
    glBindVertexArray(world.skyVao);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glDepthFunc(GL_LESS);

    glUseProgram(shWorld);
    Mat4 id = Mat4::identity();
    glUniformMatrix4fv(glGetUniformLocation(shWorld, "uVP"), 1, GL_FALSE, vp.m);
    glUniformMatrix4fv(glGetUniformLocation(shWorld, "uLightSpace"), 1, GL_FALSE, ls.m);
    glUniformMatrix4fv(glGetUniformLocation(shWorld, "uModel"), 1, GL_FALSE, id.m);

    Vec3 camDir = norm3(camTarget - camPos);
    glUniform3f(glGetUniformLocation(shWorld, "uCamPos"), camPos.x, camPos.y, camPos.z);
    glUniform3f(glGetUniformLocation(shWorld, "uCamDir"), camDir.x, camDir.y, camDir.z);
    glUniform3f(glGetUniformLocation(shWorld, "uSunDir"), sunDir.x, sunDir.y, sunDir.z);
    glUniform3f(glGetUniformLocation(shWorld, "uSunColor"), 1.38f, 0.88f, 0.56f);
    glUniform3f(glGetUniformLocation(shWorld, "uSkyColor"), 0.34f, 0.36f, 0.44f);
    glUniform3f(glGetUniformLocation(shWorld, "uGroundColor"), 0.16f, 0.13f, 0.10f);
    glUniform3f(glGetUniformLocation(shWorld, "uFogColor"), 0.27f, 0.23f, 0.24f);
    glUniform1f(glGetUniformLocation(shWorld, "uFogDensity"), 0.0112f);
    glUniform1i(glGetUniformLocation(shWorld, "uEnableShadows"), optShadows ? 1 : 0);
    glUniform1i(glGetUniformLocation(shWorld, "uFlashlightOn"), (flashlightOn && state != GameState::MAIN_MENU) ? 1 : 0);
    glUniform1f(glGetUniformLocation(shWorld, "uTime"), timeSec);
    float flick = 0.85f + 0.15f * std::sin(timeSec * 14.0f) + 0.08f * std::sin(timeSec * 29.0f);
    glUniform1f(glGetUniformLocation(shWorld, "uCampfireFlicker"), flick);
    glUniform3f(glGetUniformLocation(shWorld, "uAnomalyPos0"), world.anomalyPos[0].x, world.anomalyPos[0].y, world.anomalyPos[0].z);
    glUniform3f(glGetUniformLocation(shWorld, "uAnomalyPos1"), world.anomalyPos[1].x, world.anomalyPos[1].y, world.anomalyPos[1].z);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glUniform1i(glGetUniformLocation(shWorld, "uShadowMap"), 3);
    glUniform1i(glGetUniformLocation(shWorld, "uAlbedoTex"), 0);
    glUniform1i(glGetUniformLocation(shWorld, "uNormalTex"), 1);
    glUniform1i(glGetUniformLocation(shWorld, "uAlbedoTex2"), 2);
    glUniform1i(glGetUniformLocation(shWorld, "uNormalTex2"), 4);

    auto drawBatch = [&](const MeshBatch& b) {
        if (b.vertCount == 0) return;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, b.texAlbedo);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, b.texNormal);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, b.texAlbedo2 ? b.texAlbedo2 : b.texAlbedo);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, b.texNormal2 ? b.texNormal2 : b.texNormal);
        glUniform1f(glGetUniformLocation(shWorld, "uUseNormalMap"), (optNormalMap && b.hasNormal) ? 1.0f : 0.0f);
        glBindVertexArray(b.vao);
        glDrawArrays(GL_TRIANGLES, 0, b.vertCount);
    };
    for (auto* b : world.allBatches) drawBatch(*b);
    drawBatch(world.dynamicNPCBatch);
    drawBatch(world.sidorovichBatch);
    drawBatch(world.particlesBatch);
}

void Game::renderWeaponViewmodel() {
    if (state != GameState::PLAYING) return;
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(shWorld);

    Mat4 view = Mat4::lookAt({0,0,0}, {0,0,1}, {0,1,0});
    Mat4 proj = Mat4::perspective(1.05f, (float)fbW / (float)std::max(1, fbH), 0.05f, 10.0f);
    Mat4 vp = Mat4::mul(proj, view);
    float swayX = std::sin(timeSec * 2.2f) * 0.008f;
    float swayY = std::cos(timeSec * 4.4f) * 0.006f;
    Mat4 mdl = Mat4::translate(swayX, swayY, -recoil * 1.4f);

    glUniformMatrix4fv(glGetUniformLocation(shWorld, "uVP"), 1, GL_FALSE, vp.m);
    glUniformMatrix4fv(glGetUniformLocation(shWorld, "uModel"), 1, GL_FALSE, mdl.m);
    glUniform3f(glGetUniformLocation(shWorld, "uCamPos"), 0, 0, 0);
    glUniform3f(glGetUniformLocation(shWorld, "uSunDir"), -0.6f, 0.7f, -0.4f);
    glUniform1f(glGetUniformLocation(shWorld, "uFogDensity"), 0.0f);
    glUniform1i(glGetUniformLocation(shWorld, "uEnableShadows"), 0);
    glUniform1f(glGetUniformLocation(shWorld, "uUseNormalMap"), 0.0f);

    MeshBatch* wb = (weapon == 1) ? &world.weaponBoltBatch : (weapon == 2 ? &world.weaponPMBatch : &world.weaponAKBatch);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, wb->texAlbedo);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, wb->texNormal);
    glBindVertexArray(wb->vao);
    glDrawArrays(GL_TRIANGLES, 0, wb->vertCount);
    glBindVertexArray(0);
}

void Game::renderPostPass() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!usePostFBO) return;
    glViewport(0, 0, winW, winH);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(shPost);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneColor);
    glUniform1i(glGetUniformLocation(shPost, "uSceneTex"), 0);
    glUniform1f(glGetUniformLocation(shPost, "uTime"), timeSec);
    glUniform1f(glGetUniformLocation(shPost, "uDamage"), damageFlash);
    glUniform1f(glGetUniformLocation(shPost, "uRadiation"), rad);
    glUniform1i(glGetUniformLocation(shPost, "uEnablePost"), optPost ? 1 : 0);
    glBindVertexArray(quadVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void Game::renderMinimap(float mx, float my, float sz) {
    ui.rect(mx, my, sz, sz, 0.05f, 0.05f, 0.05f, 0.80f);
    ui.border(mx, my, sz, sz, 2.0f, 0.56f, 0.50f, 0.36f, 0.9f);
    float cx = mx + sz * 0.5f, cy = my + sz * 0.5f;
    float sc = sz / 110.0f;
    auto mp = [&](float wx, float wz) -> Vec2 { return {cx + wx * sc, cy + wz * sc}; };
    Vec2 r0 = mp(-45, -3.5f), r1 = mp(45, 3.5f);
    ui.rect(r0.x, r0.y, r1.x - r0.x, r1.y - r0.y, 0.30f, 0.24f, 0.18f, 0.7f);
    struct Box2 { float x, z, w, d; };
    Box2 hs[] = {
        {-18.3f, -11.8f, 9.6f, 7.6f}, {  6.6f, -11.4f, 10.6f, 7.4f}, { 24.5f, -11.5f, 10.8f, 7.6f},
        {-34.0f,   5.4f, 9.2f, 7.2f}, {-20.2f,  14.6f, 7.4f, 12.2f}, { -0.3f,  11.6f, 9.4f, 7.8f},
        { 20.0f,  11.5f, 9.8f, 7.6f}
    };
    for (auto& h : hs) {
        Vec2 p0 = mp(h.x - h.w * 0.5f, h.z - h.d * 0.5f);
        ui.rect(p0.x, p0.y, h.w * sc, h.d * sc, 0.45f, 0.42f, 0.38f, 0.88f);
    }
    Vec2 bp = mp(-49.0f, -11.5f);
    ui.rect(bp.x - 4, bp.y - 4, 8, 8, 0.25f, 0.90f, 0.40f, 1.0f);
    for (auto& n : world.npcs) {
        Vec2 p = mp(n.pos.x, n.pos.z);
        if (n.isSidorovich) ui.rect(p.x - 3, p.y - 3, 6, 6, 0.2f, 1.0f, 0.35f, 1.0f);
        else ui.rect(p.x - 2, p.y - 2, 4, 4, 0.95f, 0.82f, 0.25f, 1.0f);
    }
    if (!world.artifactTaken) {
        Vec2 ap = mp(world.artifactPos.x, world.artifactPos.z);
        ui.rect(ap.x - 3, ap.y - 3, 6, 6, 0.3f, 0.85f, 1.0f, 1.0f);
    }
    Vec2 pp = mp(playerPos.x, playerPos.z);
    ui.line(pp.x, pp.y, pp.x + std::sin(yaw) * 9.0f, pp.y + std::cos(yaw) * 9.0f, 2.0f, 1.0f, 0.95f, 0.7f, 1.0f);
    ui.rect(pp.x - 3, pp.y - 3, 6, 6, 1.0f, 1.0f, 1.0f, 1.0f);
    ui.textCenter(cx, my + 2, "С", 0.7f, 0.9f, 0.85f, 0.6f);
}

void Game::renderUI() {
    ui.begin(winW, winH);
    float W = (float)winW, H = (float)winH;

    if (showFPS) {
        char fb[32];
        std::snprintf(fb, sizeof(fb), "FPS: %.0f", fpsSmooth);
        ui.text(W - 95, 16, fb, 0.95f, 0.45f, 0.95f, 0.45f);
    }

    if (state == GameState::MAIN_MENU) {
        ui.rect(0, 0, W * 0.42f, H, 0.03f, 0.03f, 0.03f, 0.64f);
        ui.text(46, 52, "S.T.A.L.K.E.R.", 2.2f, 0.94f, 0.74f, 0.32f, 1.0f);
        ui.text(50, 108, "ТЕНЬ ЧЕРНОБЫЛЯ — КОРДОН", 1.15f, 0.82f, 0.78f, 0.68f, 0.95f);
        ui.text(50, 138, "X-Ray GL 3.3 | HD Single EXE | SSE 4.2", 0.85f, 0.58f, 0.56f, 0.50f, 0.9f);
        float bx = 52, by = 220, bw = 270, bh = 44, gap = 56;
        if (ui.button(bx, by + 0 * gap, bw, bh, "НОВАЯ ИГРА", mouseX, mouseY, mouseClicked)) {
            gAudio.playOneShot("click", 0.6f);
            resetNewGame();
            state = GameState::PLAYING;
        }
        if (ui.button(bx, by + 1 * gap, bw, bh, "ЗАГРУЗИТЬ (F9)", mouseX, mouseY, mouseClicked)) loadGame();
        if (ui.button(bx, by + 2 * gap, bw, bh, "НАСТРОЙКИ", mouseX, mouseY, mouseClicked)) {
            menuWasPlaying = false;
            state = GameState::OPTIONS;
        }
        if (ui.button(bx, by + 3 * gap, bw, bh, "ВЫХОД", mouseX, mouseY, mouseClicked)) wantQuit = true;
        ui.text(46, H - 38, "Деревня новичков • Бункер Сидоровича • Гитара • F1 — FPS", 0.85f, 0.72f, 0.68f, 0.60f, 0.85f);
    } else if (state == GameState::PLAYING) {
        float cx = W * 0.5f, cy = H * 0.5f, g = 6 + recoil * 240;
        ui.rect(cx - g - 8, cy - 1, 8, 2, 0.9f, 0.85f, 0.65f, 0.8f);
        ui.rect(cx + g, cy - 1, 8, 2, 0.9f, 0.85f, 0.65f, 0.8f);
        ui.rect(cx - 1, cy - g - 8, 2, 8, 0.9f, 0.85f, 0.65f, 0.8f);
        ui.rect(cx - 1, cy + g, 2, 8, 0.9f, 0.85f, 0.65f, 0.8f);
        if (weapon != 1 && recoil > 0.015f) {
            ui.rect(W * 0.58f, H * 0.57f, 46, 42, 1.0f, 0.82f, 0.30f, 0.72f);
        }
        renderMinimap(16, 16, 165);
        ui.text(22, 188, "КОРДОН — ДЕРЕВНЯ НОВИЧКОВ", 0.82f, 0.85f, 0.80f, 0.66f);
        ui.rect(16, H - 96, 230, 80, 0.05f, 0.05f, 0.05f, 0.78f);
        ui.border(16, H - 96, 230, 80, 1.5f, 0.45f, 0.42f, 0.35f, 0.9f);
        ui.text(26, H - 88, "ЗДОРОВЬЕ", 0.78f, 0.85f, 0.82f, 0.75f);
        ui.rect(26, H - 66, 210, 12, 0.16f, 0.05f, 0.05f, 0.9f);
        ui.rect(26, H - 66, 210 * (hp / 100.0f), 12, 0.82f, 0.16f, 0.12f, 1.0f);
        ui.rect(26, H - 46, 210, 8, 0.08f, 0.14f, 0.08f, 0.9f);
        ui.rect(26, H - 46, 210 * (stamina / 100.0f), 8, 0.25f, 0.78f, 0.32f, 1.0f);
        char rb[64];
        std::snprintf(rb, sizeof(rb), "РАД: %.0f%%   %d RU", rad * 100.0f, (int)money);
        ui.text(26, H - 32, rb, 0.8f, 0.92f, 0.78f, 0.38f);
        ui.rect(W - 240, H - 84, 224, 68, 0.05f, 0.05f, 0.05f, 0.78f);
        ui.border(W - 240, H - 84, 224, 68, 1.5f, 0.45f, 0.42f, 0.35f, 0.9f);
        const char* wn = (weapon == 1) ? "БОЛТ [1]" : (weapon == 2 ? "ПМм 9x18 [2]" : "АКС-74У [3]");
        ui.text(W - 226, H - 74, wn, 0.95f, 0.94f, 0.80f, 0.45f);
        char ab[64];
        if (weapon == 1) std::snprintf(ab, sizeof(ab), "БЕСКОН.   [L] ФОНАРЬ:%s", flashlightOn ? "ВКЛ" : "ВЫКЛ");
        else std::snprintf(ab, sizeof(ab), "ПАТР: %d   [L] ФОНАРЬ:%s", (weapon == 2 ? ammoPM : ammoAK), flashlightOn ? "ВКЛ" : "ВЫКЛ");
        ui.text(W - 226, H - 44, ab, 0.82f, 0.82f, 0.80f, 0.74f);
        std::string prompt;
        if (!world.artifactTaken && len3(playerPos - world.artifactPos) < 2.8f) prompt = "[F] Взять артефакт «Медуза»";
        else if (!world.stashTaken && len3(playerPos - world.stashPos) < 2.8f) prompt = "[F] Обыскать тайник";
        else {
            for (auto& n : world.npcs)
                if (len3(playerPos - n.pos) < 3.5f) { prompt = "[F] Говорить: " + n.name; break; }
        }
        if (!prompt.empty()) {
            ui.rect(cx - 155, H - 148, 310, 34, 0.04f, 0.04f, 0.04f, 0.82f);
            ui.border(cx - 155, H - 148, 310, 34, 1.5f, 0.9f, 0.72f, 0.3f, 0.95f);
            ui.textCenter(cx, H - 141, prompt, 0.95f, 1.0f, 0.88f, 0.55f);
        }
        if (toastTimer > 0) {
            ui.rect(cx - 280, 20, 560, 38, 0.05f, 0.05f, 0.05f, 0.82f);
            ui.textCenter(cx, 28, toastText, 0.9f, 0.95f, 0.85f, 0.52f);
        }
    } else if (state == GameState::PAUSED) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.55f);
        float px = W * 0.5f - 160, py = H * 0.5f - 160;
        ui.rect(px, py, 320, 320, 0.06f, 0.06f, 0.06f, 0.92f);
        ui.border(px, py, 320, 320, 2.0f, 0.65f, 0.55f, 0.35f, 1.0f);
        ui.textCenter(W * 0.5f, py + 18, "ПАУЗА", 1.3f, 0.95f, 0.78f, 0.38f);
        if (ui.button(px + 35, py + 68, 250, 40, "ПРОДОЛЖИТЬ", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
        if (ui.button(px + 35, py + 118, 250, 40, "СОХРАНИТЬ (F5)", mouseX, mouseY, mouseClicked)) { saveGame(); state = GameState::PLAYING; }
        if (ui.button(px + 35, py + 168, 250, 40, "НАСТРОЙКИ", mouseX, mouseY, mouseClicked)) { menuWasPlaying = true; state = GameState::OPTIONS; }
        if (ui.button(px + 35, py + 218, 250, 40, "ГЛАВНОЕ МЕНЮ", mouseX, mouseY, mouseClicked)) state = GameState::MAIN_MENU;
    } else if (state == GameState::OPTIONS) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.65f);
        float px = W * 0.5f - 210, py = H * 0.5f - 190;
        ui.rect(px, py, 420, 380, 0.06f, 0.06f, 0.06f, 0.94f);
        ui.border(px, py, 420, 380, 2.0f, 0.65f, 0.55f, 0.35f, 1.0f);
        ui.textCenter(W * 0.5f, py + 18, "НАСТРОЙКИ X-RAY", 1.25f, 0.95f, 0.78f, 0.38f);
        if (ui.button(px + 40, py + 70, 340, 40, std::string("ТЕНИ (2048x2048): ") + (optShadows ? "ВКЛ" : "ВЫКЛ"), mouseX, mouseY, mouseClicked)) optShadows = !optShadows;
        if (ui.button(px + 40, py + 120, 340, 40, std::string("NORMAL MAPPING: ") + (optNormalMap ? "ВКЛ" : "ВЫКЛ"), mouseX, mouseY, mouseClicked)) optNormalMap = !optNormalMap;
        if (ui.button(px + 40, py + 170, 340, 40, std::string("HDR / BLOOM / VIGNETTE: ") + (optPost ? "ВКЛ" : "ВЫКЛ"), mouseX, mouseY, mouseClicked)) optPost = !optPost;
        char vb[64];
        std::snprintf(vb, sizeof(vb), "ГРОМКОСТЬ: %.0f%% (клик +/-)", gAudio.getMasterVolume() * 100.0f);
        if (ui.button(px + 40, py + 220, 340, 40, vb, mouseX, mouseY, mouseClicked)) {
            float v = gAudio.getMasterVolume() + 0.25f;
            if (v > 1.05f) v = 0.0f;
            gAudio.setMasterVolume(v);
        }
        if (ui.button(px + 100, py + 300, 220, 42, "НАЗАД", mouseX, mouseY, mouseClicked))
            state = menuWasPlaying ? GameState::PAUSED : GameState::MAIN_MENU;
    } else if (state == GameState::INVENTORY) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.65f);
        float px = W * 0.5f - 260, py = 80, ph = H - 160;
        ui.rect(px, py, 520, ph, 0.06f, 0.06f, 0.06f, 0.94f);
        ui.border(px, py, 520, ph, 2.0f, 0.65f, 0.55f, 0.35f, 1.0f);
        ui.textCenter(W * 0.5f, py + 16, "ИНВЕНТАРЬ — " + std::to_string((int)money) + " RU", 1.2f, 0.95f, 0.8f, 0.4f);
        float iy = py + 62;
        for (auto& it : inv) {
            std::string lb = it.name + "  x" + std::to_string(it.qty) + "  (клик — использовать)";
            if (ui.button(px + 24, iy, 472, 38, lb, mouseX, mouseY, mouseClicked)) {
                if (it.id == "medkit") { hp = std::min(100.0f, hp + 55.0f); it.qty--; }
                else if (it.id == "bandage") { hp = std::min(100.0f, hp + 22.0f); it.qty--; }
                else if (it.id == "conserva") { hp = std::min(100.0f, hp + 18.0f); stamina = 100.0f; it.qty--; }
                else if (it.id == "vodka") { rad = 0.0f; it.qty--; }
                gAudio.playOneShot("click", 0.5f);
            }
            iy += 46;
        }
        inv.erase(std::remove_if(inv.begin(), inv.end(), [](const ItemSlot& s){ return s.qty <= 0; }), inv.end());
        if (ui.button(px + 160, py + ph - 56, 200, 40, "ЗАКРЫТЬ (I)", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
    } else if (state == GameState::PDA) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.72f);
        float px = W * 0.5f - 360, py = 70;
        ui.rect(px, py, 720, 560, 0.04f, 0.06f, 0.05f, 0.96f);
        ui.border(px, py, 720, 560, 3.0f, 0.42f, 0.56f, 0.40f, 1.0f);
        ui.text(px + 24, py + 18, "КПК — КАРТА КОРДОНА И ЗАДАНИЯ", 1.2f, 0.65f, 0.92f, 0.58f);
        renderMinimap(px + 24, py + 64, 340);
        ui.text(px + 390, py + 70, "АКТИВНЫЕ ЗАДАНИЯ:", 1.0f, 0.95f, 0.8f, 0.4f);
        ui.text(px + 390, py + 108, std::string(metWolf ? "[OK] " : "[ ] ") + "Поговорить с Волком (дом N2)", 0.9f, 0.85f, 0.85f, 0.8f);
        ui.text(px + 390, py + 140, std::string(world.artifactTaken ? "[OK] " : "[ ] ") + "Найти артефакт «Медуза»\n      (голубой маяк у аномалии)", 0.9f, 0.55f, 0.88f, 0.98f);
        ui.text(px + 390, py + 198, std::string(questMedusaDone ? "[OK] " : "[ ] ") + "Сдать артефакт Сидоровичу\n      (зелёный маркер на западе)", 0.9f, 0.55f, 0.95f, 0.55f);
        ui.text(px + 24, py + 425, "ОБОЗНАЧЕНИЯ:  Зелёный = Сидорович (бункер в холме на западе)\nЖёлтый = сталкеры  |  Голубой = артефакт  |  Белый = ты", 0.85f, 0.72f, 0.78f, 0.70f);
        if (ui.button(px + 260, py + 500, 200, 40, "ЗАКРЫТЬ (TAB)", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
    } else if (state == GameState::DIALOG) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.52f);
        float px = W * 0.5f - 310, py = H - 280;
        ui.rect(px, py, 620, 250, 0.06f, 0.06f, 0.055f, 0.94f);
        ui.border(px, py, 620, 250, 2.0f, 0.65f, 0.55f, 0.35f, 1.0f);
        if (activeNPC == "sidorovich") {
            ui.text(px + 24, py + 18, "СИДОРОВИЧ (Торговец):", 1.15f, 0.95f, 0.78f, 0.38f);
            ui.text(px + 24, py + 54, "Короче, Меченый, я тебя спас и в благородство играть не буду.\nПринесёшь артефакт «Медуза» — хорошо заплачу!", 0.92f, 0.88f, 0.84f, 0.78f);
            if (ui.button(px + 24, py + 120, 270, 40, "ОТКРЫТЬ ТОРГОВЛЮ", mouseX, mouseY, mouseClicked)) state = GameState::TRADE;
            bool hasM = false;
            for (auto& it : inv) if (it.id == "af_medusa" && it.qty > 0) hasM = true;
            if (hasM && ui.button(px + 310, py + 120, 286, 40, "СДАТЬ «МЕДУЗУ» (+2500 RU)", mouseX, mouseY, mouseClicked)) {
                for (auto& it : inv) if (it.id == "af_medusa") it.qty--;
                inv.erase(std::remove_if(inv.begin(), inv.end(), [](const ItemSlot& s){ return s.qty <= 0; }), inv.end());
                money += 2500; questMedusaDone = true;
                gAudio.playOneShot("pda", 0.7f);
                showToast("Задание выполнено! Сидорович выдал 2500 RU.");
                state = GameState::PLAYING;
            }
            if (ui.button(px + 24, py + 180, 220, 40, "УЙТИ", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
        } else if (activeNPC == "wolf") {
            ui.text(px + 24, py + 18, "ВОЛК (Лидер новичков):", 1.15f, 0.95f, 0.78f, 0.38f);
            ui.text(px + 24, py + 54, "Привет, сталкер! Бункер Сидоровича прямо на запад по дороге,\nспуск в холме. А за северным забором фонит Электра — бери болты!", 0.92f, 0.88f, 0.84f, 0.78f);
            if (ui.button(px + 24, py + 150, 240, 40, "ПОНЯТНО, СПАСИБО", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
        } else {
            ui.text(px + 24, py + 18, "СТАЛКЕР:", 1.15f, 0.95f, 0.78f, 0.38f);
            ui.text(px + 24, py + 54, "Тихо пока на Кордоне. Держись костра, ночью собаки воют.\nЕсли нужен хабар — загляни к сараю за костром.", 0.92f, 0.88f, 0.84f, 0.78f);
            if (ui.button(px + 24, py + 150, 220, 40, "БЫВАЙ", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
        }
    } else if (state == GameState::TRADE) {
        ui.rect(0, 0, W, H, 0, 0, 0, 0.72f);
        float px = W * 0.5f - 360, py = 70;
        ui.rect(px, py, 720, 560, 0.06f, 0.06f, 0.055f, 0.96f);
        ui.border(px, py, 720, 560, 2.0f, 0.65f, 0.55f, 0.35f, 1.0f);
        ui.text(px + 24, py + 18, "ТОРГОВЛЯ С СИДОРОВИЧЕМ  |  Твои деньги: " + std::to_string((int)money) + " RU", 1.15f, 0.95f, 0.8f, 0.4f);
        ui.text(px + 24, py + 56, "ТОВАР СИДОРОВИЧА (клик — купить):", 0.9f, 0.85f, 0.82f, 0.72f);
        float ty = py + 88;
        for (auto& it : traderInv) {
            std::string lb = it.name + "  (" + std::to_string(it.price) + " RU) x" + std::to_string(it.qty);
            if (it.qty > 0 && ui.button(px + 24, ty, 330, 38, lb, mouseX, mouseY, mouseClicked)) {
                if (money >= it.price) {
                    money -= it.price; it.qty--;
                    if (it.id == "ammo9") ammoPM += 16;
                    else if (it.id == "ammo545") ammoAK += 30;
                    else addInvItem(inv, it.id, it.name, 1, it.price);
                    gAudio.playOneShot("click", 0.6f);
                } else showToast("Недостаточно денег!");
            }
            ty += 46;
        }
        ui.text(px + 375, py + 56, "ТВОЙ РЮКЗАК (клик — продать 65%):", 0.9f, 0.85f, 0.82f, 0.72f);
        float py2 = py + 88;
        for (auto& it : inv) {
            int sp = (int)(it.price * 0.65f);
            std::string lb = it.name + "  (+" + std::to_string(sp) + " RU) x" + std::to_string(it.qty);
            if (it.qty > 0 && ui.button(px + 375, py2, 320, 38, lb, mouseX, mouseY, mouseClicked)) {
                money += sp; it.qty--; gAudio.playOneShot("click", 0.6f);
            }
            py2 += 46;
        }
        inv.erase(std::remove_if(inv.begin(), inv.end(), [](const ItemSlot& s){ return s.qty <= 0; }), inv.end());
        if (ui.button(px + 260, py + 495, 200, 42, "ЗАВЕРШИТЬ", mouseX, mouseY, mouseClicked)) state = GameState::PLAYING;
    } else if (state == GameState::DEAD) {
        ui.rect(0, 0, W, H, 0.2f, 0.02f, 0.02f, 0.78f);
        ui.textCenter(W * 0.5f, H * 0.4f, "ПОГИБ В ЗОНЕ", 2.0f, 0.95f, 0.25f, 0.20f);
        if (ui.button(W * 0.5f - 130, H * 0.55f, 260, 44, "НАЧАТЬ ЗАНОВО", mouseX, mouseY, mouseClicked)) {
            resetNewGame(); state = GameState::PLAYING;
        }
    }

    ui.flush();
    mouseClicked = false;
    rightClicked = false;
}

void Game::render() {
    if (fbW < 64 || fbH < 64) return;
    renderShadowPass();

    Vec3 camPos, camTarget;
    float fov = 1.08f;
    if (state == GameState::MAIN_MENU) {
        float a = std::sin(timeSec * 0.14f);
        camPos    = { 32.0f + a * 8.0f, 11.5f + std::cos(timeSec * 0.1f) * 1.5f, 16.0f - a * 4.0f };
        camTarget = { -4.0f, 1.5f, -3.5f };
    } else {
        float eyeH = keys[VK_CONTROL] ? 1.1f : 1.68f;
        camPos = { playerPos.x, playerPos.y + eyeH, playerPos.z };
        float ep = pitch + recoil * 0.7f;
        Vec3 dir = { std::sin(yaw) * std::cos(ep), std::sin(ep), std::cos(yaw) * std::cos(ep) };
        camTarget = camPos + dir * 10.0f;
    }

    renderWorldPass(camPos, camTarget, fov);
    renderWeaponViewmodel();
    renderPostPass();
    renderUI();
}