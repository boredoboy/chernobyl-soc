#include "ui.h"
#include <cmath>
#include <cstdint>

bool UIRenderer::init() {
    shader = loadShaderProgram("gamedata/shaders/r2_ui.vert", "gamedata/shaders/r2_ui.frag");
    if (!font.build(20)) return false;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UIVertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UIVertex), (void*)(2*sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UIVertex), (void*)(4*sizeof(float)));
    glBindVertexArray(0);
    return shader != 0;
}

void UIRenderer::shutdown() {
    if (font.tex) { glDeleteTextures(1, &font.tex); font.tex = 0; }
    if (vbo) { glDeleteBuffers(1, &vbo); vbo = 0; }
    if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
    if (shader) { glDeleteProgram(shader); shader = 0; }
}

void UIRenderer::begin(int w, int h) {
    screenW = w; screenH = h;
    verts.clear();
    currentMode = -1;
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(shader);
    glUniform2f(glGetUniformLocation(shader, "uScreenSize"), (float)w, (float)h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, font.tex);
    glUniform1i(glGetUniformLocation(shader, "uTex"), 0);
}

void UIRenderer::setMode(int mode) {
    if (currentMode != mode) {
        flush();
        currentMode = mode;
        glUniform1i(glGetUniformLocation(shader, "uMode"), mode);
    }
}

void UIRenderer::rect(float x, float y, float w, float h, float r, float g, float b, float a) {
    setMode(0);
    verts.push_back({x,y,0,0,r,g,b,a}); verts.push_back({x+w,y,0,0,r,g,b,a}); verts.push_back({x+w,y+h,0,0,r,g,b,a});
    verts.push_back({x,y,0,0,r,g,b,a}); verts.push_back({x+w,y+h,0,0,r,g,b,a}); verts.push_back({x,y+h,0,0,r,g,b,a});
}

void UIRenderer::border(float x, float y, float w, float h, float t, float r, float g, float b, float a) {
    rect(x, y, w, t, r, g, b, a);
    rect(x, y+h-t, w, t, r, g, b, a);
    rect(x, y, t, h, r, g, b, a);
    rect(x+w-t, y, t, h, r, g, b, a);
}

void UIRenderer::line(float x0, float y0, float x1, float y1, float thick, float r, float g, float b, float a) {
    setMode(0);
    float dx = x1-x0, dy = y1-y0, l = std::sqrt(dx*dx+dy*dy);
    if (l < 0.001f) return;
    float nx = -dy/l * thick*0.5f, ny = dx/l * thick*0.5f;
    verts.push_back({x0+nx,y0+ny,0,0,r,g,b,a}); verts.push_back({x1+nx,y1+ny,0,0,r,g,b,a}); verts.push_back({x1-nx,y1-ny,0,0,r,g,b,a});
    verts.push_back({x0+nx,y0+ny,0,0,r,g,b,a}); verts.push_back({x1-nx,y1-ny,0,0,r,g,b,a}); verts.push_back({x0-nx,y0-ny,0,0,r,g,b,a});
}

static uint32_t utf8Dec(const std::string& s, size_t& i) {
    uint8_t c = (uint8_t)s[i++];
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) return ((c & 0x1F) << 6) | ((uint8_t)s[i++] & 0x3F);
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        uint8_t c2 = (uint8_t)s[i++], c3 = (uint8_t)s[i++];
        return ((c & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F);
    }
    return '?';
}

void UIRenderer::text(float x, float y, const std::string& s, float scale, float r, float g, float b, float a) {
    setMode(1);
    float cx = x; size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = utf8Dec(s, i);
        if (cp == '\n') { cx = x; y += font.lineH * scale; continue; }
        auto it = font.glyphs.find(cp);
        if (it == font.glyphs.end()) { cx += 8*scale; continue; }
        const GlyphInfo& gi = it->second;
        float gw = gi.w * scale, gh = gi.h * scale;
        verts.push_back({cx,y,gi.u0,gi.v0,r,g,b,a});
        verts.push_back({cx+gw,y,gi.u1,gi.v0,r,g,b,a});
        verts.push_back({cx+gw,y+gh,gi.u1,gi.v1,r,g,b,a});
        verts.push_back({cx,y,gi.u0,gi.v0,r,g,b,a});
        verts.push_back({cx+gw,y+gh,gi.u1,gi.v1,r,g,b,a});
        verts.push_back({cx,y+gh,gi.u0,gi.v1,r,g,b,a});
        cx += gi.adv * scale;
    }
}

void UIRenderer::textCenter(float cx, float y, const std::string& s, float scale, float r, float g, float b, float a) {
    float w = font.measureUTF8(s, scale);
    text(cx - w*0.5f, y, s, scale, r, g, b, a);
}

bool UIRenderer::button(float x, float y, float w, float h, const std::string& label, float mx, float my, bool clicked) {
    bool hov = (mx >= x && mx <= x+w && my >= y && my <= y+h);
    rect(x, y, w, h, hov ? 0.25f : 0.08f, hov ? 0.21f : 0.075f, hov ? 0.14f : 0.065f, hov ? 0.90f : 0.78f);
    border(x, y, w, h, 1.5f, hov ? 0.94f : 0.45f, hov ? 0.72f : 0.40f, hov ? 0.30f : 0.32f, 0.95f);
    textCenter(x + w*0.5f, y + (h - font.lineH)*0.5f, label, 1.0f,
               hov ? 1.0f : 0.88f, hov ? 0.88f : 0.82f, hov ? 0.55f : 0.68f, 1.0f);
    return hov && clicked;
}

void UIRenderer::flush() {
    if (verts.empty()) return;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size()*sizeof(UIVertex)), verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
    glBindVertexArray(0);
    verts.clear();
}