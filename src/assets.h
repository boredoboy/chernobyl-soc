#pragma once
#include "gl_loader.h"
#include <mmsystem.h>
#include <string>
#include <vector>
#include <map>
#include <cstdint>

extern std::string gBasePath;

void initEmbeddedAssets();
bool loadAssetBytes(const std::string& rel, std::vector<uint8_t>& out);
std::string resolvePath(const std::string& rel);
GLuint loadTextureTGA(const std::string& rel, bool clampEdge = false);
GLuint createSolidTexture(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255);
GLuint loadShaderProgram(const std::string& vertRel, const std::string& fragRel);
void logDiag(const std::string& line);

struct GlyphInfo {
    float u0, v0, u1, v1;
    float w, h, adv, yoff;
};

struct FontAtlas {
    GLuint tex = 0;
    int texW = 1024, texH = 512;
    float lineH = 22.0f;
    std::map<uint32_t, GlyphInfo> glyphs;
    bool build(int pixelSize = 20);
    float measureUTF8(const std::string& s, float scale = 1.0f) const;
};

struct SoundClip {
    std::vector<int16_t> samples;
    int sampleRate = 22050;
};

class AudioMixer {
public:
    bool init();
    void shutdown();
    void loadClip(const std::string& name, const std::string& rel);
    void playOneShot(const std::string& name, float gain = 0.8f);
    void setLoopGains(float windGain, float bunkerGain, float fireGain, float guitarGain);
    void setMasterVolume(float v) { masterVol = v; }
    float getMasterVolume() const { return masterVol; }
    void update();
private:
    struct Voice { const SoundClip* clip; size_t pos; float gain; bool loop; };
    std::map<std::string, SoundClip> clips;
    std::vector<Voice> active;
    float windG = 0.35f, bunkerG = 0.0f, fireG = 0.0f, guitarG = 0.2f;
    size_t windPos = 0, bunkerPos = 0, firePos = 0, guitarPos = 0;
    float masterVol = 0.78f;
    HWAVEOUT hWaveOut = nullptr;
    static const int NUM_BUFS = 3;
    static const int BUF_SAMPLES = 2048;
    int16_t buffers[NUM_BUFS][BUF_SAMPLES];
    WAVEHDR hdrs[NUM_BUFS];
    bool ready = false;
    void fillBuffer(int idx);
};

extern AudioMixer gAudio;