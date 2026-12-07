#include "audio.h"
#include <3ds.h>
#include <cstring>
#include <map>

namespace audio {

struct Clip { int16_t* data = nullptr; u32 samples = 0; int rate = 11025; };
static std::map<int, Clip> clips;
static bool ok = false;
static const int ONESHOT_FIRST = 0, ONESHOT_COUNT = 10, LOOP_FIRST = 10;
static const int RAG_CH = 12, NUM_CH = 13;
static ndspWaveBuf waves[NUM_CH];
static int nextChannel = 0;
static bool loopOn[2] = {false, false};

bool init(const NV2Data& data) {
    if (R_FAILED(ndspInit())) return false;
    ok = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (auto& s : data.sounds) {
        if (s.pcm.empty()) continue;
        Clip c;
        c.samples = (u32)s.pcm.size();
        c.rate = s.rate;
        c.data = (int16_t*)linearAlloc(c.samples * sizeof(int16_t));
        if (!c.data) continue;
        memcpy(c.data, s.pcm.data(), c.samples * sizeof(int16_t));
        DSP_FlushDataCache(c.data, c.samples * sizeof(int16_t));
        clips[s.id] = c;
    }
    for (int ch = 0; ch < NUM_CH; ++ch) {
        ndspChnReset(ch);
        ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
        ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
        float mix[12] = {0};
        mix[0] = mix[1] = 0.8f;
        ndspChnSetMix(ch, mix);
    }
    return true;
}

static void start(int ch, const Clip& c, bool looping, float vol) {
    ndspChnWaveBufClear(ch);
    ndspChnSetRate(ch, (float)c.rate);
    float mix[12] = {0};
    mix[0] = mix[1] = 0.8f * vol;
    ndspChnSetMix(ch, mix);
    ndspWaveBuf& w = waves[ch];
    memset(&w, 0, sizeof w);
    w.data_vaddr = c.data;
    w.nsamples = c.samples;
    w.looping = looping;
    ndspChnWaveBufAdd(ch, &w);
}

void play(int id, float volume) {
    if (!ok) return;
    auto it = clips.find(id);
    if (it == clips.end()) return;
    // prefer an idle channel, otherwise steal round-robin
    int ch = -1;
    for (int i = 0; i < ONESHOT_COUNT; ++i) {
        int c = ONESHOT_FIRST + (nextChannel + i) % ONESHOT_COUNT;
        if (!ndspChnIsPlaying(c)) { ch = c; break; }
    }
    if (ch < 0) ch = ONESHOT_FIRST + nextChannel % ONESHOT_COUNT;
    nextChannel = (ch - ONESHOT_FIRST + 1) % ONESHOT_COUNT;
    start(ch, it->second, false, volume);
}

// The ragdoll has one sound clip in N (mc_ragdoll.gotoAndPlay): a new hit restarts it.
void playRag(int id) {
    if (!ok) return;
    auto it = clips.find(id);
    if (it != clips.end()) start(RAG_CH, it->second, false, 1.0f);
}

void loop(int slot, int id, bool on) {
    if (!ok || slot < 0 || slot > 1) return;
    if (on == loopOn[slot]) return;
    loopOn[slot] = on;
    int ch = LOOP_FIRST + slot;
    if (!on) { ndspChnWaveBufClear(ch); return; }
    auto it = clips.find(id);
    if (it != clips.end()) start(ch, it->second, true, 0.6f);
}

void stopAll() {
    if (!ok) return;
    for (int ch = 0; ch < NUM_CH; ++ch) ndspChnWaveBufClear(ch);
    loopOn[0] = loopOn[1] = false;
}

void exit() {
    if (!ok) return;
    stopAll();
    ndspExit();
    for (auto& kv : clips) linearFree(kv.second.data);
    clips.clear();
    ok = false;
}

}  // namespace audio
