// Host harness: load a level, run scripted input, dump PPM frames and a trace.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../src/sim.h"
#include "../src/entities.h"
#include "../src/enemies.h"
#include "../src/nv2data.h"

static bool loadIndex(const char* exe, int want, LevelData& lv) {
    NV2Data d;
    if (!d.loadFromFile(exe, false)) { printf("%s\n", d.error.c_str()); return false; }
    if (want < 0 || want >= (int)d.levels.size()) return false;
    lv.name = d.levels[want].name;
    return parseLevel(d.levels[want].map.data(), d.levels[want].map.size(), lv);
}

static void dumpFrame(const Sim& s, const char* path) {
    const int W = 33 * 24, H = 25 * 24;
    std::vector<uint8_t> img(W * H * 3);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        bool solid = s.solidTileAt(x + 0.5, y + 0.5);
        uint8_t c = solid ? 110 : 205;
        uint8_t* q = &img[(y * W + x) * 3]; q[0] = q[1] = q[2] = c;
    }
    auto disc = [&](double cx, double cy, double r, int R, int G, int B) {
        for (int y = (int)(cy - r); y <= (int)(cy + r); ++y) for (int x = (int)(cx - r); x <= (int)(cx + r); ++x) {
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) > r * r) continue;
            uint8_t* q = &img[(y * W + x) * 3]; q[0] = R; q[1] = G; q[2] = B;
        }
    };
    for (auto& sg : s.segs.segs) if (sg.enabled && !sg.circular) {
        for (int i = 0; i <= 24; ++i) { double t = i / 24.0; disc(sg.p0.x + (sg.p1.x - sg.p0.x) * t, sg.p0.y + (sg.p1.y - sg.p0.y) * t, 0.8, 40, 40, 40); }
    }
    for (auto& e : s.ents) {
        switch (e->type) {
            case E_GOLD: if (static_cast<Gold*>(e.get())->collected) break; disc(e->pos.x, e->pos.y, 6, 230, 190, 40); break;
            case E_MINE: if (static_cast<Mine*>(e.get())->exploded) break; disc(e->pos.x, e->pos.y, 4, 200, 30, 30); break;
            case E_EXIT_DOOR: disc(e->pos.x, e->pos.y, 12, static_cast<ExitDoor*>(e.get())->open ? 60 : 120, 120, 200); break;
            case E_EXIT_SWITCH: disc(e->pos.x, e->pos.y, 6, e->inGrid ? 60 : 160, 60, 160); break;
            case E_ZAP: case E_CHASER: case E_LASER: case E_CHAINGUN: disc(e->pos.x, e->pos.y, 9, 30, 60, 220); break;
            case E_FLOORGUARD: disc(e->pos.x, e->pos.y, 6, 230, 60, 200); break;
            case E_THWOMP: disc(e->pos.x, e->pos.y, 9, 20, 20, 120); break;
            case E_ROCKET: { auto* r = static_cast<RocketLauncher*>(e.get()); disc(e->pos.x, e->pos.y, 6, 140, 0, 0); if (r->rstate == RocketLauncher::HOMING) disc(r->rocketPos.x, r->rocketPos.y, 3, 255, 120, 0); break; }
            case E_TURRET: disc(e->pos.x, e->pos.y, 6, 0, 120, 120); break;
            default: disc(e->pos.x, e->pos.y, 5, 30, 160, 90); break;
        }
    }
    disc(s.ninja.pos.x, s.ninja.pos.y, s.ninja.r, s.ninja.isDead() ? 220 : 0, 0, 0);
    FILE* f = fopen(path, "wb"); fprintf(f, "P6 %d %d 255\n", W, H); fwrite(img.data(), 1, img.size(), f); fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 4) { printf("usage: nsim_test Nv2-PC.exe index script [framedir]\nscript: e.g. 'R40 RJ20 N10'\n"); return 2; }
    LevelData lv;
    if (!loadIndex(argv[1], atoi(argv[2]), lv)) { printf("level load failed\n"); return 1; }
    Sim s(lv);
    printf("level '%s': %zu entities, %zu segments, gold %d, ninja at %.0f,%.0f\n", lv.name.c_str(), s.ents.size(), s.segs.segs.size(), s.goldTotal, s.ninja.pos.x, s.ninja.pos.y);
    const char* dir = argc > 4 ? argv[4] : nullptr;
    char* script = strdup(argv[3]);
    int frame = 0;
    static const char* SN[] = {"stand", "run", "skid", "jump", "fall", "wall", "dead", "dying", "win", "off"};
    for (char* tok = strtok(script, " "); tok; tok = strtok(nullptr, " ")) {
        Input in; char* p = tok;
        while (*p && !(*p >= '0' && *p <= '9')) { if (*p == 'L') in.left = true; if (*p == 'R') in.right = true; if (*p == 'J') in.jump = true; ++p; }
        int n = atoi(p);
        for (int i = 0; i < n; ++i) {
            s.tick(in);
            ++frame;
            if (frame % 4 == 0 || s.ninja.isDead())
                printf("t%4d %-3s pos %7.2f %7.2f vel %6.2f %6.2f %-5s floorN %5.2f %5.2f wall %d gold %d%s\n", frame, tok, s.ninja.pos.x, s.ninja.pos.y,
                       s.ninja.vel.x, s.ninja.vel.y, SN[s.ninja.state], s.ninja.floorN.x, s.ninja.floorN.y, s.ninja.nearWall, s.goldCollected, s.won ? " WON" : "");
            if (dir && frame % 5 == 0) { char path[256]; snprintf(path, sizeof path, "%s/f%04d.ppm", dir, frame); dumpFrame(s, path); }
        }
    }
    return 0;
}
