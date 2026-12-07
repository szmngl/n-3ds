// Ragdoll stress test: kill the ninja in random places on every level (random death force,
// half of them explosive) and check that no ragdoll particle escapes or ends inside tiles.
// usage: ragtest Nv2-PC.exe
#include <cstdio>
#include <cmath>
#include "../src/nv2data.h"
#include "../src/sim.h"
int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: ragtest Nv2-PC.exe\n"); return 2; }
    NV2Data d;
    if (!d.loadFromFile(argv[1], false)) { printf("%s\n", d.error.c_str()); return 1; }
    unsigned rng = 777;
    auto rnd = [&] { rng = rng * 1103515245 + 12345; return (rng >> 16) & 0x7fff; };
    int bad = 0, inside = 0, runs = 0, fx = 0, rs = 0;
    for (size_t i = 0; i < d.levels.size(); ++i) {
        LevelData lv;
        if (!parseLevel(d.levels[i].map.data(), d.levels[i].map.size(), lv)) continue;
        for (int run = 0; run < 3; ++run) {
            Sim s(lv);
            Input in;
            int when = rnd() % 200;
            for (int t = 0; t < when && !s.ninja.isDead() && !s.won; ++t) {
                in.right = run != 1; in.left = run == 1; in.jump = (t / 20) % 2;
                s.tick(in);
            }
            if (s.won) continue;
            if (!s.ninja.isDead()) {
                double fx = ((int)(rnd() % 200) - 100) / 10.0, fy = ((int)(rnd() % 200) - 100) / 10.0;
                s.killPlayer(&s.ninja, run == 2 ? K_MINE : K_ZAP, s.ninja.pos.x, s.ninja.pos.y, fx, fy);
            }
            ++runs;
            for (int t = 0; t < 400; ++t) {
                s.tick(Input());
                fx += (int)s.fx.size(); s.fx.clear();
                rs += (int)s.ragSfx.size(); s.ragSfx.clear();
                const Ragdoll& r = s.ninja.rag;
                for (int k = 0; k < r.numParts(); ++k) {
                    const V2& q = r.parts()[k].pos;
                    if (!std::isfinite(q.x) || !std::isfinite(q.y) || q.x < 0 || q.y < 0 || q.x > 792 || q.y > 600) {
                        if (bad++ < 8) printf("ESCAPE lvl %zu run %d when %d part %d t%d %.1f %.1f state %d expl %d\n", i, run, when, k, t, q.x, q.y, s.ninja.state, (int)r.exploded);
                        t = 1000; break;
                    }
                    if (t > 2 && s.solidTileAt(q.x, q.y) && s.solidTileAt(q.x - 1, q.y - 1) && s.solidTileAt(q.x + 1, q.y + 1)) {
                        if (inside++ < 8) printf("INSIDE lvl %zu '%s' part %d t%d %.2f %.2f\n", i, d.levels[i].name.c_str(), k, t, q.x, q.y);
                        t = 1000; break;
                    }
                }
            }
        }
    }
    printf("runs %d, inside %d, escaped %d, fx events %d, rag sounds %d\n", runs, inside, bad, fx, rs);
    return bad ? 1 : 0;
}
