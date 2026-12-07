#include "gfx.h"
#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace gfx {

static swf::Movie* gMovie = nullptr;
static const int PAGE = 512;

struct Page {
    C3D_Tex tex;
    int x = 0, y = 0, rowH = 0;  // shelf packer
};
static std::vector<Page*> pages;
static std::map<std::string, Sprite> cache;
static std::vector<Tex3DS_SubTexture*> subtexStore;
static bool batching = false;

static void flushAll() {
    for (Page* p : pages) GSPGPU_FlushDataCache(p->tex.data, PAGE * PAGE * 4);
}

bool init(swf::Movie* m) { gMovie = m; return m != nullptr; }
bool available() { return gMovie != nullptr; }

static Page* newPage() {
    Page* p = new Page();
    if (!C3D_TexInit(&p->tex, PAGE, PAGE, GPU_RGBA8)) { delete p; return nullptr; }
    C3D_TexSetFilter(&p->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&p->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    memset(p->tex.data, 0, PAGE * PAGE * 4);
    pages.push_back(p);
    return p;
}

// GPU textures are stored in 8x8 Morton-ordered tiles, pixels as A,B,G,R bytes.
static inline u32 tiledOffset(u32 x, u32 y) {
    return ((((y >> 3) * (PAGE >> 3) + (x >> 3)) << 6) +
            ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3)));
}

static bool place(const swf::Image& im, Sprite& out) {
    int w = im.w + 2, h = im.h + 2;  // 1px transparent gutter against filtering bleed
    if (w > PAGE || h > PAGE) return false;
    Page* p = pages.empty() ? newPage() : pages.back();
    if (!p) return false;
    if (p->x + w > PAGE) { p->x = 0; p->y += p->rowH; p->rowH = 0; }
    if (p->y + h > PAGE) { p = newPage(); if (!p) return false; }
    int px = p->x + 1, py = p->y + 1;
    u8* dst = (u8*)p->tex.data;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const u8* s = &im.rgba[((size_t)y * im.w + x) * 4];
            u8* d = dst + tiledOffset(px + x, py + y) * 4;
            d[0] = s[3]; d[1] = s[2]; d[2] = s[1]; d[3] = s[0];
        }
    p->x += w;
    if (h > p->rowH) p->rowH = h;
    Tex3DS_SubTexture* st = new Tex3DS_SubTexture();
    st->width = (u16)im.w;
    st->height = (u16)im.h;
    st->left = px / (float)PAGE;
    st->right = (px + im.w) / (float)PAGE;
    st->top = 1.0f - py / (float)PAGE;
    st->bottom = 1.0f - (py + im.h) / (float)PAGE;
    subtexStore.push_back(st);
    out.img.tex = &p->tex;
    out.img.subtex = st;
    out.ox = im.originX;
    out.oy = im.originY;
    out.w = (float)im.w;
    out.h = (float)im.h;
    out.ok = true;
    return true;
}

const Sprite* get(const char* name, int frame, float scale) {
    if (!gMovie) return nullptr;
    char key[96];
    snprintf(key, sizeof key, "%s#%d@%.3f", name, frame, scale);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second.ok ? &it->second : nullptr;
    Sprite& s = cache[key];
    int id = gMovie->symbol(name);
    if (id < 0) return nullptr;
    swf::Image im = gMovie->render(id, frame, swf::Matrix::scale(scale, scale));
    s.bake = scale;
    if (!place(im, s)) return nullptr;
    if (!batching) flushAll();
    return &s;
}

int frames(const char* name) {
    if (!gMovie) return 1;
    int id = gMovie->symbol(name);
    return id < 0 ? 1 : gMovie->frameCount(id);
}

int label(const char* name, const char* lbl) {
    if (!gMovie) return -1;
    int id = gMovie->symbol(name);
    return id < 0 ? -1 : gMovie->labelFrame(id, lbl);
}

void draw(const Sprite* s, float x, float y, float scale, float angle, bool flipX, const C2D_ImageTint* tint) {
    if (!s || !s->ok) return;
    C2D_DrawParams p;
    float w = s->w * scale, h = s->h * scale;
    p.pos.x = x;
    p.pos.y = y;
    p.pos.w = flipX ? -w : w;
    p.pos.h = h;
    // citro2d keeps the quad at |w| and mirrors the texture coordinates, so a flipped
    // sprite's origin sits at (w - ox) from the quad's left edge
    p.center.x = flipX ? w - s->ox * scale : s->ox * scale;
    p.center.y = s->oy * scale;
    p.depth = 0.5f;
    p.angle = angle;
    C2D_DrawImage(s->img, &p, tint);
}

void drawAffine(const Sprite* s, float x, float y, float scale, float sx, float sy, float angle, const C2D_ImageTint* tint) {
    if (!s || !s->ok || sx == 0 || sy == 0) return;
    float kx = scale * std::fabs(sx), ky = scale * std::fabs(sy);
    bool fx = sx < 0, fy = sy < 0;
    C2D_DrawParams p;
    float w = s->w * kx, h = s->h * ky;
    p.pos.x = x;
    p.pos.y = y;
    p.pos.w = fx ? -w : w;
    p.pos.h = fy ? -h : h;
    p.center.x = fx ? w - s->ox * kx : s->ox * kx;
    p.center.y = fy ? h - s->oy * ky : s->oy * ky;
    p.depth = 0.5f;
    p.angle = angle;
    C2D_DrawImage(s->img, &p, tint);
}

bool marker(const char* name, int frame, const char* instance, float& x, float& y) {
    if (!gMovie) return false;
    int id = gMovie->symbol(name);
    if (id < 0) return false;
    for (const auto& pl : gMovie->displayList(id, frame))
        if (pl.name == instance) { x = pl.m.tx; y = pl.m.ty; return true; }
    return false;
}

void bakeAll(void (*progress)(float)) {
    struct Job { const char* name; int first, last; float scale; };
    static const Job jobs[] = {
        {"asset_gfx_tiles", 0, 33, 1}, {"asset_gfx_gold", 0, 17, 1}, {"asset_gfx_mine", 0, 1, 1},
        {"asset_gfx_exitdoor", 0, 16, 1}, {"asset_gfx_exitswitch", 0, 1, 1}, {"asset_gfx_door_regular", 0, 17, 1},
        {"asset_gfx_door_locked", 0, 10, 1}, {"asset_gfx_door_locked_switch", 0, 1, 1}, {"asset_gfx_door_trap", 0, 10, 1},
        {"asset_gfx_door_trap_switch", 0, 1, 1}, {"asset_gfx_oneway", 0, 0, 1}, {"asset_gfx_launchpad", 0, 18, 1},
        {"asset_gfx_bounceblock", 0, 0, 1}, {"asset_gfx_thwomp", 0, 0, 1}, {"asset_gfx_floorguard", 0, 2, 1},
        {"asset_gfx_drone_zap", 0, 0, 1}, {"asset_gfx_drone_eye", 0, 0, 1}, {"asset_gfx_drone_chaser", 0, 2, 1},
        {"asset_gfx_drone_laser", 0, 25, 1}, {"asset_gfx_drone_chaingun", 0, 6, 1}, {"asset_gfx_drone_chaingun_eye", 0, 0, 1},
        {"asset_gfx_turret", 0, 16, 1}, {"asset_gfx_turret_crosshair", 0, 5, 1}, {"asset_gfx_rocket_base", 0, 7, 1},
        {"asset_gfx_rocket", 0, 12, 1}, {"asset_gfx_ninja", 0, 165, 0.4f},
        {"asset_gfx_ragdoll_body", 0, 100, 0.4f}, {"asset_gfx_ragdoll_arm", 0, 100, 0.4f}, {"asset_gfx_ragdoll_leg", 0, 100, 0.4f},
        // particle effects (FX_BAKE in art.inc)
        {"asset_gfx_fx_dust0", 0, 99, 0.5f}, {"asset_gfx_fx_dust1", 0, 99, 0.5f}, {"asset_gfx_fx_blood0", 0, 99, 0.5f},
        {"asset_gfx_fx_blood1", 0, 99, 0.5f}, {"asset_gfx_fx_chain_bullet", 0, 99, 0.5f}, {"asset_gfx_fx_chain_debris0", 0, 99, 0.5f},
        {"asset_gfx_fx_chain_debris1", 0, 99, 0.5f}, {"asset_gfx_fx_chain_debris2", 0, 99, 0.5f}, {"asset_gfx_fx_chain_flash0", 0, 99, 0.5f},
        {"asset_gfx_fx_chain_flash1", 0, 99, 0.5f}, {"asset_gfx_fx_laser_charge0", 0, 99, 0.5f}, {"asset_gfx_fx_laser_charge1", 0, 99, 0.5f},
        {"asset_gfx_fx_laser_charge2", 0, 99, 0.5f}, {"asset_gfx_fx_zap0", 0, 99, 0.5f}, {"asset_gfx_fx_zap1", 0, 99, 0.5f},
        {"asset_gfx_fx_zap2", 0, 99, 0.5f}, {"asset_gfx_fx_zapv0", 0, 99, 0.5f}, {"asset_gfx_fx_zapv1", 0, 99, 0.5f},
        {"asset_gfx_fx_zapv2", 0, 99, 0.5f}, {"asset_gfx_fx_turret_debris0", 0, 99, 0.5f}, {"asset_gfx_fx_fireburst0", 0, 99, 0.5f},
        {"asset_gfx_fx_fireburst1", 0, 99, 0.5f}, {"asset_gfx_fx_fireball0", 0, 99, 0.5f}, {"asset_gfx_fx_fireball1", 0, 99, 0.5f},
        {"asset_gfx_fx_fireball2", 0, 99, 0.5f}, {"asset_gfx_fx_rocket_smoke0", 0, 99, 0.5f}, {"asset_gfx_fx_rocket_smoke1", 0, 99, 0.5f},
        {"asset_gfx_fx_rocket_smoke2", 0, 99, 0.5f},
    };
    batching = true;
    int total = 0, done = 0;
    for (auto& j : jobs) total += std::min(j.last, frames(j.name) - 1) - j.first + 1;
    for (auto& j : jobs) {
        int n = frames(j.name);
        for (int f = j.first; f <= j.last && f < n; ++f) {
            get(j.name, f, j.scale);
            if (progress && (++done % 16) == 0) progress(done / (float)total);
        }
    }
    batching = false;
    flushAll();
    if (progress) progress(1);
}

}  // namespace gfx
