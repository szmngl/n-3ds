// Stress test: random input on every level, checks the ninja never ends up inside solid tiles.
// usage: fuzz Nv2-PC.exe
#include <cstdio>
#include <cmath>
#include "../src/nv2data.h"
#include "../src/sim.h"
int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: fuzz Nv2-PC.exe\n"); return 2; }
    NV2Data d;
    if (!d.loadFromFile(argv[1], false)) { printf("%s\n", d.error.c_str()); return 1; }
    unsigned rng = 12345;
    auto rnd = [&] { rng = rng * 1103515245 + 12345; return (rng >> 16) & 0x7fff; };
    int bad = 0, inside = 0, deaths = 0, wins = 0; long ticks = 0;
    for (size_t i = 0; i < d.levels.size(); ++i) {
        LevelData lv;
        if (!parseLevel(d.levels[i].map.data(), d.levels[i].map.size(), lv)) { printf("parse fail %zu\n", i); ++bad; continue; }
        for (int run = 0; run < 6; ++run) {
            Sim s(lv);
            Input in; int hold = 0;
            for (int t = 0; t < 1200 && !s.ninja.isDead() && !s.won; ++t) {
                if (hold-- <= 0) { int r = rnd() % 7; in.left = r == 1 || r == 4; in.right = r == 2 || r == 5 || r == 6; in.jump = r >= 3; hold = 5 + rnd() % 30; }
                s.tick(in); ++ticks;
                const V2& q = s.ninja.pos;
                if (!std::isfinite(q.x) || !std::isfinite(q.y) || q.x < 0 || q.y < 0 || q.x > 792 || q.y > 600) { printf("ESCAPE lvl %zu t%d\n", i, t); ++bad; break; }
                if (s.solidTileAt(q.x - 1.5, q.y - 1.5) && s.solidTileAt(q.x + 1.5, q.y - 1.5) && s.solidTileAt(q.x - 1.5, q.y + 1.5) && s.solidTileAt(q.x + 1.5, q.y + 1.5)) {
                    if (inside++ < 8) printf("INSIDE lvl %zu '%s' t%d %.2f %.2f\n", i, d.levels[i].name.c_str(), t, q.x, q.y);
                    break;
                }
            }
            if (s.ninja.isDead()) ++deaths;
            if (s.won) ++wins;
        }
    }
    printf("levels %zu, ticks %ld, deaths %d, wins %d, inside %d, bad %d\n", d.levels.size(), ticks, deaths, wins, inside, bad);
    return bad ? 1 : 0;
}
