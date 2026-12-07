#include "nv2data.h"
#include <cstdio>
#include <cstring>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "../third_party/minimp3.h"

namespace {

struct File {
    FILE* f = nullptr;
    ~File() { if (f) fclose(f); }
    bool read(long off, void* dst, size_t n) {
        if (fseek(f, off, SEEK_SET) != 0) return false;
        return fread(dst, 1, n, f) == n;
    }
};

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

// Levels asset (StoreMetanetLevelData): repeated int32 set, int32 level, int32 len, bytes = UTF name + map
bool parseLevelAsset(const std::vector<uint8_t>& d, std::vector<LevelRecord>& out) {
    size_t p = 0;
    std::vector<LevelRecord> tmp;
    while (p + 12 <= d.size()) {
        LevelRecord r;
        r.set = (int)be32(&d[p]);
        r.index = (int)be32(&d[p + 4]);
        uint32_t n = be32(&d[p + 8]);
        p += 12;
        if (n < 2 || p + n > d.size()) return false;
        uint16_t nl = (uint16_t)((d[p] << 8) | d[p + 1]);
        if (2u + nl > n) return false;
        r.name.assign((const char*)&d[p + 2], nl);
        r.map.assign(d.begin() + p + 2 + nl, d.begin() + p + n);
        p += n;
        tmp.push_back(std::move(r));
    }
    if (p != d.size() || tmp.size() < 100) return false;
    out.swap(tmp);
    return true;
}

}  // namespace

bool NV2Data::loadFromFile(const char* path, bool wantSounds, bool wantGfx) {
    File f;
    f.f = fopen(path, "rb");
    if (!f.f) { error = std::string("can't open ") + path; return false; }
    fseek(f.f, 0, SEEK_END);
    long size = ftell(f.f);
    long swfStart = 0;
    uint8_t foot[8];
    // Flash projector: SWF appended to the exe, followed by 0xFA123456 + SWF length
    if (size > 8 && f.read(size - 8, foot, 8) && le32(foot) == 0xFA123456u) {
        swfStart = size - 8 - (long)le32(foot + 4);
    }
    uint8_t hdr[32];
    if (!f.read(swfStart, hdr, sizeof hdr)) { error = "file too short"; return false; }
    if (hdr[0] != 'F' || hdr[1] != 'W' || hdr[2] != 'S') {
        error = hdr[0] == 'C' ? "compressed SWF not supported" : "no Flash movie found in file (is this Nv2-PC.exe?)";
        return false;
    }
    uint32_t swfLen = le32(hdr + 4);
    int nbits = hdr[8] >> 3;
    long pos = swfStart + 8 + (5 + 4 * nbits + 7) / 8 + 4;
    long end = swfStart + swfLen;
    std::vector<uint8_t> buf;
    levels.clear();
    sounds.clear();
    gfxSwf.clear();
    if (wantGfx) {  // header up to the first tag, copied as is
        long hdrLen = pos - swfStart;
        gfxSwf.resize(hdrLen);
        f.read(swfStart, gfxSwf.data(), hdrLen);
    }
    while (pos + 2 <= end) {
        uint8_t th[6];
        if (!f.read(pos, th, 2)) break;
        int code = le16(th) >> 6;
        long len = le16(th) & 63;
        pos += 2;
        if (len == 63) {
            if (!f.read(pos, th, 4)) break;
            len = (long)le32(th);
            pos += 4;
        }
        if (code == 0) break;
        if (wantGfx && (code == 2 || code == 22 || code == 32 || code == 83 || code == 46 || code == 84 || code == 39 || code == 76)) {
            uint8_t th2[6] = {(uint8_t)((code << 6) | 63), (uint8_t)((code << 6 | 63) >> 8),
                              (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24)};
            size_t at = gfxSwf.size();
            gfxSwf.resize(at + 6 + len);
            memcpy(&gfxSwf[at], th2, 6);
            if (!f.read(pos, &gfxSwf[at + 6], len)) gfxSwf.resize(at);
        }
        if (code == 87 && len > 6 && levels.empty()) {  // DefineBinaryData
            buf.resize(len);
            if (f.read(pos, buf.data(), len)) {
                std::vector<uint8_t> body(buf.begin() + 6, buf.end());
                parseLevelAsset(body, levels);
            }
        } else if (code == 14 && wantSounds && len > 9) {  // DefineSound
            buf.resize(len);
            if (f.read(pos, buf.data(), len)) {
                int fmt = buf[2] >> 4;
                if (fmt == 2) {  // MP3: id, flags, sampleCount, seekSamples, frames
                    SoundClip c;
                    c.id = le16(&buf[0]);
                    static const int rates[4] = {5512, 11025, 22050, 44100};
                    c.rate = rates[(buf[2] >> 2) & 3];
                    c.mp3.assign(buf.begin() + 9, buf.end());
                    sounds.push_back(std::move(c));
                }
            }
        }
        pos += len;
    }
    if (wantGfx) {
        gfxSwf.push_back(0); gfxSwf.push_back(0);  // End tag
        uint32_t n = (uint32_t)gfxSwf.size();
        gfxSwf[4] = n & 255; gfxSwf[5] = (n >> 8) & 255; gfxSwf[6] = (n >> 16) & 255; gfxSwf[7] = n >> 24;
    }
    if (levels.empty()) { error = "level data not found in the Flash movie"; return false; }
    return true;
}

bool NV2Data::decodeSounds() {
    static mp3dec_t dec;
    for (auto& c : sounds) {
        mp3dec_init(&dec);
        c.pcm.clear();
        size_t p = 0;
        int16_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
        while (p < c.mp3.size()) {
            mp3dec_frame_info_t info;
            int n = mp3dec_decode_frame(&dec, c.mp3.data() + p, (int)(c.mp3.size() - p), frame, &info);
            if (info.frame_bytes == 0) break;
            p += info.frame_bytes;
            if (n > 0) {
                if (info.hz) c.rate = info.hz;
                for (int i = 0; i < n; ++i) {
                    int s = frame[i * info.channels];
                    c.pcm.push_back((int16_t)s);
                }
            }
        }
        c.mp3.clear();
        c.mp3.shrink_to_fit();
    }
    return true;
}

const SoundClip* NV2Data::sound(int id) const {
    for (auto& c : sounds)
        if (c.id == id) return &c;
    return nullptr;
}
