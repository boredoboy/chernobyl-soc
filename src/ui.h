#pragma once
#include "gl_loader.h"
#include "assets.h"
#include <vector>
#include <string>

struct UIVertex {
    float x, y, u, v, r, g, b, a;
};

class UIRenderer {
public:
    FontAtlas font;
    GLuint shader = 0;
    GLuint vao = 0, vbo = 0;
    int screenW = 1280, screenH = 720;

    bool init();
    void shutdown();
    void begin(int w, int h);
    void rect(float x, float y, float w, float h, float r, float g, float b, float a);
    void border(float x, float y, float w, float h, float t, float r, float g, float b, float a);
    void text(float x, float y, const std::string& s, float scale, float r, float g, float b, float a = 1.0f);
    void textCenter(float cx, float y, const std::string& s, float scale, float r, float g, float b, float a = 1.0f);
    bool button(float x, float y, float w, float h, const std::string& label, float mx, float my, bool clicked);
    void line(float x0, float y0, float x1, float y1, float thick, float r, float g, float b, float a);
    void flush();
private:
    std::vector<UIVertex> verts;
    int currentMode = -1;
    void setMode(int mode);
};