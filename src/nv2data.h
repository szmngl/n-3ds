// Reads N v2.0's own data out of the user's Nv2-PC.exe (Flash projector): levels + sounds.
// Nothing from the game is shipped with this port.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct LevelRecord {
    int set = 0, index = 0;
    std::string name;
    std::vector<uint8_t> map;  // Editor_State bytes, feed to parseLevel()
};

struct SoundClip {
    int id = 0;
    std::vector<uint8_t> mp3;   // raw MP3 frames from DefineSound
    std::vector<int16_t> pcm;   // filled by decodeSounds()
    int rate = 11025;
};

struct NV2Data {
    std::vector<LevelRecord> levels;
    std::vector<SoundClip> sounds;
    std::vector<uint8_t> gfxSwf;  // reduced SWF with only shapes, sprites and the symbol table (swf::Movie input)
    std::string error;
    // Accepts the projector .exe or a bare .swf.
    bool loadFromFile(const char* path, bool wantSounds, bool wantGfx = false);
    bool decodeSounds();
    const SoundClip* sound(int id) const;
};

// Sound ids inside N v2.0 (DefineSound character ids)
namespace snd {
enum {
    GOLD = 524, JUMP = 727, LAND = 728, WALLSLIDE = 711, SKID = 710,
    EXPLODE1 = 729, EXPLODE2 = 730, FALL = 731, LASER_DEATH = 732, SHOT1 = 733, SHOT2 = 734, ZAP1 = 532, ZAP2 = 533,
    LAUNCH = 898, CHAINGUN_PREFIRE = 907, CHAINGUN_FIRE = 908, CHAINGUN_POSTFIRE = 909, TRAPDOOR_CLOSE = 916,
    TURRET_PREFIRE = 924, TURRET_FIRE = 925, CHASER_CHASE = 939, ROCKET_FIRE = 948, ROCKET_EXPLODE = 950,
    FLOORGUARD_CHASE = 953, LASER_PREFIRE = 957, LASER_FIRE = 958, EXIT_OPEN = 973, MINE = 976,
    DOOR_OPEN = 979, DOOR_CLOSE = 980, LOCKED_OPEN = 983,
    RAG_HARD1 = 525, RAG_HARD2 = 526, RAG_HARD3 = 527, RAG_MED1 = 528, RAG_MED2 = 529, RAG_SOFT1 = 530, RAG_SOFT2 = 531
};
}
