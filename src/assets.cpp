#include "assets.h"
#include <mmsystem.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstring>

std::string gBasePath = ".";
AudioMixer gAudio;

std::string resolvePath(const std::string& rel) {
    std::string p1 = gBasePath + "/" + rel;
    if (GetFileAttributesA(p1.c_str()) != INVALID_FILE_ATTRIBUTES) return p1;
    std::string p2 = gBasePath + "/../" + rel;
    if (GetFileAttributesA(p2.c_str()) != INVALID_FILE_ATTRIBUTES) return p2;
    return rel;
}

GLuint createSolidTexture(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t px[4] = {r, g, b, a};
    GLuint id = 0; glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}

GLuint loadTextureTGA(const std::string& rel, bool clampEdge) {
    std::string path = resolvePath(rel);
    std::ifstream f(path, std::ios::binary);
    if (!f) return createSolidTexture(130, 125, 118, 255);
    uint8_t hdr[18];
    f.read((char*)hdr, 18);
    if (!f || hdr[2] != 2) return createSolidTexture(130, 125, 118, 255);
    int w = hdr[12] | (hdr[13] << 8);
    int h = hdr[14] | (hdr[15] << 8);
    int bpp = hdr[16];
    bool topDown = (hdr[17] & 0x20) != 0;
    if (w <= 0 || h <= 0 || (bpp != 24 && bpp != 32)) return createSolidTexture(130, 125, 118, 255);
    f.seekg(hdr[0], std::ios::cur);
    int ch = bpp / 8;
    std::vector<uint8_t> raw((size_t)w * h * ch);
    f.read((char*)raw.data(), (std::streamsize)raw.size());
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) {
        int dstY = topDown ? (h - 1 - y) : y;
        for (int x = 0; x < w; ++x) {
            size_t si = ((size_t)y * w + x) * ch;
            size_t di = ((size_t)dstY * w + x) * 4;
            rgba[di + 0] = raw[si + 2];
            rgba[di + 1] = raw[si + 1];
            rgba[di + 2] = raw[si + 0];
            rgba[di + 3] = (ch == 4) ? raw[si + 3] : 255;
        }
    }
    GLuint id = 0; glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampEdge ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampEdge ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    return id;
}

static std::string readAllText(const std::string& rel) {
    std::ifstream f(resolvePath(rel));
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

static GLuint compileShader(GLenum type, const std::string& src) {
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(s, 1024, nullptr, log);
        OutputDebugStringA(log);
    }
    return s;
}

GLuint loadShaderProgram(const std::string& vertRel, const std::string& fragRel) {
    std::string vs = readAllText(vertRel);
    std::string fs = readAllText(fragRel);
    if (vs.empty() || fs.empty()) return 0;
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    GLuint p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

bool FontAtlas::build(int pixelSize) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = texW;
    bmi.bmiHeader.biHeight = -texH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC hdc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { DeleteDC(hdc); return false; }
    SelectObject(hdc, bmp);
    std::memset(bits, 0, (size_t)texW * texH * 4);
    HFONT font = CreateFontW(-pixelSize, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             RUSSIAN_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    if (!font) font = CreateFontW(-pixelSize, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial");
    SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    TEXTMETRICW tm = {}; GetTextMetricsW(hdc, &tm);
    lineH = (float)tm.tmHeight + 2.0f;

    std::vector<uint32_t> cps;
    for (uint32_t c = 32; c <= 126; ++c) cps.push_back(c);
    for (uint32_t c = 0x0400; c <= 0x045F; ++c) cps.push_back(c);
    cps.push_back(0x00AB); cps.push_back(0x00BB); cps.push_back(0x2014); cps.push_back(0x2116); cps.push_back(0x2022);

    int cx = 4, cy = 4;
    for (uint32_t cp : cps) {
        wchar_t wch[2] = { (wchar_t)cp, 0 };
        SIZE sz = {}; GetTextExtentPoint32W(hdc, wch, 1, &sz);
        int gw = std::max(4, (int)sz.cx + 2);
        int gh = std::max(4, (int)tm.tmHeight + 2);
        if (cx + gw + 4 >= texW) { cx = 4; cy += gh + 4; }
        if (cy + gh + 4 >= texH) break;
        TextOutW(hdc, cx, cy, wch, 1);
        GlyphInfo gi;
        gi.u0 = (float)cx / texW;
        gi.v0 = (float)cy / texH;
        gi.u1 = (float)(cx + gw) / texW;
        gi.v1 = (float)(cy + gh) / texH;
        gi.w = (float)gw; gi.h = (float)gh;
        gi.adv = (float)sz.cx;
        gi.yoff = 0.0f;
        glyphs[cp] = gi;
        cx += gw + 4;
    }

    std::vector<uint8_t> alpha((size_t)texW * texH);
    const uint8_t* p = (const uint8_t*)bits;
    for (int i = 0; i < texW * texH; ++i) alpha[i] = p[i * 4 + 1];

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, texW, texH, 0, GL_RED, GL_UNSIGNED_BYTE, alpha.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(hdc);
    return true;
}

static uint32_t nextUTF8(const std::string& s, size_t& i) {
    uint8_t c = (uint8_t)s[i++];
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) return ((c & 0x1F) << 6) | ((uint8_t)s[i++] & 0x3F);
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        uint8_t c2 = (uint8_t)s[i++], c3 = (uint8_t)s[i++];
        return ((c & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F);
    }
    return '?';
}

float FontAtlas::measureUTF8(const std::string& s, float scale) const {
    float x = 0;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = nextUTF8(s, i);
        auto it = glyphs.find(cp);
        if (it != glyphs.end()) x += it->second.adv * scale;
        else x += 8.0f * scale;
    }
    return x;
}

bool AudioMixer::init() {
    WAVEFORMATEX wfx = {};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = 22050;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = 44100;
    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        return false;
    hWaveOut = hwo;
    std::memset(hdrs, 0, sizeof(hdrs));
    std::memset(buffers, 0, sizeof(buffers));
    for (int i = 0; i < NUM_BUFS; ++i) {
        WAVEHDR* wh = (WAVEHDR*)hdrs[i];
        wh->lpData = (LPSTR)buffers[i];
        wh->dwBufferLength = BUF_SAMPLES * 2;
        waveOutPrepareHeader(hwo, wh, sizeof(WAVEHDR));
        fillBuffer(i);
        waveOutWrite(hwo, wh, sizeof(WAVEHDR));
    }
    ready = true;
    return true;
}

void AudioMixer::shutdown() {
    if (!ready) return;
    HWAVEOUT hwo = (HWAVEOUT)hWaveOut;
    waveOutReset(hwo);
    for (int i = 0; i < NUM_BUFS; ++i) waveOutUnprepareHeader(hwo, (WAVEHDR*)hdrs[i], sizeof(WAVEHDR));
    waveOutClose(hwo);
    ready = false;
}

void AudioMixer::loadClip(const std::string& name, const std::string& rel) {
    std::ifstream f(resolvePath(rel), std::ios::binary);
    if (!f) return;
    char id[4]; f.read(id, 4);
    if (std::strncmp(id, "RIFF", 4) != 0) return;
    uint32_t tmp; f.read((char*)&tmp, 4); f.read(id, 4);
    SoundClip clip;
    while (f.read(id, 4)) {
        uint32_t sz = 0; f.read((char*)&sz, 4);
        if (std::strncmp(id, "fmt ", 4) == 0) {
            uint16_t fmt, ch; uint32_t sr;
            f.read((char*)&fmt, 2); f.read((char*)&ch, 2); f.read((char*)&sr, 4);
            clip.sampleRate = (int)sr;
            if (sz > 8) f.seekg(sz - 8, std::ios::cur);
        } else if (std::strncmp(id, "data", 4) == 0) {
            clip.samples.resize(sz / 2);
            f.read((char*)clip.samples.data(), sz);
            break;
        } else {
            f.seekg(sz, std::ios::cur);
        }
    }
    if (!clip.samples.empty()) clips[name] = std::move(clip);
}

void AudioMixer::playOneShot(const std::string& name, float gain) {
    auto it = clips.find(name);
    if (it == clips.end() || it->second.samples.empty()) return;
    if (active.size() > 16) active.erase(active.begin());
    active.push_back({&it->second, 0, gain, false});
}

void AudioMixer::setLoopGains(float w, float b, float fi) {
    windG = w; bunkerG = b; fireG = fi;
}

void AudioMixer::fillBuffer(int idx) {
    auto sampleLoop = [&](const char* nm, size_t& pos, float g) -> float {
        auto it = clips.find(nm);
        if (it == clips.end() || it->second.samples.empty() || g <= 0.001f) return 0.0f;
        const auto& s = it->second.samples;
        float v = s[pos % s.size()] / 32768.0f;
        pos = (pos + 1) % s.size();
        return v * g;
    };
    for (int i = 0; i < BUF_SAMPLES; ++i) {
        float acc = 0.0f;
        acc += sampleLoop("wind", windPos, windG);
        acc += sampleLoop("bunker", bunkerPos, bunkerG);
        acc += sampleLoop("fire", firePos, fireG);
        for (auto& v : active) {
            if (v.pos < v.clip->samples.size()) {
                acc += (v.clip->samples[v.pos++] / 32768.0f) * v.gain;
            }
        }
        acc *= masterVol;
        if (acc > 0.98f) acc = 0.98f;
        if (acc < -0.98f) acc = -0.98f;
        buffers[idx][i] = (int16_t)(acc * 32767.0f);
    }
    active.erase(std::remove_if(active.begin(), active.end(),
        [](const Voice& v){ return v.pos >= v.clip->samples.size(); }), active.end());
}

void AudioMixer::update() {
    if (!ready) return;
    HWAVEOUT hwo = (HWAVEOUT)hWaveOut;
    for (int i = 0; i < NUM_BUFS; ++i) {
        WAVEHDR* wh = (WAVEHDR*)hdrs[i];
        if (wh->dwFlags & WHDR_DONE) {
            fillBuffer(i);
            waveOutWrite(hwo, wh, sizeof(WAVEHDR));
        }
    }
}