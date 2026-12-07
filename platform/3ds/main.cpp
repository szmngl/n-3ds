// N for Nintendo 3DS: unofficial port of Metanet Software's N v2.0.
// Game data (levels, sounds) is read from the user's own Nv2-PC.exe at runtime.
#include <3ds.h>
#include <citro2d.h>
#include <sys/stat.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "../../src/nv2data.h"
#include "../../src/sim.h"
#include "audio.h"
#include "gfx.h"
#include "../../src/swf.h"
#include "render.h"

static const char* DATA_DIR = "sdmc:/3ds/n3ds";
static const char* DATA_FILES[] = {"sdmc:/3ds/n3ds/Nv2-PC.exe", "sdmc:/3ds/n3ds/n.swf", "sdmc:/3ds/Nv2-PC.exe", "sdmc:/Nv2-PC.exe"};
static const char* SAVE_FILE = "sdmc:/3ds/n3ds/save.txt";

static const int TICKS_START = 90 * 40, TICKS_PER_GOLD = 2 * 40;
static const float ZOOMS[] = {0.62f, 0.8f, 1.0f};

static C3D_RenderTarget *gTop, *gBot;
static C2D_TextBuf gText;
static const u32 BG = C2D_Color32(202, 202, 208, 255), TILE = C2D_Color32(0x79, 0x79, 0x88, 255);
static const u32 INK = C2D_Color32(20, 20, 26, 255), WHITE = C2D_Color32(255, 255, 255, 255);

static void text(float x, float y, float scale, u32 color, const char* s, u32 flags = 0) {
    C2D_Text t;
    C2D_TextParse(&t, gText, s);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0.9f, scale, scale, color);
}

static void box(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0.8f, w, h, c); }

static void panel(float x, float y, float w, float h) {
    box(x, y, w, h, C2D_Color32(30, 30, 38, 215));
    box(x, y, w, 2, C2D_Color32(240, 205, 60, 255));
}

static std::string episodeLabel(int set) {
    char b[8];
    if (set < 100) snprintf(b, sizeof b, "%02d", set);
    else snprintf(b, sizeof b, "%c%d", 'a' + (set - 100) / 10, set % 10);
    return b;
}

// ------------------------------------------------------------------ save data
static std::map<int, int> gBest;  // episode -> best ticks remaining
static void loadSave() {
    FILE* f = fopen(SAVE_FILE, "r");
    if (!f) return;
    int e, t;
    while (fscanf(f, "%d %d", &e, &t) == 2) gBest[e] = t;
    fclose(f);
}
static void writeSave() {
    mkdir(DATA_DIR, 0777);
    FILE* f = fopen(SAVE_FILE, "w");
    if (!f) return;
    for (auto& kv : gBest) fprintf(f, "%d %d\n", kv.first, kv.second);
    fclose(f);
}

// ------------------------------------------------------------------ game state
struct Game {
    enum Phase { PRE, PLAY, DEAD, WON, PAUSED, EPISODE_DONE };
    NV2Data* data = nullptr;
    int episode = 0, levelInEp = 0;
    std::vector<int> levels;
    LevelData lv;
    std::unique_ptr<Sim> sim;
    Phase phase = PRE, pausedFrom = PRE;
    int startTicks = TICKS_START, curTicks = TICKS_START;
    int phaseTicks = 0, goldLeft = 0, goldTimer = 0;
    double acc = 0;
    V2 prevPos, curPos;
    float anim = 0;
    int zoomIdx = 1;
    bool quit = false;

    bool loadLevel() {
        const LevelRecord& r = data->levels[levels[levelInEp]];
        lv = LevelData();
        lv.name = r.name;
        if (!parseLevel(r.map.data(), r.map.size(), lv)) return false;
        sim.reset(new Sim(lv));
        phase = PRE;
        curTicks = startTicks;
        phaseTicks = 0;
        acc = 0;
        render::fxClear();
        prevPos = curPos = sim->ninja.pos;
        audio::stopAll();
        return true;
    }

    void startEpisode(int ep, const std::vector<int>& lvls) {
        episode = ep;
        levels = lvls;
        levelInEp = 0;
        startTicks = TICKS_START;
        quit = false;
        loadLevel();
    }

    void handleSfx() {
        for (int id : sim->sfx) audio::play(id);
        sim->sfx.clear();
        if (!sim->ragSfx.empty()) audio::playRag(sim->ragSfx.back());
        sim->ragSfx.clear();
        const Ninja& n = sim->ninja;
        bool skid = n.state == Ninja::SKIDDING && std::fabs(n.vel.x) > 0.5;
        audio::loop(0, snd::SKID, skid);
        audio::loop(1, snd::WALLSLIDE, n.state == Ninja::WALLSLIDING && n.vel.y > 0.2);
    }

    void tickOnce(const Input& in) {
        prevPos = sim->ninja.pos;
        sim->tick(in);
        if (phase == PLAY) {
            if (--curTicks <= 0) { curTicks = 0; sim->timeUp(); }
        }
        render::fxTick(*sim);
        curPos = sim->ninja.pos;
        anim += (float)(std::fabs(sim->ninja.vel.x) * 0.35);
        handleSfx();
        ++phaseTicks;
        if (phase == PLAY && sim->ninja.isDead()) { phase = DEAD; phaseTicks = 0; audio::loop(0, 0, false); audio::loop(1, 0, false); }
        else if (phase == PLAY && sim->won) { phase = WON; phaseTicks = 0; goldLeft = sim->goldCollected; goldTimer = 0; }
        if (phase == WON && goldLeft > 0 && ++goldTimer >= 3) {  // gold flows into the time bar
            goldTimer = 0;
            --goldLeft;
            curTicks += TICKS_PER_GOLD;
            audio::play(snd::GOLD, 0.5f);
        }
    }

    void finishLevel() {
        curTicks += goldLeft * TICKS_PER_GOLD;
        goldLeft = 0;
        startTicks = curTicks;
        if (++levelInEp >= (int)levels.size()) {
            phase = EPISODE_DONE;
            auto it = gBest.find(episode);
            if (it == gBest.end() || curTicks > it->second) { gBest[episode] = curTicks; writeSave(); }
            audio::stopAll();
            return;
        }
        loadLevel();
    }

    void update(u32 down, u32 held) {
        Input in;
        in.left = held & (KEY_DLEFT | KEY_CPAD_LEFT);
        in.right = held & (KEY_DRIGHT | KEY_CPAD_RIGHT);
        in.jump = held & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_DUP);
        if (down & KEY_L) zoomIdx = std::max(0, zoomIdx - 1);
        if (down & KEY_R) zoomIdx = std::min(2, zoomIdx + 1);

        switch (phase) {
            case PRE:
                if (down & KEY_START) { pausedFrom = PRE; phase = PAUSED; return; }
                if (in.left || in.right || (down & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_DUP))) { phase = PLAY; phaseTicks = 0; }
                else return;
                break;
            case PAUSED:
                if (down & (KEY_START | KEY_A)) phase = pausedFrom;
                else if (down & KEY_X) loadLevel();
                else if (down & KEY_B) { quit = true; audio::stopAll(); }
                return;
            case EPISODE_DONE:
                if (down & (KEY_A | KEY_START | KEY_B)) quit = true;
                return;
            case PLAY:
                if (down & KEY_START) { pausedFrom = PLAY; phase = PAUSED; audio::loop(0, 0, false); audio::loop(1, 0, false); return; }
                if (down & KEY_SELECT) sim->suicide();
                break;
            case DEAD:
                if (phaseTicks > 12 && (down & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_SELECT))) { loadLevel(); return; }
                if (down & KEY_START) { pausedFrom = DEAD; phase = PAUSED; return; }
                in = Input();
                break;
            case WON:
                if (phaseTicks > 30 && (down & (KEY_A | KEY_B | KEY_X | KEY_Y))) { finishLevel(); return; }
                in = Input();
                break;
        }
        acc += 40.0 / 60.0;
        while (acc >= 1.0) {
            acc -= 1.0;
            tickOnce(in);
        }
        render::animate(*sim);
    }

    V2 viewFocus() const {
        double a = (phase == PLAY || phase == DEAD || phase == WON) ? acc : 1.0;
        V2 p = prevPos + (curPos - prevPos) * a;
        return p;
    }

    void drawTop() {
        float z = ZOOMS[zoomIdx];
        View v;
        v.zoom = z;
        V2 f = viewFocus();
        float vw = 400 / z, vh = 240 / z, ww = tiles::W * 24.0f, wh = tiles::H * 24.0f;
        v.camX = vw >= ww ? (ww - vw) / 2 : std::min(std::max((float)f.x - vw / 2, 0.0f), ww - vw);
        v.camY = vh >= wh ? (wh - vh) / 2 : std::min(std::max((float)f.y - vh / 2, 0.0f), wh - vh);
        render::drawTiles(*sim, v, TILE, false);
        render::drawFx(v, true);
        render::drawEntities(*sim, v, false);
        V2 np = prevPos + (curPos - prevPos) * ((phase == PLAY || phase == WON) ? acc : 1.0);
        render::drawNinja(*sim, v, np, anim);
        render::drawFx(v, false);

        // time bar (N style): full width = 90 seconds
        float frac = std::min(1.0f, curTicks / (float)TICKS_START);
        box(0, 0, 400, 6, C2D_Color32(60, 60, 70, 200));
        box(0, 0, 400 * frac, 6, curTicks < 10 * 40 ? C2D_Color32(230, 70, 60, 255) : C2D_Color32(240, 205, 60, 255));
        if (curTicks > TICKS_START) box(0, 6, 400 * std::min(1.0f, (curTicks - TICKS_START) / (float)TICKS_START), 2, C2D_Color32(255, 240, 170, 255));
        char b[96];
        snprintf(b, sizeof b, "%.1f", curTicks / 40.0);
        text(4, 9, 0.45f, INK, b);
        snprintf(b, sizeof b, "gold %d/%d", sim->goldCollected, sim->goldTotal);
        text(396, 9, 0.45f, INK, b, C2D_AlignRight);
        text(4, 224, 0.42f, INK, lv.name.c_str());

        if (phase == PRE) {
            panel(110, 92, 180, 46);
            text(200, 98, 0.5f, WHITE, lv.name.substr(0, 4).c_str(), C2D_AlignCenter);
            text(200, 116, 0.42f, WHITE, "move or jump to start", C2D_AlignCenter);
        } else if (phase == PAUSED) {
            panel(100, 70, 200, 96);
            text(200, 76, 0.55f, WHITE, "paused", C2D_AlignCenter);
            text(200, 100, 0.45f, WHITE, "A / START  resume", C2D_AlignCenter);
            text(200, 118, 0.45f, WHITE, "X  restart level", C2D_AlignCenter);
            text(200, 136, 0.45f, WHITE, "B  quit episode", C2D_AlignCenter);
        } else if (phase == DEAD && phaseTicks > 12) {
            panel(120, 100, 160, 34);
            text(200, 108, 0.45f, WHITE, "A  try again", C2D_AlignCenter);
        } else if (phase == WON && phaseTicks > 30) {
            panel(110, 100, 180, 34);
            text(200, 108, 0.45f, WHITE, levelInEp + 1 < (int)levels.size() ? "A  next level" : "A  finish episode", C2D_AlignCenter);
        } else if (phase == EPISODE_DONE) {
            panel(90, 70, 220, 90);
            snprintf(b, sizeof b, "episode %s complete", episodeLabel(episode).c_str());
            text(200, 78, 0.55f, WHITE, b, C2D_AlignCenter);
            snprintf(b, sizeof b, "time left %.2f", curTicks / 40.0);
            text(200, 104, 0.5f, WHITE, b, C2D_AlignCenter);
            auto it = gBest.find(episode);
            if (it != gBest.end()) { snprintf(b, sizeof b, "best %.2f", it->second / 40.0); text(200, 126, 0.45f, WHITE, b, C2D_AlignCenter); }
        }
    }

    void drawBottom() {
        View v;
        v.zoom = 320.0f / (tiles::W * 24.0f);
        v.camX = 0;
        v.camY = (tiles::H * 24.0f - 240 / v.zoom) / 2;
        render::drawTiles(*sim, v, TILE, true);
        render::drawFx(v, true);
        render::drawEntities(*sim, v, true);
        render::drawNinja(*sim, v, curPos, anim);
        render::drawFx(v, false);
        // where the top screen is looking
        float z = ZOOMS[zoomIdx];
        V2 f = viewFocus();
        float vw = 400 / z, vh = 240 / z, ww = tiles::W * 24.0f, wh = tiles::H * 24.0f;
        float cx = vw >= ww ? (ww - vw) / 2 : std::min(std::max((float)f.x - vw / 2, 0.0f), ww - vw);
        float cy = vh >= wh ? (wh - vh) / 2 : std::min(std::max((float)f.y - vh / 2, 0.0f), wh - vh);
        u32 c = C2D_Color32(240, 205, 60, 200);
        float x0 = v.sx(cx), y0 = v.sy(cy), w = vw * v.zoom, h = vh * v.zoom;
        box(x0, y0, w, 1, c); box(x0, y0 + h - 1, w, 1, c); box(x0, y0, 1, h, c); box(x0 + w - 1, y0, 1, h, c);
        char b[48];
        snprintf(b, sizeof b, "%s  %d/%d", episodeLabel(episode).c_str(), levelInEp + 1, (int)levels.size());
        text(316, 226, 0.4f, INK, b, C2D_AlignRight);
    }
};

// ------------------------------------------------------------------ menu
struct Menu {
    int sel = 0;
    std::vector<int> sets;                    // episode numbers in order
    std::map<int, std::vector<int>> levels;   // episode -> level indices
    std::unique_ptr<Sim> preview;
    int previewFor = -1;
    LevelData previewLv;

    void build(const NV2Data& d) {
        for (size_t i = 0; i < d.levels.size(); ++i) levels[d.levels[i].set].push_back((int)i);
        for (auto& kv : levels) {
            auto& v = kv.second;
            std::sort(v.begin(), v.end(), [&](int a, int b) { return d.levels[a].index < d.levels[b].index; });
            sets.push_back(kv.first);
        }
    }

    // returns episode index to start, or -1
    int update(u32 down, const NV2Data&) {
        const int cols = 10, n = (int)sets.size();
        if (down & KEY_DRIGHT) sel = std::min(n - 1, sel + 1);
        if (down & KEY_DLEFT) sel = std::max(0, sel - 1);
        if (down & KEY_DDOWN) sel = std::min(n - 1, sel + cols);
        if (down & KEY_DUP) sel = std::max(0, sel - cols);
        if (down & KEY_R) sel = std::min(n - 1, sel + cols * 4);
        if (down & KEY_L) sel = std::max(0, sel - cols * 4);
        if (down & KEY_TOUCH) {
            touchPosition t;
            hidTouchRead(&t);
            int i = (t.py / 20) * cols + t.px / 32 + scroll() * cols;
            if (i >= 0 && i < n) {
                if (i == sel) return sel;
                sel = i;
            }
        }
        if (down & KEY_A) return sel;
        return -1;
    }

    int scroll() const {  // 12 visible rows
        int rows = ((int)sets.size() + 9) / 10, row = sel / 10;
        int top = std::max(0, std::min(row - 5, rows - 12));
        return top;
    }

    void drawTop(const NV2Data& d) {
        int ep = sets[sel];
        if (previewFor != sel) {
            previewLv = LevelData();
            const LevelRecord& r = d.levels[levels[ep][0]];
            previewLv.name = r.name;
            if (parseLevel(r.map.data(), r.map.size(), previewLv)) preview.reset(new Sim(previewLv));
            else preview.reset();
            previewFor = sel;
        }
        if (preview) {
            View v;
            v.zoom = 0.38f;
            v.camX = (tiles::W * 24.0f - 400 / v.zoom) / 2;
            v.camY = -18 / v.zoom;
            box(v.sx(0), v.sy(0), tiles::W * 24.0f * v.zoom, tiles::H * 24.0f * v.zoom, BG);
            render::drawTiles(*preview, v, TILE, true);
            render::drawEntities(*preview, v, true);
            render::drawNinja(*preview, v, preview->ninja.pos, 0);
        }
        box(0, 0, 400, 16, C2D_Color32(30, 30, 38, 230));
        char b[96];
        snprintf(b, sizeof b, "N  -  episode %s", episodeLabel(ep).c_str());
        text(4, 1, 0.45f, WHITE, b);
        auto it = gBest.find(ep);
        if (it != gBest.end()) {
            snprintf(b, sizeof b, "best %.2f", it->second / 40.0);
            text(396, 1, 0.45f, C2D_Color32(240, 205, 60, 255), b, C2D_AlignRight);
        }
        box(0, 222, 400, 18, C2D_Color32(30, 30, 38, 230));
        text(4, 224, 0.42f, WHITE, previewLv.name.c_str());
    }

    void drawBottom() {
        const int cols = 10, top = scroll();
        for (int r = 0; r < 12; ++r)
            for (int c = 0; c < cols; ++c) {
                int i = (top + r) * cols + c;
                if (i >= (int)sets.size()) continue;
                float x = c * 32.0f, y = r * 20.0f;
                bool done = gBest.count(sets[i]) > 0;
                u32 bg = i == sel ? C2D_Color32(240, 205, 60, 255) : done ? C2D_Color32(150, 150, 165, 255) : C2D_Color32(180, 180, 190, 255);
                box(x + 1, y + 1, 30, 18, bg);
                text(x + 16, y + 3, 0.45f, INK, episodeLabel(sets[i]).c_str(), C2D_AlignCenter);
            }
    }
};

// ------------------------------------------------------------------ main
int main() {
    gfxInitDefault();
    osSetSpeedupEnable(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(16384);
    C2D_Prepare();
    gTop = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    gBot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    gText = C2D_TextBufNew(4096);
    render::init();

    auto frameMessage = [](const char* title, const char* body) {
        C2D_TextBufClear(gText);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TargetClear(gTop, BG);
        C2D_SceneBegin(gTop);
        text(200, 80, 0.8f, INK, title, C2D_AlignCenter);
        text(200, 120, 0.45f, INK, body, C2D_AlignCenter);
        C2D_TargetClear(gBot, BG);
        C2D_SceneBegin(gBot);
        C3D_FrameEnd(0);
    };

    frameMessage("N", "loading level data...");
    NV2Data data;
    bool loaded = false;
    std::string err;
    for (const char* p : DATA_FILES) {
        if (data.loadFromFile(p, true, true)) { loaded = true; break; }
        if (err.empty() || data.error.find("can't open") == std::string::npos) err = data.error;
    }
    bool sound = false;
    static swf::Movie movie;
    if (loaded) {
        data.decodeSounds();
        sound = audio::init(data);
        for (auto& s : data.sounds) { std::vector<int16_t>().swap(s.pcm); }  // audio keeps its own copies
        if (movie.load(std::move(data.gfxSwf)) && gfx::init(&movie)) {
            static auto bar = [](float f) {
                C2D_TextBufClear(gText);
                C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
                C2D_TargetClear(gTop, BG);
                C2D_SceneBegin(gTop);
                text(200, 80, 0.8f, INK, "N", C2D_AlignCenter);
                text(200, 120, 0.45f, INK, "drawing N's graphics...", C2D_AlignCenter);
                box(100, 150, 200, 6, C2D_Color32(121, 121, 137, 255));
                box(100, 150, 200 * f, 6, C2D_Color32(240, 205, 60, 255));
                C2D_TargetClear(gBot, BG);
                C2D_SceneBegin(gBot);
                C3D_FrameEnd(0);
            };
            gfx::bakeAll([](float f) { bar(f); });
        }
    }

    if (!loaded) {
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) break;
            std::string body = "Copy Nv2-PC.exe (N v2.0 for PC, free from\nmetanetsoftware.com) to sdmc:/3ds/n3ds/\n\n" + err + "\n\nSTART to exit";
            frameMessage("N needs its game file", body.c_str());
        }
    } else {
        loadSave();
        Menu menu;
        menu.build(data);
        Game game;
        game.data = &data;
        bool inGame = false;
        while (aptMainLoop()) {
            hidScanInput();
            u32 down = hidKeysDown(), held = hidKeysHeld();
            if (!inGame) {
                if (down & KEY_START) break;
                int pick = menu.update(down, data);
                if (pick >= 0) {
                    int ep = menu.sets[pick];
                    game.startEpisode(ep, menu.levels[ep]);
                    inGame = true;
                    down = 0;
                }
            }
            if (inGame) {
                game.update(down, held);
                if (game.quit) { inGame = false; audio::stopAll(); }
            }

            C2D_TextBufClear(gText);
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            C2D_TargetClear(gTop, inGame ? BG : C2D_Color32(110, 110, 125, 255));
            C2D_SceneBegin(gTop);
            if (inGame) game.drawTop(); else menu.drawTop(data);
            if (!sound && !inGame) text(200, 206, 0.38f, INK, "no sound: dump the DSP firmware (dspfirm.cdc)", C2D_AlignCenter);
            C2D_TargetClear(gBot, inGame ? BG : C2D_Color32(110, 110, 125, 255));
            C2D_SceneBegin(gBot);
            if (inGame) game.drawBottom(); else menu.drawBottom();
            C3D_FrameEnd(0);
        }
    }

    audio::exit();
    C2D_TextBufDelete(gText);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
